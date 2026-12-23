/* Multivania III. Copyright (C) 2026 the Multivania contributors.
   SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE). This program comes with ABSOLUTELY NO WARRANTY. */
/* Co-op for up to eight players in Castlevania III: Dracula's Curse.

   How it works. The game keeps everything that belongs to the player in entity slot 0 (the
   character) and slots $13-$16 (his whip and thrown weapons) of its entity arrays, plus a handful
   of zero-page bytes (health, hearts, sub-weapon, ...). Players 2-8 ("mates") each have their own
   copy of all of that. Each frame, right after the game has run the player, each mate's copy is
   swapped in and the game's own player code is run again with his controller; after the enemies
   have moved, the game's own collision checks are run for him the same way; and when the game
   builds the sprite list, his sprites are added from his copy. */
#include "cpu.h"
#include "nes.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

uint32_t rt_rgb(int i);
uint8_t rt_pad(int i);
uint8_t rt_xpad(int i);
const uint8_t *rt_prg(void);
int nes_call(uint16_t addr, uint8_t a, uint8_t x, uint8_t y, int use_bank);
void rt_set_owner_colour(int owner, int index, uint8_t expect, uint8_t value);
void rt_set_owner_chr(int owner, int page, int bank1k);
const uint8_t *rt_pal(void);
const uint8_t *rt_chr_bank(int n);
extern uint8_t rt_oam_owner_buf[64];

/* ------------------------------------------------------------------ player colours */
static const struct { const char *name; uint8_t main, dark; } colours[] = {
    {"Classic", 0x16, 0x0F}, {"Red", 0x15, 0x05}, {"Crimson", 0x06, 0x0F}, {"Sunset", 0x26, 0x06},
    {"Gold", 0x28, 0x08}, {"Lime", 0x29, 0x09}, {"Green", 0x2A, 0x07}, {"Forest", 0x1A, 0x0A},
    {"Teal", 0x2B, 0x0B}, {"Cyan", 0x2C, 0x0C}, {"Blue", 0x21, 0x01}, {"Navy", 0x12, 0x02},
    {"Indigo", 0x13, 0x03}, {"Purple", 0x24, 0x04}, {"Pink", 0x25, 0x05}, {"Magenta", 0x14, 0x04},
    {"Brown", 0x17, 0x07}, {"Silver", 0x3D, 0x0F}, {"White", 0x30, 0x00}, {"Shadow", 0x2D, 0x0F},
};
const int nes_colour_count = sizeof colours / sizeof colours[0];
const char *const nes_colour_names[] = {
    "Classic", "Red", "Crimson", "Sunset", "Gold", "Lime", "Green", "Forest", "Teal", "Cyan",
    "Blue", "Navy", "Indigo", "Purple", "Pink", "Magenta", "Brown", "Silver", "White", "Shadow",
};
int nes_player_colour[8] = {0, 6, 10, 13, 4, 1, 9, 14};   /* classic (the game's red), green, blue, purple, ... */
uint32_t nes_colour_rgb(int c) { return rt_rgb(colours[c >= 0 && c < nes_colour_count ? c : 0].main) & 0xFFFFFF; }
static uint8_t main_colour(int player) {
    int c = nes_player_colour[player & 7];
    return colours[c >= 0 && c < nes_colour_count ? c : 0].main;
}

/* ------------------------------------------------------------------ what belongs to a player */
#define NX 7                       /* mates: players 2-8 (5-8 only in the six- and eight-player modes) */
int nes_max_players = 4;           /* 4, 6 or 8 (Settings ▸ Players) */
static int nmates(void) { return (nes_max_players == 6 || nes_max_players == 8 ? nes_max_players : 4) - 1; }


/* ------------------------------------------------------------------ what belongs to a player */
#define NSLOT 5
static const uint8_t slots[NSLOT] = {0, 0x13, 0x14, 0x15, 0x16};
/* entity arrays: 7 of 28 entries ($0400-$04C3), then 16 of 23 ($04C4-$0632) */
#define NARR 23
static uint16_t arr_base(int k) { return k < 7 ? (uint16_t)(0x400 + 0x1C * k) : (uint16_t)(0x4C4 + 0x17 * (k - 7)); }
#define ENT(k, s) ram[arr_base(k) + (s)]
enum { A_SPEC = 0, A_Y = 1, A_X = 2, A_PAL = 3, A_STATE = 4, A_GROUP = 5, A_FACE = 6,
       A_FX = 7, A_FY = 8, A_VX = 9, A_VXLO = 10, A_VY = 11, A_VYLO = 12, A_OBJ = 13, A_PS = 14 };
static const uint16_t own_bytes[] = {
    0x3B,                          /* which of the two characters he is (0 Trevor, 1 the partner) */
    0x3C,                          /* health */
    0x80, 0x81, 0x82,              /* flicker after a hit, being hit, hitbox */
    0x84,                          /* hearts */
    0x85, 0x86, 0x87, 0x88,        /* sub-weapons and double/triple shot (Trevor's, the partner's) */
    0x8B, 0x8E, 0x8F, 0x90, 0x91,  /* hit, whip levels, knockback */
    0x9D, 0x9E, 0x9F, 0xAE, 0xAF, 0xB4, 0xB7, 0xB8, 0xB9, 0xBB, 0xBF, 0xC7, 0xCF, 0xD2, 0xD3, 0xD4,
};                                 /* ($0630, the whip's damage, is slot $13 of an entity array: swapped with those) */
#define NOWN (int)(sizeof own_bytes / sizeof own_bytes[0])
/* what a mate's turn must not change */
static const uint16_t global_bytes[] = {
    0x18, 0x19, 0x1A, 0x21, 0x22, 0x23, 0x2A, 0x2B, 0x2C, 0x30, 0x32, 0x33, 0x34, 0x35,
    0x56, 0x57, 0x58, 0x65, 0x6E, 0x7E, 0x7F, 0xAB, 0xAC,
};
#define NGLOBAL (int)(sizeof global_bytes / sizeof global_bytes[0])

typedef struct {
    uint8_t ent[NARR][NSLOT];
    uint8_t own[NOWN];
    int joined, dead, out, lives, respawn;
    uint8_t prev_pad;
    int pending;                   /* through a door with player 1: waits off screen until he stands on the ground (or has climbed well into the room) */
} mate_t;
static struct {
    mate_t m[NX];
    int p1_down, p1_out, p1_respawn;         /* player 1 down: an invisible stand-in that follows a mate */
} st;
#define M(k) st.m[k]
static int turn = -1;              /* which mate the game is running right now (-1: player 1 / nobody) */
static int own_index(uint16_t a) { for (int i = 0; i < NOWN; i++) if (own_bytes[i] == a) return i; return 0; }
#define OWN(k, a) M(k).own[own_index(a)]
#define MENT(k, a, i) M(k).ent[a][i]          /* i: index into slots[] */

static void swap_in(int k) {
    mate_t *m = &M(k);
    for (int a = 0; a < NARR; a++)
        for (int i = 0; i < NSLOT; i++) { uint8_t *r = &ENT(a, slots[i]), t = *r; *r = m->ent[a][i]; m->ent[a][i] = t; }
    for (int i = 0; i < NOWN; i++) { uint8_t t = ram[own_bytes[i]]; ram[own_bytes[i]] = m->own[i]; m->own[i] = t; }
}
#define swap_out swap_in
static int mate_active(int k) { return M(k).joined && !M(k).dead && !M(k).out && !M(k).pending; }
/* the team is playing: the in-level substate ($2A) is one in which the game runs the player's update
   (learned from the hooks after it: 2 and 3 across, 5 up and down, ...) */
static uint32_t play_subs = (1u << 2) | (1u << 3) | (1u << 5);
static int in_play(void) { return ram[0x18] == 4 && ram[0x2A] < 32 && ((play_subs >> ram[0x2A]) & 1) && !ram[0x2B]; }

/* stairs: a player on a staircase is never pushed off it. When the camera can't follow him (someone
   holds the other edge) the game would stop his X at the edge of the screen ($87A2) while his Y
   carries on down or up the steps, leaving him floating beside them. So a turn in which a player on
   stairs is held at the edge while his height changes is taken back, all of it (a copy of the whole
   of RAM is kept): he waits on his step until the screen can move, or he turns back. */
static int on_stairs(uint8_t ps) { ps &= 0x7F; return ps == 0x10 || ps == 0x12 || ps == 0x14 || ps == 0x1E || ps == 0x24; }
/* On stairs a player faces the way he's going ($4A8: 0 right, 1 left), and each step moves him as far
   across as up or down: so where a step takes him across follows from his facing and how far it took
   him up or down */
static int stair_dx(uint8_t face, int dy) { int a = dy < 0 ? -dy : dy; return face ? -a : a; }
static int stair_violation_w(int who, uint8_t x0, uint8_t y0) {
    (void)who;
    uint8_t x = ENT(A_X, 0), y = ENT(A_Y, 0);
    if (!on_stairs(ENT(A_PS, 0)) || y == y0 || x != x0 || (x > 0x10 && x < 0xF0)) return 0;
    int dx = stair_dx(ENT(A_FACE, 0), y - y0);           /* where the step was taking him across */
    return (x <= 0x10 && dx < 0) || (x >= 0xF0 && dx > 0);   /* off the edge of the screen: held */
}
static uint8_t turn_x0[NX], turn_y0[NX];          /* where each mate stood before his turn */
static uint8_t push_stuck[NX];                     /* frames in a row he pushed the camera and it didn't go */
static uint8_t snap_ram[0x800], snap_sram[0x2000];
/* ------------------------------------------------------------------ controllers */
static uint8_t game_order(uint8_t b) {      /* our button bits -> the game's (A B Sel Start Up Down Left Right) */
    uint8_t r = 0;
    if (b & BTN_A) r |= 0x80;
    if (b & BTN_B) r |= 0x40;
    if (b & BTN_SELECT) r |= 0x20;
    if (b & BTN_START) r |= 0x10;
    if (b & BTN_UP) r |= 0x08;
    if (b & BTN_DOWN) r |= 0x04;
    if (b & BTN_LEFT) r |= 0x02;
    if (b & BTN_RIGHT) r |= 0x01;
    return r;
}
static uint8_t mate_pad(int k) { return k == 0 ? rt_pad(1) : rt_xpad(k - 1); }   /* player k+2 */

/* ------------------------------------------------------------------ joining */
static int on_stairs(uint8_t ps);
static void spawn_on_p1_ex(int k, int full, int flicker);
static void spawn_on_p1(int k, int full) { spawn_on_p1_ex(k, full, 1); }
static void spawn_on_p1_ex(int k, int full, int flicker) {
    mate_t *m = &M(k);
    for (int a = 0; a < NARR; a++) {
        m->ent[a][0] = ENT(a, 0);
        for (int i = 1; i < NSLOT; i++) m->ent[a][i] = 0;
    }
    uint8_t hp = OWN(k, 0x3C), h = OWN(k, 0x84);
    for (int i = 0; i < NOWN; i++) m->own[i] = ram[own_bytes[i]];
    OWN(k, 0x3B) = 0;                                  /* as Trevor */
    MENT(k, A_OBJ, 0) = ram[0x39];
    if (!on_stairs(ENT(A_PS, 0))) MENT(k, A_PS, 0) = 0; /* the game's own "start" state: picks his sprites (on stairs: on player 1's step) */
    MENT(k, A_VX, 0) = MENT(k, A_VXLO, 0) = MENT(k, A_VY, 0) = MENT(k, A_VYLO, 0) = 0;
    OWN(k, 0x3C) = full || !hp ? 0x40 : hp;
    OWN(k, 0x84) = m->joined ? h : 0x05;
    OWN(k, 0x80) = flicker ? 0x40 : 0; OWN(k, 0x81) = 0; OWN(k, 0x8B) = 0; OWN(k, 0xBF) = 0;
    m->dead = 0;
}

/* ------------------------------------------------------------------ the camera (as in the first game's co-op)
   Anyone walking past the middle of the screen pushes it along, unless somebody is at the other edge;
   anyone at an edge holds it there. Only one push per frame. */
#define EDGE_L 0x1C
#define EDGE_R 0xE4
static int pusher = -2, push_dir;        /* a mate pushing the camera this frame (-2: nobody) */
static uint8_t p1_vx, p1_vxlo, p1_vy, p1_vylo;
static uint8_t want_vy[8], want_vylo[8];
static int want_dir[NX];                 /* each mate's wish this frame: 0 left, 1 right, 2 none */
static uint8_t want_vx[NX], want_vxlo[NX];
/* a mate asked to scroll but doesn't get to (someone else moved the camera this frame, or the room
   scrolls up and down): he takes his step himself, as the game does when it doesn't scroll ($8762
   across, $8716 up and down), so a player on stairs stays on them */
static void step_instead(int k) {
    int vert = (ram[0x68] & 0x80) != 0;
    if (!vert && on_stairs(MENT(k, A_PS, 0))) {         /* on stairs: along the line of his steps, held at the edge */
        int dy = MENT(k, A_Y, 0) - turn_y0[k], x = turn_x0[k] + stair_dx(MENT(k, A_FACE, 0), dy);
        if (x < 0x10 || x > 0xF0) { MENT(k, A_X, 0) = turn_x0[k]; MENT(k, A_Y, 0) = turn_y0[k]; }
        else MENT(k, A_X, 0) = (uint8_t)x;
        return;
    }
    int fa = vert ? A_FY : A_FX, pa = vert ? A_Y : A_X;
    uint8_t vlo = vert ? MENT(k, A_VYLO, 0) : want_vxlo[k], vhi = vert ? MENT(k, A_VY, 0) : want_vx[k];
    int f = MENT(k, fa, 0) + vlo;
    MENT(k, fa, 0) = (uint8_t)f;
    int p = MENT(k, pa, 0) + (int8_t)vhi + (f > 0xFF);
    int lo = vert ? 0 : 0x10, hi = vert ? 0xFF : 0xF0;   /* across: kept inside the screen, as the game keeps player 1 ($87A2) */
    MENT(k, pa, 0) = (uint8_t)(p < lo ? lo : p > hi ? hi : p);
}
static int player_x(int who) { return who < 0 ? ENT(A_X, 0) : (turn == who ? ENT(A_X, 0) : MENT(who, A_X, 0)); }
static int player_up(int who) { return who < 0 ? !st.p1_down : mate_active(who); }
/* is anyone but `me` (-1: player 1) at the left (dir 0) or right (dir 1) edge? */
static int someone_at_edge(int me, int dir) {
    for (int who = -1; who < nmates(); who++) {
        if (who == me || !player_up(who)) continue;
        int x = player_x(who);
        if (dir == 0 ? x <= EDGE_L : x >= EDGE_R) return 1;
    }
    return 0;
}
/* the player's horizontal move is about to ask for a scroll right ($875D) or left ($8792): not away
   from someone at the other edge; then he walks on instead (the game moves him at $8762) */
static int scroll_hook(int dir) {
    if (!in_play()) return 0;
    if (someone_at_edge(turn, dir ? 0 : 1)) { pc = 0x8762; return 1; }
    return 0;
}
int coop_hook_scroll_r(void) { return scroll_hook(1); }
int coop_hook_scroll_l(void) { return scroll_hook(0); }
/* rooms that scroll up and down ($68 bit 7): the same, at the top and bottom edges ($86F7 down, $870D up) */
#define EDGE_T 0x48
#define EDGE_B 0xD8
static int player_y(int who) { return who < 0 ? ENT(A_Y, 0) : (turn == who ? ENT(A_Y, 0) : MENT(who, A_Y, 0)); }
static int someone_at_vedge(int me, int top) {
    for (int who = -1; who < nmates(); who++) {
        if (who == me || !player_up(who)) continue;
        int y = player_y(who);
        if (top ? y <= EDGE_T : y >= EDGE_B) return 1;
    }
    return 0;
}
static int vscroll_hook(int down) {
    if (!in_play()) return 0;
    if (someone_at_vedge(turn, down)) { pc = 0x8716; return 1; }
    return 0;
}
int coop_hook_scroll_d(void) { return vscroll_hook(1); }
int coop_hook_scroll_u(void) { return vscroll_hook(0); }
/* the edge of the screen is a way out of the room ($E69A): anyone can take the team through
   (a mate's way out is turned into player 1's: see lead_the_way) */
int coop_hook_room_edge(void) { return 0; }
/* the clock's tick ($8996, a subroutine): as in the first Multivania there's no time limit, so it
   doesn't count down (and the HUD doesn't show it) */
int coop_hook_timer(void) { pc = 0x89CE; return 1; }   /* (its RTS) */
static void shift_x(uint8_t *x, int d) {
    int v = *x - d;
    *x = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}
/* after the camera has moved ($F539): everyone who didn't move it moves with the scenery */
void coop_after_scroll(void) {
    if (!in_play()) { pusher = -2; return; }
    int d = (int8_t)ram[0x6E];
    int vert = (ram[0x68] & 0x80) != 0;
    if (pusher >= 0 && !vert) { ENT(A_VX, 0) = p1_vx; ENT(A_VXLO, 0) = p1_vxlo; }
    if (pusher >= 0 && vert) { ENT(A_VY, 0) = p1_vy; ENT(A_VYLO, 0) = p1_vylo; }
    if (d && vert) {                                   /* up and down: everyone who didn't move the camera moves with the scenery */
        if (pusher >= 0 && ram[0x68] < 0x82)           /* (player 1 too, when a mate moved it) */
            for (int i = 0; i < NSLOT; i++) if (i == 0 || ENT(A_OBJ, slots[i])) { int y = ENT(A_Y, slots[i]) + d; ENT(A_Y, slots[i]) = (uint8_t)(y < 0 ? 0 : y > 255 ? 255 : y); }
        for (int k = 0; k < nmates(); k++) {
            if (!mate_active(k)) continue;
            for (int i = 0; i < NSLOT; i++) if (!(k == pusher && i == 0)) { int y = MENT(k, A_Y, i) + d; MENT(k, A_Y, i) = (uint8_t)(y < 0 ? 0 : y > 255 ? 255 : y); }
            int y = MENT(k, A_Y, 0);
            if (y < 0x28 || y > 0xF0) spawn_on_p1(k, 0);  /* left behind off the screen: back on player 1 (no life lost) */
        }
        d = 0;
    }
    if (pusher >= 0 && !vert) push_stuck[pusher] = d ? 0 : (push_stuck[pusher] < 200 ? push_stuck[pusher] + 1 : 200);
    if (pusher >= 0 && !vert && on_stairs(MENT(pusher, A_PS, 0))) {   /* on stairs: kept on the line of his steps */
        int k = pusher, dy = MENT(k, A_Y, 0) - turn_y0[k], x = turn_x0[k] + stair_dx(MENT(k, A_FACE, 0), dy) - d;
        MENT(k, A_X, 0) = (uint8_t)(x < 0 ? 0 : x > 255 ? 255 : x);
    }
    if (d) {
        if (pusher >= 0) for (int i = 0; i < NSLOT; i++) if (i == 0 || ENT(A_OBJ, slots[i])) shift_x(&ENT(A_X, slots[i]), d);
        for (int k = 0; k < nmates(); k++) {
            if (!mate_active(k)) continue;
            for (int i = 0; i < NSLOT; i++) if (!(k == pusher && i == 0)) shift_x(&MENT(k, A_X, i), d);
        }
    }
    pusher = -2;
}

/* ------------------------------------------------------------------ deaths, lives and coming back
   As in the first game's co-op: a mate who dies waits ten seconds and comes back on player 1;
   everyone has his own lives, and a mate out of lives sits out until the team reaches the next
   block (or everyone restarts it), then comes back with fresh lives. */
#define RESPAWN 600
static void mate_dies(int k) {
    mate_t *m = &M(k);
    if (getenv("CV_DEATHLOG")) fprintf(stderr, "DEATH m%d fr%02X sub%02X room %d-%d-%d cam %02X%02X x%02X y%02X ps%02X hp%02X  p1 x%02X y%02X\n", k, ram[0x1A], ram[0x2A], ram[0x32], ram[0x33], ram[0x34], ram[0x57], ram[0x56], MENT(k, A_X, 0), MENT(k, A_Y, 0), MENT(k, A_PS, 0), OWN(k, 0x3C), ENT(A_X, 0), ENT(A_Y, 0));
    m->dead = 1;
    if (m->lives > 0) { m->lives--; m->respawn = RESPAWN; }
    else m->out = 1;
}
static int can_join_on_p1(void) {
    uint8_t ps = ENT(A_PS, 0);
    return !(ps & 0x80) && !ram[0xBF] && ram[0x3C] && (ps == 0x02 || ps == 0x04 || ps == 0x0A || ps == 0x18 || on_stairs(ps));   /* standing, walking, ducking, whipping, on stairs */
}
static int p1_on_ground(void) {
    uint8_t ps = ENT(A_PS, 0);
    return !(ps & 0x80) && !ram[0xBF] && ram[0x3C] && (ps == 0x02 || ps == 0x04 || ps == 0x0A || ps == 0x18);
}
static int block_id(void) { return ram[0x32] << 8 | ram[0x33]; }
static int any_mate_active(void) { for (int k = 0; k < NX; k++) if (mate_active(k)) return 1; return 0; }
static int any_mate_alive(void) { for (int k = 0; k < NX; k++) if (mate_active(k) || (M(k).joined && M(k).pending)) return 1; return 0; }
static int mate_dying(int k) {
    uint8_t ps = MENT(k, A_PS, 0) & 0x7F;
    return OWN(k, 0xBF) || !OWN(k, 0x3C) || ps == 0x2C || ps == 0x2E;
}
/* the mate player 1's stand-in follows: the first one up and not dying (a stand-in that went down a
   pit with him would be taken by the game as player 1's own death) */
static int leader(void) { for (int k = 0; k < NX; k++) if (mate_active(k) && !mate_dying(k)) return k; return -1; }
static uint8_t bcd_dec(uint8_t v) { return (uint8_t)((v & 0x0F) ? v - 1 : v - 7); }
static uint8_t bcd_inc(uint8_t v) { return (uint8_t)((v & 0x0F) == 9 ? v + 7 : v + 1); }
static uint8_t saved_pads[4];
static int pads_zeroed;
/* player 1's health ran out while a mate is up: the game carries on. He becomes an invisible
   stand-in that follows a mate (the camera and the game's other rules still go by him), and comes
   back on that mate ten seconds later, if he has a life left */
static void p1_goes_down(void) {
    st.p1_down = 1;
    if (ram[0x35]) { ram[0x35] = bcd_dec(ram[0x35]); st.p1_respawn = RESPAWN; }
    else st.p1_out = 1;
    for (int i = 1; i < NSLOT; i++) { ENT(A_OBJ, slots[i]) = 0; ENT(A_SPEC, slots[i]) = 0; ENT(A_STATE, slots[i]) = 0; }
    ram[0xBF] = 0; ram[0x81] = 0; ram[0x8B] = 0;
}
static void standin_follow(void) {
    int l = leader();
    if (l < 0) return;
    for (int a = 0; a < NARR; a++) ENT(a, 0) = MENT(l, a, 0);
    ENT(A_STATE, 0) |= 0x80;                           /* not drawn */
    ram[0x3C] = 0x40; ram[0x80] = 0x7F; ram[0x81] = 0; ram[0x8B] = 0; ram[0xBF] = 0;
}
/* everyone is down: back to the start of the block (or game over if nobody has a life left) */
static void team_wiped(void) {
    int lives_left = !st.p1_out;
    for (int k = 0; k < nmates(); k++) if (M(k).joined && !M(k).out) lives_left = 1;
    if (!lives_left) ram[0x35] = 0;                    /* the game's own game over */
    else if (st.p1_out) ram[0x35] = 1;                 /* (the game takes one as it restarts) */
    else ram[0x35] = bcd_inc(ram[0x35]);
    for (int k = 0; k < nmates(); k++) if (M(k).joined && M(k).out) { M(k).out = 0; M(k).lives = 2; M(k).dead = 1; }
    st.p1_down = st.p1_out = 0;
    ram[0x18] = 5; ram[0x19] = 0;
}
/* before player 1's turn ($F51B): a stand-in reads no buttons */
static uint8_t p1_x0, p1_y0, p1_snap_ok;
void coop_before_p1(void) {
    pads_zeroed = 0;
    p1_snap_ok = 0;
    if (in_play() && !st.p1_down && any_mate_active() && on_stairs(ENT(A_PS, 0))) {   /* player 1 on stairs: kept in case he must be taken back */
        memcpy(snap_ram, ram, 0x800); memcpy(snap_sram, sram, 0x2000);
        p1_x0 = ENT(A_X, 0); p1_y0 = ENT(A_Y, 0); p1_snap_ok = 1;
    }
    if (!in_play() || !st.p1_down) return;
    saved_pads[0] = ram[0x26]; saved_pads[1] = ram[0x28]; saved_pads[2] = ram[0xF8]; saved_pads[3] = ram[0xFA];
    ram[0x26] = ram[0x28] = ram[0xF8] = ram[0xFA] = 0;
    pads_zeroed = 1;
}
/* the collision checks for one enemy against player 1 ($B1FB): not while he is a stand-in */
int coop_p1_collide(void) {
    if (turn >= 0 || !st.p1_down || !in_play()) return 0;
    uint16_t lo = POP(), hi = POP();
    pc = (uint16_t)(((hi << 8) | lo) + 1);
    return 1;
}

/* ------------------------------------------------------------------ the mates' turns */
static uint8_t saved_g[NGLOBAL];
static void save_globals(void) { for (int i = 0; i < NGLOBAL; i++) saved_g[i] = ram[global_bytes[i]]; }
static void restore_globals(void) { for (int i = 0; i < NGLOBAL; i++) ram[global_bytes[i]] = saved_g[i]; }

/* the characters: Trevor, Sypha, Grant, Alucard. Their sprite patterns (two 1 KB banks) and the
   three colours of their sprite palette, as the game sets them when you switch ($46/$47, $3F11-$3F13) */
static const uint8_t char_chr[4] = {0, 4, 2, 6};
static const uint8_t char_pal[4][3] = {{0x08, 0x26, 0x37}, {0x21, 0x11, 0x20}, {0x08, 0x15, 0x38}, {0x0F, 0x15, 0x36}};
static const uint8_t char_colour_entry[4] = {0, 2, 0, 0};   /* which of the three shows the player's colour (Sypha: her robe) */
static int mate_char(int k) { uint8_t c = OWN(k, 0x3B) ? ram[0x3A] : ram[0x39]; return c > 3 ? 0 : c; }
/* Select: switch between Trevor and the partner the team has, as the game does it for player 1
   ($B1B4 and the switch at substate $0B): standing on the ground, with the partner's state */
static void mate_switch(int k) {
    if (ram[0x3A] > 3) return;                          /* no partner yet */
    uint8_t ps = ENT(A_PS, 0);
    if (!(ps == 0x02 || ps == 0x04 || ps == 0x0A) || ram[0xBF] || (ram[0x68] & 0x80)) return;
    ram[0x3B] ^= 1;
    ENT(A_OBJ, 0) = ram[0x3B] ? ram[0x3A] : ram[0x39];
    if (ram[0x3A] == 2) ENT(A_Y, 0) += ram[0x3B] ? 0xFC : 0x04;   /* Grant is shorter */
    ENT(A_PS, 0) = 0;                                    /* the game's "start" state picks the new sprites */
    ENT(A_VX, 0) = ENT(A_VXLO, 0) = 0;
    for (int i = 1; i < NSLOT; i++) { ENT(A_OBJ, slots[i]) = 0; ENT(A_SPEC, slots[i]) = 0; ENT(A_STATE, slots[i]) = 0; }
    (void)k;
}
/* a mate's turn took him out of the room (a door, stairs, the edge of the screen): as in the first
   game's co-op, anyone can lead the team on. The game has set the next room up from slot 0, which
   was him; player 1 takes his place (where he stands, his step, his way), keeping his own health,
   hearts and weapons, and the mates leave the screen and come back on player 1 in the next room */
static const uint16_t move_bytes[] = { 0x9D, 0x9E, 0x9F, 0xAE, 0xAF, 0xB4, 0xB7, 0xB8, 0xB9, 0xBB, 0xC7, 0xCF, 0xD2, 0xD3, 0xD4 };
static int transit;
static void lead_the_way(int k) {
    for (int a = 0; a < NARR; a++) if (a != A_OBJ && a != A_PAL) ENT(a, 0) = MENT(k, a, 0);
    for (unsigned i = 0; i < sizeof move_bytes / sizeof move_bytes[0]; i++) ram[move_bytes[i]] = OWN(k, move_bytes[i]);
    ram[0x80] = 0; ram[0x81] = 0; ram[0x8B] = 0; ram[0xBF] = 0;
    for (int i = 1; i < NSLOT; i++) MENT(k, A_OBJ, i) = 0;   /* his whip and weapons stay behind */
    if (st.p1_down) ENT(A_STATE, 0) |= 0x80;            /* (player 1 down: still the unseen stand-in) */
    transit = 1;
}
/* the in-level substates ($2A) that take the team to another room: stairs out of the room ($04, $06,
   $07, $15), doors and gates ($08, $0F, $10, $16). (Others stop the play without leaving: a whip
   upgrade or item ($19), the partner switch ($0B, $0C), ...) */
/* a mate picked up a whip upgrade: the game would stop everything while he flashes ($2A = $19,
   with his state's top bit set until it's over, put back from player 1's). He just carries on. */
static uint8_t saved_upgrade_sub, saved_upgrade_timer;
static void unfreeze(int k) {
    ram[0x2A] = saved_upgrade_sub; ram[0x30] = saved_upgrade_timer;
    MENT(k, A_PS, 0) &= 0x7F;
}
static int room_change_sub(uint8_t sub) {
    return sub == 0x04 || sub == 0x06 || sub == 0x07 || sub == 0x08 || sub == 0x0F || sub == 0x10 || sub == 0x15 || sub == 0x16;
}
static void mate_turn(int k) {
    uint8_t pad = game_order(mate_pad(k));
    uint8_t j[4] = {ram[0x26], ram[0x28], ram[0xF8], ram[0xFA]};
    uint8_t pressed = (uint8_t)(pad & ~M(k).prev_pad);
    M(k).prev_pad = pad;
    swap_in(k); turn = k;
    if (pressed & 0x20) mate_switch(k);
    save_globals();
    int snap = on_stairs(ENT(A_PS, 0));                /* only a player on stairs can need taking back */
    if (snap) { memcpy(snap_ram, ram, 0x800); memcpy(snap_sram, sram, 0x2000); }
    uint8_t x0 = ENT(A_X, 0), y0 = ENT(A_Y, 0);
    turn_x0[k] = x0; turn_y0[k] = y0;
    ram[0x26] = ram[0xF8] = pressed; ram[0x28] = ram[0xFA] = pad;
    nes_call(0x8A59, 0, 0, 0, 14);                      /* the player's update (after the clock and stopwatch) */
    want_dir[k] = ram[0x65]; want_vx[k] = ENT(A_VX, 0); want_vxlo[k] = ENT(A_VXLO, 0);   /* (his wish to scroll stands even if he's held) */
    want_vy[k] = ENT(A_VY, 0); want_vylo[k] = ENT(A_VYLO, 0);
    /* held on his step at the edge of the screen only when the camera can't follow because of
       someone at the other edge (at the end of a room the stairs go on out of it, as for player 1) */
    if (snap && stair_violation_w(k, x0, y0) && someone_at_edge(k, ENT(A_X, 0) >= 0xF0 ? 0 : 1)) { memcpy(ram, snap_ram, 0x800); memcpy(sram, snap_sram, 0x2000); }   /* held on his step */
    int died = ram[0x18] == 5;                          /* his death animation has ended: the game would take a life */
    uint8_t sub = ram[0x2A];
    /* his turn started a room change (up or down stairs out of the room): the room is player 1's to
       change (the game sets the next room up from player 1's own state), so it's undone and he comes
       back on player 1 instead, without losing a life */
    uint8_t ps = ENT(A_PS, 0) & 0x7F;
    int dying = ram[0xBF] || !ram[0x3C] || ps == 0x2C || ps == 0x2E;   /* (a fall into a pit is no way out) */
    int left = !died && !dying && sub != saved_g[6] && room_change_sub(sub);
    if (!left) restore_globals();                       /* (his way out of the room stands: the game goes on from it) */
    ram[0x26] = j[0]; ram[0x28] = j[1]; ram[0xF8] = j[2]; ram[0xFA] = j[3];
    turn = -1; swap_out(k);
    if (sub == 0x19 && saved_g[6] != 0x19) MENT(k, A_PS, 0) &= 0x7F;   /* a whip upgrade: no stop (see unfreeze) */
    if (left) lead_the_way(k);
    else if (died) mate_dies(k);
    else if (MENT(k, A_Y, 0) < 0x20 && !(MENT(k, A_PS, 0) & 0x80) && !st.p1_down && ENT(A_Y, 0) >= 0x40 && p1_on_ground())
        spawn_on_p1(k, 0);                              /* up off the top of the screen, away from player 1: back on him */
}
void coop_after_p1(void) {
    if (ram[0x18] == 4 && ram[0x2A] < 32) play_subs |= 1u << ram[0x2A];
    if (p1_snap_ok && stair_violation_w(NX, p1_x0, p1_y0) && someone_at_edge(-1, ENT(A_X, 0) >= 0xF0 ? 0 : 1)) { /* player 1 held at the edge on stairs: he waits on his step */
        uint8_t keep[4] = {ram[0x26], ram[0x28], ram[0xF8], ram[0xFA]};
        memcpy(ram, snap_ram, 0x800); memcpy(sram, snap_sram, 0x2000);
        ram[0x26] = keep[0]; ram[0x28] = keep[1]; ram[0xF8] = keep[2]; ram[0xFA] = keep[3];
    }
    p1_snap_ok = 0;
    if (pads_zeroed) { ram[0x26] = saved_pads[0]; ram[0x28] = saved_pads[1]; ram[0xF8] = saved_pads[2]; ram[0xFA] = saved_pads[3]; pads_zeroed = 0; }
    if (in_play() && !st.p1_down && any_mate_active() &&
        ((!ram[0x3C] && (ENT(A_PS, 0) == 0x26 || ENT(A_PS, 0) == 0x2E)) ||   /* out of health (state $26 is also just being hit) */
         (ENT(A_PS, 0) & 0x7F) == 0x2C)) p1_goes_down();                    /* or down a pit */
    if (!in_play()) return;
    uint8_t s0 = ram[0x00], s1 = ram[0x01];
    for (int k = 0; k < nmates(); k++) { want_dir[k] = 2; if (mate_active(k) && in_play()) mate_turn(k); }
    ram[0x00] = s0; ram[0x01] = s1;
    if (st.p1_down) {
        static uint8_t safe[NARR]; static int have_safe;
        uint8_t ps = ENT(A_PS, 0) & 0x7F;
        if (leader() >= 0) standin_follow();
        else if ((ps == 0x2C || ps == 0x2E || ram[0xBF]) && have_safe) {   /* nobody to follow and going down a pit: kept where he last stood */
            for (int a = 0; a < NARR; a++) ENT(a, 0) = safe[a];
            ram[0xBF] = 0;
        }
        ps = ENT(A_PS, 0) & 0x7F;
        if (ps == 0x02 || ps == 0x04 || ps == 0x0A || ps == 0x18) { for (int a = 0; a < NARR; a++) safe[a] = ENT(a, 0); have_safe = 1; }
        ram[0xBF] = 0;                                  /* (the stand-in never dies) */
    }
    pusher = -2;
    if (ram[0x65] == 2 && !(ram[0x68] & 0x80)) {        /* player 1 isn't moving the camera: may a mate? */
        for (int k = 0; k < nmates(); k++) {
            if (want_dir[k] > 1 || !mate_active(k)) continue;
            if (someone_at_edge(k, want_dir[k] ? 0 : 1)) continue;
            if (pusher >= 0) break;
            pusher = k; push_dir = want_dir[k];
            ram[0x65] = (uint8_t)push_dir;
            p1_vx = ENT(A_VX, 0); p1_vxlo = ENT(A_VXLO, 0);
            ENT(A_VX, 0) = want_vx[k]; ENT(A_VXLO, 0) = want_vxlo[k];   /* the camera moves at his speed */
            break;
        }
    } else if (ram[0x65] == 2 && ram[0x68] < 0x82) {    /* a room that scrolls up and down ($CA3E moves it at slot 0's speed) */
        for (int k = 0; k < nmates(); k++) {
            if (want_dir[k] > 1 || !mate_active(k)) continue;
            if (someone_at_vedge(k, want_dir[k] == 1)) continue;   /* down: not away from someone at the top */
            pusher = k; push_dir = want_dir[k];
            ram[0x65] = (uint8_t)push_dir;
            p1_vy = ENT(A_VY, 0); p1_vylo = ENT(A_VYLO, 0);
            ENT(A_VY, 0) = want_vy[k]; ENT(A_VYLO, 0) = want_vylo[k];
            break;
        }
    }
    for (int k = 0; k < nmates(); k++)                  /* the others who wanted to scroll walk on instead */
        if (want_dir[k] <= 1 && k != pusher && mate_active(k)) step_instead(k);
}
/* after the enemies have moved and been checked against player 1: the same checks for each mate */
void coop_after_entities(void) {
    if (!in_play()) return;
    uint8_t s6c = ram[0x6C];
    for (int k = 0; k < nmates(); k++) {
        if (!mate_active(k)) continue;
        swap_in(k); turn = k;
        save_globals();
        for (int x = 1; x < 0x13; x++) {
            if (!ram[0x54E + x]) continue;
            ram[0x6C] = (uint8_t)x;
            nes_call(0xB1FB, 0, (uint8_t)x, 0, 11);
        }
        restore_globals();
        turn = -1; swap_out(k);
    }
    ram[0x6C] = s6c;
}

/* ------------------------------------------------------------------ enemies go after the nearest player
   Each enemy's movement ($FE15-$FE73 in the entity loop) reads where the player is from slot 0;
   while it moves, slot 0 is the nearest living player instead (all of him), and is put back after. */
static int tgt_k = -1;
static uint8_t tgt_sub, tgt_timer;
void coop_enemy_target_done(void);
void coop_enemy_target(void) {
    if (tgt_k >= 0) coop_enemy_target_done();
    if (!in_play() || turn >= 0) return;
    int x = ram[0x6C], ex = ENT(A_X, x), ey = ENT(A_Y, x);
    int best = -1, bd = st.p1_down ? 1 << 30 : abs(ENT(A_X, 0) - ex) + abs(ENT(A_Y, 0) - ey);
    for (int k = 0; k < nmates(); k++) {
        if (!mate_active(k)) continue;
        int d = abs(MENT(k, A_X, 0) - ex) + abs(MENT(k, A_Y, 0) - ey);
        if (d < bd) { bd = d; best = k; }
    }
    if (best < 0) return;
    /* the whole player, not just where he is: what this thing does to "the player" (an item he
       picks up: hearts, a whip upgrade, a sub-weapon, a roast; a hit) is done to him */
    tgt_sub = ram[0x2A]; tgt_timer = ram[0x30];
    swap_in(best); turn = best; tgt_k = best;
}
void coop_enemy_target_done(void) {
    if (tgt_k < 0) return;
    int k = tgt_k, upgrade = ram[0x2A] == 0x19 && tgt_sub != 0x19;
    turn = -1; swap_out(k); tgt_k = -1;
    if (upgrade) { saved_upgrade_sub = tgt_sub; saved_upgrade_timer = tgt_timer; unfreeze(k); }
}
/* a sound: not the death tune for a mate (the music plays on) */
int coop_sound(void) {
    if (A != 0x4E || (turn < 0 && !any_mate_active())) return 0;
    uint16_t lo = POP(), hi = POP();
    pc = (uint16_t)(((hi << 8) | lo) + 1);
    return 1;
}

/* ------------------------------------------------------------------ drawing
   transit: the team is between rooms: the mates aren't shown */
int rt_sprite_limit(void);
/* the sprite list starts ($8001): with flicker off, the game's rotating start ($20 += $44 each
   frame, so that crowded sprites take turns) is held still: the list is in drawing order, player 1
   first, then the mates, then everything else */
int coop_sprites_begin(void) {
    memset(rt_oam_owner_buf, 0, 64);
    if (!rt_sprite_limit() && ram[0x18] == 4) ram[0x20] = (uint8_t)(0 - 0x44);
    return 0;
}
/* the entity loop ($801B) is about to draw entity 1: player 1 is done, so the mates go next */
static uint8_t p1_off, p1_left;
int coop_draw_hook(void) {
    void coop_draw(void);
    if (ram[0x05] == 0) { p1_off = ram[0x04]; p1_left = ram[0x07]; }
    if (ram[0x05] == 1) {
        if (ram[0x18] == 4) {                            /* player 1's sprites are his (they go in front: see the sprite DMA) */
            uint8_t off = p1_off;
            for (int n = p1_left - ram[0x07]; n > 0 && n <= 64; n--, off = (uint8_t)(off + 0xC4))
                rt_oam_owner_buf[off >> 2] = 1;
        }
        coop_draw();
    }
    return 0;
}
void coop_draw(void) {
    if (ram[0x18] != 4 || transit) return;
    uint8_t s0 = ram[0x00], s1 = ram[0x01], s2 = ram[0x02], s5 = ram[0x05];
    for (int k = 0; k < nmates(); k++) {
        if (!mate_active(k)) continue;
        swap_in(k);
        for (int i = 0; i < NSLOT; i++) {
            int s = slots[i];
            if (!ENT(A_SPEC, s) || (ENT(A_STATE, s) & 0x80)) continue;
            uint8_t off = ram[0x04], left = ram[0x07];
            ram[0x05] = (uint8_t)s; ram[0x00] = ENT(A_PAL, s); ram[0x01] = ENT(A_Y, s); ram[0x02] = ENT(A_X, s);
            if (ram[0x07] < 16) continue;                /* (the sprite list is nearly full: the game would give up on it here) */
            int rr = nes_call(0x8079, 0, (uint8_t)s, 0, 13);
            if (rr < 0 && getenv("CV_DEBUGCALL"))
                fprintf(stderr, "draw ran away: left %02X off %02X mate %d slot %02X spec %02X state %02X ps %02X obj %02X x %02X y %02X pal %02X grp %02X face %02X p1grp %02X p1spec %02X\n", left, off, k, s, ENT(A_SPEC, s), ENT(A_STATE, s), ENT(A_PS, s), ENT(A_OBJ, s), ENT(A_X, s), ENT(A_Y, s), ENT(A_PAL, s), ENT(A_GROUP, s), ENT(A_FACE, s), ram[0x48C], ram[0x400]);
            for (int n = left - ram[0x07]; n > 0; n--, off = (uint8_t)(off + 0xC4))   /* the sprites he just took ($04 steps by $C4) */
                rt_oam_owner_buf[off >> 2] = (uint8_t)(k + 2);
        }
        swap_out(k);
    }
    ram[0x00] = s0; ram[0x01] = s1; ram[0x02] = s2; ram[0x05] = s5;
}


/* ------------------------------------------------------------------ the HUD
   As in the first Multivania: once anyone has joined, the game's status bar is replaced by a band
   holding players 1 and 2, and a band at the bottom of the screen holds players 3 and 4:

       P1-03 ▮▮▮▮▮▮▮▮▮▮▮▮▮▮▮▮    P2-02 ▮▮▮▮▮▮▮▮▮▮▮▮▮▮▮▮      player and spare lives, health
             ♥-05                      ♥-12                  hearts (WAIT nn, GAME OVER, PUSH START)
       TIME 0297        ENEMY ▮▮▮▮▮▮▮▮▮▮▮▮▮▮▮▮               the clock (red under 60) and the boss
       SCORE 012300                                          the team's score

   The top band covers the game's own status bar down to the line where the game's interrupt splits
   it from the play field (so that split line's stray pixels go too). In the six- and eight-player
   modes the blocks are compact ("P5-3" with three cells, hearts under it): with six, players 3-6 at
   the bottom; with eight, players 1-4 at the top and 5-8 at the bottom.
   Drawn with the game's own status-bar font, read from the cartridge's pattern ROM. */
#define FONT_BANK 0x41             /* digits at $01-$0A, '-' $0D, A-Z at $10-$29 */
#define ICON_BANK 0x42             /* the heart at $11, a health cell at $03 */
static int hud_on(void) { for (int k = 0; k < NX; k++) if (M(k).joined) return 1; return 0; }
static void hud_tile(int x, int y, int bank, int tile, uint32_t rgb) {
    const uint8_t *t = rt_chr_bank(bank) + tile * 16;
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++) {
            int px = x + c, py = y + r;
            if (px < 0 || px > 255 || py < 0 || py > 239) continue;
            int v = ((t[r] >> (7 - c)) & 1) | (((t[r + 8] >> (7 - c)) & 1) << 1);
            if (v) nes_framebuffer[py * 256 + px] = 0xFF000000u | rgb;
        }
}
static int hud_print(int x, int y, const char *s, uint32_t rgb) {
    for (; *s; s++, x += 8) {
        char ch = *s;
        if (ch >= 'A' && ch <= 'Z') hud_tile(x, y, FONT_BANK, 0x10 + ch - 'A', rgb);
        else if (ch >= '0' && ch <= '9') hud_tile(x, y, FONT_BANK, 0x01 + ch - '0', rgb);
        else if (ch == '-') hud_tile(x, y, FONT_BANK, 0x0D, rgb);
        else if (ch == '*') hud_tile(x, y, ICON_BANK, 0x11, rgb);   /* the heart */
    }
    return x;
}
static int bcd(uint8_t v) { return (v >> 4) * 10 + (v & 0x0F); }
/* the HUD's effects: a health bar that flashes white when its player is hit and blinks red when he
   is low, and a "P2" tag over a player for two seconds when he joins or comes back (and while he
   holds Select... except that Select also switches characters, so: while he holds Up and Select) */
static int fx_clock, tag_t[8], flash_t[8], was_up[8], prev_hp[8];
static int hp_of(int p) { return p == 0 ? (st.p1_down ? 0 : ram[0x3C]) : (mate_active(p - 1) ? OWN(p - 1, 0x3C) : 0); }
static uint32_t bar_colour(int p, int hp, uint32_t col) {
    if (flash_t[p] && (flash_t[p] & 4)) return rt_rgb(0x30) & 0xFFFFFF;
    if (hp > 0 && hp * 4 <= 0x40 && (fx_clock & 16)) return rt_rgb(0x16) & 0xFFFFFF;
    return col;
}
static void fx_update(void) {
    fx_clock++;
    int n = nmates() + 1;
    for (int p = 0; p < n && p < 8; p++) {
        int up = p == 0 ? !st.p1_down : mate_active(p - 1), hp = hp_of(p);
        uint8_t pad = p == 0 ? rt_pad(0) : (M(p - 1).joined ? mate_pad(p - 1) : 0);
        if (up && !was_up[p]) tag_t[p] = 120;
        if (up && (pad & BTN_UP) && (pad & BTN_SELECT) && tag_t[p] < 30) tag_t[p] = 30;
        if (up && was_up[p] && hp < prev_hp[p]) flash_t[p] = 24;
        if (tag_t[p] > 0) tag_t[p]--;
        if (flash_t[p] > 0) flash_t[p]--;
        was_up[p] = up; prev_hp[p] = hp;
    }
}
static void draw_tags(void) {
    int n = nmates() + 1, px[8], py[8], placed = 0;
    for (int p = 0; p < n && p < 8; p++) {
        if (!tag_t[p] || (p == 0 ? st.p1_down : !mate_active(p - 1))) continue;
        if (tag_t[p] < 30 && (tag_t[p] & 4)) continue;
        int x = p == 0 ? ENT(A_X, 0) : MENT(p - 1, A_X, 0), y = p == 0 ? ENT(A_Y, 0) : MENT(p - 1, A_Y, 0);
        if (y < 0x48 || y > 0xE0) continue;
        char t[4]; snprintf(t, sizeof t, "P%d", p + 1);
        int tx = x - 8, ty = y - 40;
        if (tx < 0) tx = 0;
        if (tx > 240) tx = 240;
        for (int q = 0; q < placed; q++) if (abs(px[q] - tx) < 16 && abs(py[q] - ty) < 9) { ty = py[q] - 9; q = -1; }
        if (placed < 8) { px[placed] = tx; py[placed] = ty; placed++; }
        for (int d = 0; d < 4; d++) hud_print(tx + (d == 0) - (d == 1), ty + (d == 2) - (d == 3), t, 0);
        hud_print(tx, ty, t, rt_rgb(main_colour(p)) & 0xFFFFFF);
    }
}
/* a tile of the status bar's own (bank, tile), its colours 1-3 drawn in c1-c3 (0: not drawn) */
static void hud_tile3(int x, int y, int bank, int tile, uint32_t c1, uint32_t c2, uint32_t c3) {
    const uint8_t *t = rt_chr_bank(bank) + tile * 16;
    uint32_t cs[4] = {0, c1, c2, c3};
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++) {
            int px = x + c, py = y + r;
            if (px < 0 || px > 255 || py < 0 || py > 239) continue;
            int v = ((t[r] >> (7 - c)) & 1) | (((t[r + 8] >> (7 - c)) & 1) << 1);
            if (v && cs[v]) nes_framebuffer[py * 256 + px] = 0xFF000000u | cs[v];
        }
}
/* a health bar of the status bar's own cells ($83 two full, $84 one, $85 none), `tiles` long,
   `halves` of them lit in the player's colour */
static void hud_bar(int x, int y, int tiles, int halves, uint32_t col) {
    uint32_t grey = rt_rgb(0x00) & 0xFFFFFF;
    for (int t = 0; t < tiles; t++) {
        int kk = halves - t * 2;
        hud_tile3(x + t * 8, y, ICON_BANK, kk >= 2 ? 0x03 : kk == 1 ? 0x04 : 0x05, col, col, grey);
    }
}
/* a sub-weapon's icon, as the status bar shows it: the game's own sprite for it ($8079 with the
   status bar's icon slot $18 standing in), drawn from the sprite patterns the status bar shows */
static const uint8_t icon_spec[9][3] = {           /* sub-weapon -> sprite, group, palette (slot $18's) */
    {0,0,0}, {0x46,0,0}, {0x42,0,0}, {0x4E,0,0}, {0x50,0,0}, {0x52,2,3}, {0x54,2,0}, {0x4E,2,0}, {0x4E,0,0} };
const uint8_t *rt_status_sp_page(int k);
static void hud_icon(int x, int y, int sub) {
    int nes_call(uint16_t addr, uint8_t a, uint8_t x, uint8_t y, int use_bank);
    if (sub <= 0 || sub > 8) return;
    static uint8_t keep[0x300];
    memcpy(keep, ram, 0x300);                       /* (zero page, stack and the sprite page: put back after) */
    uint8_t ks[NARR]; for (int a = 0; a < NARR && a < 7; a++) ks[a] = ENT(a, 0x18);
    ENT(A_SPEC, 0x18) = icon_spec[sub][0]; ENT(A_GROUP, 0x18) = icon_spec[sub][1]; ENT(A_FACE, 0x18) = 0;
    ram[0x00] = icon_spec[sub][2]; ram[0x01] = 0x80; ram[0x02] = 0x80; ram[0x04] = 0; ram[0x05] = 0x18; ram[0x07] = 0x10;
    int ok = nes_call(0x8079, 0, 0x18, 0, 13) >= 0;
    int used = 0x10 - ram[0x07];
    uint8_t spr[16][4]; int n = 0;
    for (int i = 0, off = 0; ok && i < used && i < 16; i++, off = (off + 0xC4) & 0xFF) memcpy(spr[n++], ram + 0x200 + off, 4);
    memcpy(ram, keep, 0x300);
    for (int a = 0; a < 7; a++) ENT(a, 0x18) = ks[a];
    const uint8_t *pal = rt_pal();
    for (int i = 0; i < n; i++) {                   /* 8x16 sprites, placed as the game placed them around (128, 128) */
        int sy = spr[i][0] + 1 - 0x80 + y, tile = spr[i][1], at = spr[i][2], sx = spr[i][3] - 0x80 + x;
        if (spr[i][0] >= 0xEF) continue;
        const uint8_t *page = rt_status_sp_page((tile & 1) * 4 + ((tile & 0xFE) >> 6));
        for (int half = 0; half < 2; half++) {
            int tt = ((tile & 0xFE) + half) & 0x3F;
            const uint8_t *tp = page + tt * 16;
            for (int r = 0; r < 8; r++) for (int c = 0; c < 8; c++) {
                int rr = (at & 0x80) ? 7 - r : r, cc = (at & 0x40) ? 7 - c : c;
                int v = ((tp[rr] >> (7 - cc)) & 1) | (((tp[rr + 8] >> (7 - cc)) & 1) << 1);
                int py = sy + ((at & 0x80) ? (1 - half) * 8 : half * 8) + r, px = sx + c;
                if (!v || px < 0 || px > 255 || py < 0 || py > 239) continue;
                nes_framebuffer[py * 256 + px] = rt_rgb(pal[0x10 + (at & 3) * 4 + v]);
            }
        }
    }
}
typedef struct { int joined, lives, hp, hearts, mul, sub, down, out, wait; } hud_info;
static hud_info hud_of(int p) {
    hud_info h = {0};
    int k = p - 1;
    h.joined = p == 0 || M(k).joined;
    if (p == 0) {
        h.lives = st.p1_out ? 0 : bcd(ram[0x35]); h.hp = st.p1_down ? 0 : ram[0x3C]; h.hearts = bcd(ram[0x84]);
        h.down = st.p1_down; h.out = st.p1_out; h.wait = st.p1_respawn;
        h.sub = ram[0x3B] ? ram[0x86] : ram[0x85]; h.mul = ram[0x3B] ? ram[0x88] : ram[0x87];
    } else if (h.joined) {
        h.lives = M(k).out ? 0 : M(k).lives; h.hp = (mate_active(k) || M(k).pending) ? OWN(k, 0x3C) : 0;
        h.down = M(k).dead; h.out = M(k).out; h.wait = M(k).respawn; h.hearts = bcd(OWN(k, 0x84));
        h.sub = OWN(k, 0x3B) ? OWN(k, 0x86) : OWN(k, 0x85); h.mul = OWN(k, 0x3B) ? OWN(k, 0x88) : OWN(k, 0x87);
    }
    return h;
}
/* one player's block, 128 pixels wide, as in the first Multivania:
       P1-03 [health bar ]  [icon]
             ♥-05 II        [icon]                                                      */
static void hud_block(int p, int x, int y) {
    uint32_t col = rt_rgb(main_colour(p)) & 0xFFFFFF, white = rt_rgb(0x30) & 0xFFFFFF;
    hud_info h = hud_of(p);
    char t[24];
    if (!h.joined) {
        snprintf(t, sizeof t, "P%d", p + 1); hud_print(x, y, t, col);
        if ((fx_clock / 30) & 1) hud_print(x, y + 8, "PUSH START", white);
        return;
    }
    snprintf(t, sizeof t, "P%d-%02d", p + 1, h.lives > 99 ? 99 : h.lives);
    hud_print(x, y, t, col);
    hud_bar(x + 40, y, 8, h.down ? 0 : (h.hp + 3) / 4, bar_colour(p, h.hp, col));   /* 64 health = 16 halves */
    if (h.down) {
        if (h.out) hud_print(x, y + 8, "GAME OVER", white);
        else { snprintf(t, sizeof t, "WAIT %02d", (h.wait + 59) / 60); hud_print(x + 40, y + 8, t, white); }
        return;
    }
    hud_tile3(x + 40, y + 8, ICON_BANK, 0x11, rt_rgb(0x16) & 0xFFFFFF, rt_rgb(0x30) & 0xFFFFFF, rt_rgb(0x26) & 0xFFFFFF);   /* the heart */
    snprintf(t, sizeof t, "-%02d", h.hearts > 99 ? 99 : h.hearts);
    hud_print(x + 48, y + 8, t, white);
    if (h.mul == 1) hud_print(x + 80, y + 8, "II", white);
    else if (h.mul >= 2) hud_print(x + 80, y + 8, "III", white);
    hud_icon(x + 106, y - 1, h.sub);
}
/* the compact block for six and eight players, 64 pixels wide:
       P5-3 [bar]          player, lives, a 3-tile health bar
       ♥05 II              hearts and double/triple shot (or WAIT nn / OUT / START) */
static void hud_compact(int p, int x, int y) {
    uint32_t col = rt_rgb(main_colour(p)) & 0xFFFFFF, white = rt_rgb(0x30) & 0xFFFFFF;
    hud_info h = hud_of(p);
    char t[24];
    if (!h.joined) {
        snprintf(t, sizeof t, "P%d", p + 1); hud_print(x, y, t, col);
        if ((fx_clock / 30) & 1) hud_print(x, y + 8, "START", white);
        return;
    }
    snprintf(t, sizeof t, "P%d-%d", p + 1, h.lives > 9 ? 9 : h.lives);
    hud_print(x, y, t, col);
    int halves = h.down ? 0 : (h.hp * 6 + 63) / 64; if (halves > 6) halves = 6;
    hud_bar(x + 32, y, 3, halves, bar_colour(p, h.hp, col));
    if (h.down) {
        if (h.out) hud_print(x, y + 8, "OUT", white);
        else { snprintf(t, sizeof t, "WAIT%02d", (h.wait + 59) / 60); hud_print(x, y + 8, t, white); }
        return;
    }
    hud_tile3(x, y + 8, ICON_BANK, 0x11, rt_rgb(0x16) & 0xFFFFFF, rt_rgb(0x30) & 0xFFFFFF, rt_rgb(0x26) & 0xFFFFFF);
    snprintf(t, sizeof t, "%02d", h.hearts > 99 ? 99 : h.hearts);
    hud_print(x + 8, y + 8, t, white);
    if (h.mul == 1) hud_print(x + 32, y + 8, "II", white);
    else if (h.mul >= 2) hud_print(x + 32, y + 8, "III", white);
}
static void hud_fill(int y0, int y1) {
    for (int y = y0; y <= y1 && y < 240; y++) for (int x = 0; x < 256; x++) nes_framebuffer[y * 256 + x] = 0xFF000000u;
}
int rt_status_split(void);
static void draw_hud(void) {
    if (!hud_on() || ram[0x18] != 4 || ram[0x2A] < 2) return;   /* in a level (not while it loads) */
    int split = rt_status_split();
    if (split < 24 || split > 64) return;               /* no status bar on this screen */
    int n = nmates() + 1;
    fx_update();
    if (in_play()) draw_tags();
    int rt_status_end(void);
    int end = rt_status_end();
    int top = (end > split && end < 64 ? end : split) + 1;
    hud_fill(0, top < 47 ? 47 : top);                   /* the top band: nothing of the game's status bar shows through */
    if (n <= 6) { hud_block(0, 4, 15); hud_block(1, 132, 15); }
    else for (int p = 0; p < 4; p++) hud_compact(p, 2 + p * 64, 15);
    /* the boss's health under them, while he's being fought */
    if (ram[0x3D] && ram[0x3D] < 0x40) {
        hud_print(44, 35, "BOSS", rt_rgb(0x30) & 0xFFFFFF);
        hud_bar(84, 35, 16, (ram[0x3D] + 1) / 2, rt_rgb(0x16) & 0xFFFFFF);   /* 64 health = 32 halves */
    }
    /* the bottom band */
    if (n <= 4) {
        if (n > 2) { hud_fill(224, 239); hud_block(2, 4, 224); if (n > 3) hud_block(3, 132, 224); }
    } else {
        hud_fill(224, 239);
        for (int s = 0; s < 4; s++) hud_compact(n >= 7 ? 4 + s : 2 + s, 2 + s * 64, 224);
    }
}

/* ------------------------------------------------------------------ the frame hook and save states */
static int join_wanted[NX];
static int restarted, was_playing, last_block = -1, last_room = -1, last_cam = -1;
static int cam_now(void) { return ram[0x57] << 8 | ram[0x56]; }
static int room_id(void) { return ram[0x32] << 16 | ram[0x33] << 8 | ram[0x34]; }
static void draw_hud(void);
void xp_frame(void) {
    static int god = -1;                          /* testing: CV_GOD=1 keeps everyone's health and the clock full */
    if (god < 0) god = getenv("CV_GOD") != 0;
    if (god && ram[0x18] == 4) {
        if (ram[0x3C]) ram[0x3C] = 0x40;
        for (int k = 0; k < nmates(); k++) if (mate_active(k) && OWN(k, 0x3C)) OWN(k, 0x3C) = 0x40;
        if (ram[0x2A] != 0x11) ram[0x7F] = 0x05;   /* (not while the clock is counted into the score) */
    }
    if (ram[0x18] != 4) {
        if (st.p1_down && ram[0x18] != 5) {             /* out of the level (the map between stages): player 1 is himself again */
            st.p1_down = 0; ENT(A_STATE, 0) &= 0x7F; ram[0x3C] = 0x40; ram[0x80] = 0;
            if (st.p1_out) { st.p1_out = 0; ram[0x35] = 2; }
        }
        was_playing = 0; transit = 1; restarted = 1; return;
    }
    int playing = in_play();
    uint8_t sub = ram[0x2A];
    if (!playing && (room_change_sub(sub) ||
                     (last_cam >= 0 && (last_room != room_id() || abs(cam_now() - last_cam) > 8))))
        transit = 1;                                    /* a door or stairs to another room, a new block: the screen moves (not a whip upgrade's pause) */
    if (playing) {
        int moved = last_room != room_id() || (last_cam >= 0 && !st.p1_down && abs(cam_now() - last_cam) > 64);   /* (player 1's stand-in moving to another mate isn't a jump) */
        if (transit && !moved && !restarted) transit = 0;   /* back from a pause in the play (a door opening, say): as they were */
        if (transit || moved) {
            transit = 0;                    /* a new room (or the screen jumped): everyone comes along */
            int new_block = block_id() != last_block;
            if (st.p1_out && new_block) { st.p1_out = 0; ram[0x35] = 2; st.p1_respawn = 1; }   /* out of lives: back for the next block */
            for (int k = 0; k < nmates(); k++) {
                if (!M(k).joined) continue;
                if (M(k).out && new_block) { M(k).out = 0; M(k).lives = 2; M(k).dead = 1; M(k).respawn = 1; OWN(k, 0x3C) = 0x40; }
                if (mate_active(k)) M(k).pending = 1;   /* through the door with him: shown once he stands in the new room */
                else if (M(k).dead && !M(k).out && restarted) { spawn_on_p1(k, 1); M(k).respawn = 0; }   /* a restart: everyone */
            }
            last_block = block_id();
            restarted = 0;
        }
        last_room = room_id(); last_cam = cam_now();
        if (st.p1_down) ENT(A_STATE, 0) |= 0x80;      /* the stand-in is never seen */
        if (st.p1_down && !any_mate_alive()) team_wiped();   /* (a mate on his way into the room is still up) */
        else if (st.p1_down && !st.p1_out && --st.p1_respawn <= 0) {
            int l = leader();
            uint8_t ps = l >= 0 ? MENT(l, A_PS, 0) : 0;
            if (l >= 0 && (ps == 0x02 || ps == 0x04 || ps == 0x0A || ps == 0x18)) {   /* back on the leader, standing */
                standin_follow();
                ENT(A_STATE, 0) &= 0x7F; ram[0x80] = 0x40; ram[0x3C] = 0x40;
                st.p1_down = 0;
            } else st.p1_respawn = 1;
        }
        for (int k = 0; k < nmates(); k++)            /* (not on the stairs he came in by: on the ground, no flashing) */
            if (M(k).pending) {                        /* (player 1 down: on his stand-in, which the game took through) */
                uint8_t y = ENT(A_Y, 0);
                ++M(k).pending;
                if (p1_on_ground() || (on_stairs(ENT(A_PS, 0)) && (st.p1_down || (M(k).pending > 45 && ((y >= 0x40 && y <= 0xD0) || M(k).pending > 240))))) { M(k).pending = 0; spawn_on_p1_ex(k, 0, 0); }
                else if (M(k).pending > 600) M(k).pending = 0;   /* (ten seconds and still nowhere to stand: back where he was) */
            }
        for (int k = 0; k < nmates(); k++) {          /* downed mates come back on player 1 */
            if (!M(k).joined || !M(k).dead || M(k).out) continue;
            if (M(k).respawn > 1) { M(k).respawn--; continue; }
            if (!st.p1_down && can_join_on_p1()) { spawn_on_p1(k, 1); M(k).respawn = 0; }
        }
    }
    was_playing = playing;
    for (int k = 0; k < nmates(); k++) {
        uint8_t pad = mate_pad(k);
        if (!M(k).joined && (pad & BTN_START)) join_wanted[k] = 1;
        if (!M(k).joined && join_wanted[k] && in_play() && can_join_on_p1()) {
            join_wanted[k] = 0;
            spawn_on_p1(k, 1);
            M(k).joined = 1; M(k).lives = 3;
            M(k).prev_pad = game_order(pad);
        }
    }
    const uint8_t *pal = rt_pal();
    for (int k = 0; k < NX; k++) {                      /* each mate: his character's patterns and colours, in his colour */
        int c = mate_char(k);
        rt_set_owner_chr(k + 2, 0, char_chr[c]); rt_set_owner_chr(k + 2, 1, char_chr[c] + 1);
        /* as in Multivania II: the clothes take the player's colour (a middle shade of it; Sypha's
           white robe the bright one), skin and highlights stay the character's own */
        uint8_t mc = main_colour(k + 1), mid = (uint8_t)(mc >= 0x20 ? mc - 0x10 : mc);
        for (int i = 0; i < 3; i++) {
            uint8_t v = char_pal[c][i];
            if (i == char_colour_entry[c]) v = c == 1 ? mc : mid;
            rt_set_owner_colour(k + 2, 0x11 + i, pal[0x11 + i], v);
        }
    }
    draw_hud();
}
size_t xp_state_size(void) { return sizeof st; }
void xp_state_save(uint8_t *p) { memcpy(p, &st, sizeof st); }
void xp_state_load(const uint8_t *p) {
    memcpy(&st, p, sizeof st);
    /* (where the team was is in the state: carry on from it, with no regrouping) */
    if (ram[0x18] == 4) {
        last_room = room_id(); last_cam = cam_now(); last_block = block_id();
        was_playing = in_play(); restarted = 0; transit = 0;
    }
}

/* ------------------------------------------------------------------ testing */
void coop_diff(uint16_t addr, int use_bank) {           /* testing: what a routine changes (then undone) */
    int nes_call(uint16_t addr, uint8_t a, uint8_t x, uint8_t y, int use_bank);
    static uint8_t before[0x800], sb[0x2000];
    memcpy(before, ram, 0x800); memcpy(sb, sram, 0x2000);
    nes_call(addr, 0, 0, 0, use_bank);
    printf("DIFF");
    for (int i = 0; i < 0x800; i++) if (ram[i] != before[i] && (i < 0x100 || i >= 0x200)) printf(" %03X", i);
    printf("\n");
    memcpy(ram, before, 0x800); memcpy(sram, sb, 0x2000);
}
void coop_dump(int fr) {                                  /* testing: all of RAM */
    printf("RAM%d", fr);
    for (int i = 0; i < 0x800; i++) printf("%s%02X", i % 32 ? "" : " ", ram[i]);
    printf("\n");
}
const uint8_t *rt_pal(void);
void coop_pal(void) { const uint8_t *p = rt_pal(); printf("PAL"); for (int i = 0; i < 32; i++) printf(" %02X", p[i]); printf("\n"); }
const uint8_t *nes_debug_oam(void);
void coop_oam(void) { const uint8_t *o = nes_debug_oam(); printf("OAM"); for (int i = 0; i < 64; i++) if (o[i*4] < 0xEF) printf(" %02X:%02X/%02X@%02X,%02X", i*4, o[i*4+1], o[i*4+2], o[i*4+3], o[i*4]); printf("\n"); }
void coop_debug_mate_to_p1(void) { if (M(0).joined) { { int e = getenv("CV_ENT") ? atoi(getenv("CV_ENT")) : 1; MENT(0, A_X, 0) = (uint8_t)(ENT(A_X, e) - 0x18); MENT(0, A_Y, 0) = (uint8_t)(ENT(A_Y, e) + (getenv("CV_DY") ? atoi(getenv("CV_DY")) : 0)); } MENT(0, A_FACE, 0) = 0; } }   /* testing: player 2 next to entity 1 */
void coop_debug_mate_y(int y) { (void)y; }
void coop_debug_mate_hp(int hp) { OWN(0, 0x3C) = (uint8_t)hp; if (hp <= 1) OWN(0, 0x81) = 0x21; }   /* testing: player 2's health (1 or 0: and a hit) */
void coop_debug_mate_lives(int n) { M(0).lives = n; }
const uint8_t *rt_ntram(void);
void coop_nt(void) { const uint8_t *n = rt_ntram(); for (int r = 0; r < 30; r++) { printf("NT%02d", r); for (int c = 0; c < 32; c++) printf(" %02X", n[r * 32 + c]); printf("\n"); } }
void coop_debug(int fr) {
    int rt_status_split(void);
    printf("F%d split%d", fr, rt_status_split());
    for (int k = 0; k < 3; k++) if (M(k).joined) printf(" m%d x%02X y%02X ps%02X obj%02X hp%02X bf%02X h%02X w%02X sw%02X d%d o%d l%d r%d", k, MENT(k, A_X, 0), MENT(k, A_Y, 0), MENT(k, A_PS, 0), MENT(k, A_OBJ, 0), OWN(k, 0x3C), OWN(k, 0xBF), OWN(k, 0x84), OWN(k, 0x8E), OWN(k, 0x85), M(k).dead, M(k).out, M(k).lives, M(k).respawn);
    for (const char *e = getenv("CV_PEEK"); e && *e; ) { unsigned a = (unsigned)strtoul(e, (char **)&e, 16); printf(" %03X=%02X", a, ram[a & 0x7FF]); while (*e == ',') e++; }
    printf("\n");
}


/* ------------------------------------------------------------------ testing: a simple player bot (headless CV_BOT) */
uint8_t coop_bot(int p, int fr) {
    static int dir[8] = {1,1,1,1,1,1,1,1}, lastx[8], still[8], tries[8], mode[8], mt[8];
    int x, y, ok;
    if (p == 0) { x = ENT(A_X, 0); y = ENT(A_Y, 0); ok = !st.p1_down; }
    else { int k = p - 1; if (!M(k).joined) return (fr % 60 == p * 7) ? 0x08 : 0; x = MENT(k, A_X, 0); y = MENT(k, A_Y, 0); ok = mate_active(k); }
    (void)y;
    if (!ok || ram[0x18] != 4) return (ram[0x18] != 4 && fr % 90 == 0) ? 0x08 : 0;   /* (start through screens) */
    int wx = x + ram[0x56] + ram[0x57] * 256;
    if (abs(wx - lastx[p]) <= 1) still[p]++; else { still[p] = 0; tries[p] = 0; }
    lastx[p] = wx;
    uint8_t d = dir[p] > 0 ? 0x80 : 0x40, b = d;
    if (mode[p]) {                                         /* trying the stairs */
        b = (mode[p] == 1 ? 0x10 : 0x20) | d;
        if (--mt[p] <= 0) { mode[p] = 0; }
    } else if (still[p] > 10) {
        if (still[p] % 24 < 10) b |= 0x01;                 /* jump */
        if (still[p] > 90) { tries[p]++; still[p] = 0;
            if (tries[p] == 1) { mode[p] = 1; mt[p] = 90; } else if (tries[p] == 2) { mode[p] = 2; mt[p] = 90; }
            else { dir[p] = -dir[p]; tries[p] = 0; } }
    }
    if (p && !mode[p] && still[p] < 10) {                   /* the others keep with player 1 */
        int px = ENT(A_X, 0);
        if (abs(px - x) > 0x30) b = (b & ~0xC0) | (px > x ? 0x80 : 0x40); else b = (b & ~0xC0) | (dir[0] > 0 ? 0x80 : 0x40);
    }
    if ((fr + p * 9) % 48 < 3) b |= 0x02;                   /* whip */
    if (ram[0x3D] < 0x40 && fr % 50 < 25) b = (b & ~0xC0) | (fr % 100 < 50 ? 0x40 : 0x80) | ((fr % 30) < 6 ? 1 : 0);   /* a boss: stand and fight */
    return b;
}
