/* Multivania III. Copyright (C) 2026 the Multivania contributors.
   SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE). This program comes with ABSOLUTELY NO WARRANTY. */
/* Test harness: runs the port without a window, with scripted input.
   usage: cv3_headless ROM FRAMES SCRIPT OUTDIR [extra_cycles]
   SCRIPT lines: "<frame> <buttons-hex>" (player 1, held until the next line),
                 "p2 ... p8 <frame> <buttons-hex>" (players 2-8), "shot <frame>", "save <frame> <file>"
   Environment: CV_PEEK="addr,addr,..."  print those bytes every CV_PEEKN frames (default 10)
                CV_LOADSTATE="file:frame" start from a saved state
                CV_PROFILE=file           write the addresses the interpreter ran (for recomp.py)
                CV_SRAM=file              battery RAM: loaded at start, written at the end */
#include "nes.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

uint8_t rt_sram_read(uint16_t a);
void rt_sram_write(uint16_t a, uint8_t v);

static void save_ppm(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6 256 240 255\n");
    for (int i = 0; i < 256 * 240; i++) {
        uint32_t c = nes_framebuffer[i];
        uint8_t px[3] = {(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c};
        fwrite(px, 1, 3, f);
    }
    fclose(f);
}

typedef struct { int frame, pad, val; } ev_t;
typedef struct { int frame; char file[256]; } sv_t;

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: %s ROM FRAMES SCRIPT OUTDIR [extra_cycles]\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    static uint8_t rom[1 << 20];
    size_t n = fread(rom, 1, sizeof rom, f); fclose(f);
    nes_config cfg = {0, 0, 48000};
    if (argc > 5) cfg.extra_cycles = atoi(argv[5]);
    if (getenv("CV_FLICKER")) cfg.sprite_limit = 1;
    const char *err = nes_load(rom, n, &cfg);
    if (err) { fprintf(stderr, "load: %s\n", err); return 1; }
    int frames = atoi(argv[2]);
    static ev_t ev[1 << 16]; static int shots[4096]; static sv_t saves[64];
    int ne = 0, ns = 0, nsv = 0;
    FILE *s = fopen(argv[3], "r");
    char line[512];
    while (s && fgets(line, sizeof line, s)) {
        int a, b;
        if (sscanf(line, "shot %d", &a) == 1) shots[ns++] = a;
        else if (nsv < 64 && sscanf(line, "save %d %255s", &saves[nsv].frame, saves[nsv].file) == 2) nsv++;
        else if (line[0] == 'p' && line[1] >= '2' && line[1] <= '8' && sscanf(line + 3, "%d %x", &a, &b) == 2) ev[ne++] = (ev_t){a, line[1] - '1', b};
        else if (sscanf(line, "%d %x", &a, &b) == 2) ev[ne++] = (ev_t){a, 0, b};
    }
    if (s) fclose(s);
    const char *sramf = getenv("CV_SRAM");
    if (sramf) {
        FILE *sf = fopen(sramf, "rb");
        if (sf) { uint8_t b[0x2000]; if (fread(b, 1, sizeof b, sf) == sizeof b) for (int i = 0; i < 0x2000; i++) rt_sram_write((uint16_t)(0x6000 + i), b[i]); fclose(sf); }
    }
    int fr0 = 0;
    if (getenv("CV_LOADSTATE")) {
        char path[512]; int fs = 0; strncpy(path, getenv("CV_LOADSTATE"), 511); path[511] = 0;
        char *c = strrchr(path, ':'); if (c) { *c = 0; fs = atoi(c + 1); }
        FILE *sf = fopen(path, "rb"); size_t sz = nes_state_size(); uint8_t *sb = malloc(sz);
        if (sf && fread(sb, 1, sz, sf) == sz) { nes_state_load(sb); fr0 = fs; } else fprintf(stderr, "LOADSTATE failed\n");
        if (sf) fclose(sf);
        free(sb);
    }
    { extern int force_interp, watch_addr; if (getenv("CV_WATCH")) { force_interp = 1; watch_addr = (int)strtol(getenv("CV_WATCH"), 0, 16); } }
    if (getenv("CV_MAXP")) nes_max_players = atoi(getenv("CV_MAXP"));
    const char *peek = getenv("CV_PEEK");
    int peekn = getenv("CV_PEEKN") ? atoi(getenv("CV_PEEKN")) : 10;
    uint8_t cur[8] = {0};
    clock_t t0 = clock();
    for (int fr = fr0; fr < frames; fr++) {
        for (int i = 0; i < ne; i++) if (ev[i].frame <= fr) cur[ev[i].pad] = (uint8_t)ev[i].val;   /* the last one at or before this frame wins */
        for (int p = 0; p < 8; p++) nes_set_buttons(p, cur[p]);
        if (getenv("CV_BOT") && fr >= atoi(getenv("CV_BOT"))) {   /* testing: players driven by a simple bot */
            extern uint8_t coop_bot(int, int); int n = getenv("CV_BOTN") ? atoi(getenv("CV_BOTN")) : 1;
            for (int p = 0; p < n; p++) nes_set_buttons(p, coop_bot(p, fr));
        }
        { extern int ppu_log; ppu_log = getenv("CV_PPULOG") && fr == atoi(getenv("CV_PPULOG")); }
        if (getenv("CV_MATE_TO_P1") && fr == atoi(getenv("CV_MATE_TO_P1"))) { extern void coop_debug_mate_to_p1(void); coop_debug_mate_to_p1(); }
        if (getenv("CV_MATE_Y")) { int f2, y; if (sscanf(getenv("CV_MATE_Y"), "%d:%x", &f2, &y) == 2 && f2 == fr) { extern void coop_debug_mate_y(int); coop_debug_mate_y(y); } }
        if (getenv("CV_MATE_LIVES")) { int f2, v; if (sscanf(getenv("CV_MATE_LIVES"), "%d:%x", &f2, &v) == 2 && f2 == fr) { extern void coop_debug_mate_lives(int); coop_debug_mate_lives(v); } }
        if (getenv("CV_MATE_HP")) { int f2, v; if (sscanf(getenv("CV_MATE_HP"), "%d:%x", &f2, &v) == 2 && f2 == fr) { extern void coop_debug_mate_hp(int); coop_debug_mate_hp(v); } }
        if (getenv("CV_NT") && fr == atoi(getenv("CV_NT"))) { extern void coop_nt(void); extern void rt_debug_chr(void); coop_nt(); rt_debug_chr(); }
        if (getenv("CV_RAMSET")) {   /* "frame:addr:val,..." poke memory before that frame */
            char tmp[512]; strncpy(tmp, getenv("CV_RAMSET"), 511); tmp[511] = 0;
            for (char *t = strtok(tmp, ","); t; t = strtok(0, ",")) {
                int f2, ad, v; if (sscanf(t, "%d:%x:%x", &f2, &ad, &v) == 3 && f2 == fr) { extern uint8_t ram[0x800]; if (ad >= 0x6000) rt_sram_write((uint16_t)ad, (uint8_t)v); else ram[ad & 0x7FF] = (uint8_t)v; }
            }
        }
        if (getenv("CV_RESET") && fr == atoi(getenv("CV_RESET"))) nes_reset();
        nes_run_frame();
        if (getenv("CV_DIFF")) {   /* "addr:bank:frame,frame,...": what a routine changes, at those frames */
            int ad, bk; char fl[400]; extern void coop_diff(uint16_t, int);
            int f0, f1;
            if (sscanf(getenv("CV_DIFF"), "%x:%d:%d-%d", &ad, &bk, &f0, &f1) == 4) { if (fr >= f0 && fr <= f1) { printf("F%d ", fr); coop_diff((uint16_t)ad, bk); } }
            else if (sscanf(getenv("CV_DIFF"), "%x:%d:%399s", &ad, &bk, fl) == 3) {
                for (char *t = strtok(fl, ","); t; t = strtok(0, ",")) if (atoi(t) == fr) { printf("F%d ", fr); coop_diff((uint16_t)ad, bk); }
            }
        }
        for (int i = 0; i < ns; i++) if (shots[i] == fr) {
            char p[512]; snprintf(p, sizeof p, "%s/f%05d.ppm", argv[4], fr); save_ppm(p);
        }
        for (int i = 0; i < nsv; i++) if (saves[i].frame == fr) {
            size_t sz = nes_state_size(); uint8_t *sb = malloc(sz); nes_state_save(sb);
            FILE *sf = fopen(saves[i].file, "wb"); if (sf) { fwrite(sb, 1, sz, sf); fclose(sf); }
            free(sb);
        }
        if (getenv("CV_COOP") && fr % peekn == 0) { extern void coop_debug(int); extern void coop_dump(int); coop_debug(fr); if (getenv("CV_COOPDUMP")) coop_dump(fr); if (getenv("CV_OAM")) { extern void coop_oam(void); coop_oam(); } if (getenv("CV_PAL")) { extern void coop_pal(void); coop_pal(); } }
        if (peek && fr % peekn == 0) {
            char tmp[512]; strncpy(tmp, peek, 511); tmp[511] = 0; printf("K%d", fr);
            for (char *t = strtok(tmp, ","); t; t = strtok(0, ",")) {
                int ad = (int)strtol(t, 0, 16);
                printf(" %04X=%02X", ad, ad >= 0x6000 && ad < 0x8000 ? rt_sram_read((uint16_t)ad) : nes_peek((uint16_t)ad));
            }
            printf("\n");
        }
    }
    double secs = (double)(clock() - t0) / CLOCKS_PER_SEC;
    printf("%d frames in %.2fs (%.0f fps); interpreter instructions: %llu\n", frames - fr0, secs, (frames - fr0) / (secs > 0 ? secs : 1),
           (unsigned long long)nes_interp_count);
    if (getenv("CV_PROFILE")) nes_profile_dump(getenv("CV_PROFILE"));
    if (sramf) {
        FILE *sf = fopen(sramf, "wb");
        if (sf) { for (int i = 0; i < 0x2000; i++) fputc(rt_sram_read((uint16_t)(0x6000 + i)), sf); fclose(sf); }
    }
    return 0;
}
