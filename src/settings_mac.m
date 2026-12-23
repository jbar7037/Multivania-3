/* Multivania III. Copyright (C) 2026 the Multivania contributors.
   SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE). This program comes with ABSOLUTELY NO WARRANTY. */
// Settings model: defaults, saving/loading (NSUserDefaults), key and controller names.
#import "settings_mac.h"

Settings gSettings;
const uint8_t kActionBit[ACT_COUNT] = {BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_A, BTN_B, BTN_START, BTN_SELECT};
NSString *const kActionNames[ACT_COUNT] = {@"Up", @"Down", @"Left", @"Right", @"Jump (A)", @"Whip (B)", @"Start", @"Select"};

#define SETTINGS_VERSION 3                 /* 3: eight players */
static NSString *const kDefaultsKey = @"MultivaniaIISettings";

/* keyboard defaults: P1 arrows/Z/X/Return/Tab, P2 WASD/F/G/1/2, P3 IJKL/N/M/7/8, P4 unbound */
static const int kDefaultKeys[NPLAYERS][ACT_COUNT] = {
    {126, 125, 123, 124, 7, 6, 36, 48},
    {13, 1, 0, 2, 5, 3, 18, 19},
    {34, 40, 38, 37, 46, 45, 26, 28},
    {KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE},
    {KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE},
    {KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE},
    {KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE},
    {KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE, KEY_NONE},
};

void settings_defaults_for_player(Settings *s, int p) {
    for (int a = 0; a < ACT_COUNT; a++) {
        s->key[p][a][0] = kDefaultKeys[p][a];
        s->key[p][a][1] = KEY_NONE;
    }
    static const int pad[ACT_COUNT][NSLOTS] = {
        {PE_DUP, PE_LSUP}, {PE_DDOWN, PE_LSDOWN}, {PE_DLEFT, PE_LSLEFT}, {PE_DRIGHT, PE_LSRIGHT},
        {PE_B, PE_Y},          /* jump: right face button (and top) */
        {PE_A, PE_X},          /* whip: bottom face button (and left) */
        {PE_MENU, PE_NONE}, {PE_OPTIONS, PE_NONE},
    };
    for (int a = 0; a < ACT_COUNT; a++)
        for (int k = 0; k < NSLOTS; k++) s->pad[p][a][k] = pad[a][k];
    s->controller_for[p] = PAD_AUTO;
}

void settings_defaults(Settings *s) {
    memset(s, 0, sizeof *s);
    s->version = SETTINGS_VERSION;
    for (int p = 0; p < NPLAYERS; p++) settings_defaults_for_player(s, p);
    s->scale = 3;
    s->square_pixels = 0;
    s->scanlines = 0;
    s->volume = 100;
    s->original_flicker = 0;
    s->original_slowdown = 0;
    s->show_fps = 0;
    static const int colour[NPLAYERS] = {0, 6, 10, 13, 4, 1, 9, 14};   /* classic green blue purple gold red cyan pink */
    s->max_players = 4;
    for (int p = 0; p < NPLAYERS; p++) s->player_colour[p] = colour[p];
    s->picture_palette = 0;
    s->saturation = 100; s->brightness = 0; s->contrast = 100; s->gamma = 100;
    s->smooth = 0;
}

const PicturePreset kPicturePresets[] = {
    /* name             palette sat bright contrast gamma scanlines smooth */
    {"Original",          0, 100,  0, 100, 100,  0, 0},
    {"Vivid",             0, 140,  0, 108, 100,  0, 0},
    {"Extra Vivid",       0, 180,  3, 115, 105,  0, 0},
    {"Bright Arcade",     0, 125,  8, 105, 120,  0, 0},
    {"Retro TV",          1, 110,  0, 100, 100, 45, 1},
    {"Dark Castle",       0, 115, -8, 125,  90, 20, 0},
    {"Soft Pastel",       0,  70,  8,  90, 110,  0, 1},
    {"Old Film",          2, 100,  0, 110, 100, 30, 0},
    {"Black & White",     3, 100,  0, 115, 100,  0, 0},
};
const int kPicturePresetCount = sizeof kPicturePresets / sizeof kPicturePresets[0];

int picture_preset_current(void) {
    for (int i = 0; i < kPicturePresetCount; i++) {
        const PicturePreset *p = &kPicturePresets[i];
        if (p->palette == gSettings.picture_palette && p->saturation == gSettings.saturation && p->brightness == gSettings.brightness &&
            p->contrast == gSettings.contrast && p->gamma == gSettings.gamma && p->scanlines == gSettings.scanlines && p->smooth == gSettings.smooth)
            return i;
    }
    return -1;
}

void picture_preset_apply(int i) {
    if (i < 0 || i >= kPicturePresetCount) return;
    const PicturePreset *p = &kPicturePresets[i];
    gSettings.picture_palette = p->palette; gSettings.saturation = p->saturation; gSettings.brightness = p->brightness;
    gSettings.contrast = p->contrast; gSettings.gamma = p->gamma; gSettings.scanlines = p->scanlines; gSettings.smooth = p->smooth;
}

void settings_load(void) {
    settings_defaults(&gSettings);
    NSData *d = [[NSUserDefaults standardUserDefaults] dataForKey:kDefaultsKey];
    /* settings saved by earlier versions are shorter: the fields added since keep their defaults */
    if (d.length <= sizeof(Settings) && d.length >= offsetof(Settings, show_fps) && d.length % sizeof(int) == 0) {
        Settings s;
        settings_defaults(&s);
        memcpy(&s, d.bytes, d.length);
        if (s.version == SETTINGS_VERSION) gSettings = s;
    }
    if (gSettings.show_fps != 1) gSettings.show_fps = 0;
    for (int p = 0; p < NPLAYERS; p++)
        if (gSettings.player_colour[p] < 0 || gSettings.player_colour[p] >= nes_colour_count) gSettings.player_colour[p] = 0;
    if (gSettings.picture_palette < 0 || gSettings.picture_palette > 3) gSettings.picture_palette = 0;
    if (gSettings.saturation < 0 || gSettings.saturation > 200) gSettings.saturation = 100;
    if (gSettings.brightness < -50 || gSettings.brightness > 50) gSettings.brightness = 0;
    if (gSettings.contrast < 50 || gSettings.contrast > 150) gSettings.contrast = 100;
    if (gSettings.gamma < 50 || gSettings.gamma > 200) gSettings.gamma = 100;
    if (gSettings.smooth != 1) gSettings.smooth = 0;
    if (gSettings.max_players != 6 && gSettings.max_players != 8) gSettings.max_players = 4;
    if (gSettings.scale < 1 || gSettings.scale > 6) gSettings.scale = 3;
}


void settings_save(void) {
    [[NSUserDefaults standardUserDefaults] setObject:[NSData dataWithBytes:&gSettings length:sizeof gSettings]
                                              forKey:kDefaultsKey];
}

NSString *key_name(int code) {
    if (code == KEY_NONE) return @"—";
    switch (code) {
    case 0: return @"A"; case 1: return @"S"; case 2: return @"D"; case 3: return @"F"; case 4: return @"H";
    case 5: return @"G"; case 6: return @"Z"; case 7: return @"X"; case 8: return @"C"; case 9: return @"V";
    case 11: return @"B"; case 12: return @"Q"; case 13: return @"W"; case 14: return @"E"; case 15: return @"R";
    case 16: return @"Y"; case 17: return @"T"; case 18: return @"1"; case 19: return @"2"; case 20: return @"3";
    case 21: return @"4"; case 22: return @"6"; case 23: return @"5"; case 24: return @"="; case 25: return @"9";
    case 26: return @"7"; case 27: return @"-"; case 28: return @"8"; case 29: return @"0"; case 30: return @"]";
    case 31: return @"O"; case 32: return @"U"; case 33: return @"["; case 34: return @"I"; case 35: return @"P";
    case 36: return @"Return"; case 37: return @"L"; case 38: return @"J"; case 39: return @"'"; case 40: return @"K";
    case 41: return @";"; case 42: return @"\\"; case 43: return @","; case 44: return @"/"; case 45: return @"N";
    case 46: return @"M"; case 47: return @"."; case 48: return @"Tab"; case 49: return @"Space"; case 50: return @"`";
    case 51: return @"Delete"; case 53: return @"Esc"; case 56: return @"Shift"; case 57: return @"Caps Lock";
    case 58: return @"Option"; case 59: return @"Control"; case 60: return @"Right Shift"; case 61: return @"Right Option";
    case 62: return @"Right Control"; case 65: return @"Keypad ."; case 67: return @"Keypad *"; case 69: return @"Keypad +";
    case 75: return @"Keypad /"; case 76: return @"Enter"; case 78: return @"Keypad -";
    case 82: return @"Keypad 0"; case 83: return @"Keypad 1"; case 84: return @"Keypad 2"; case 85: return @"Keypad 3";
    case 86: return @"Keypad 4"; case 87: return @"Keypad 5"; case 88: return @"Keypad 6"; case 89: return @"Keypad 7";
    case 91: return @"Keypad 8"; case 92: return @"Keypad 9";
    case 96: return @"F5"; case 97: return @"F6"; case 98: return @"F7"; case 99: return @"F3"; case 100: return @"F8";
    case 101: return @"F9"; case 103: return @"F11"; case 109: return @"F10"; case 111: return @"F12";
    case 115: return @"Home"; case 116: return @"Page Up"; case 117: return @"Fwd Delete"; case 118: return @"F4";
    case 119: return @"End"; case 120: return @"F2"; case 121: return @"Page Down"; case 122: return @"F1";
    case 123: return @"←"; case 124: return @"→"; case 125: return @"↓"; case 126: return @"↑";
    }
    return [NSString stringWithFormat:@"Key %d", code];
}

NSString *pad_element_name(int e) {
    static NSString *const names[PE_COUNT] = {
        @"—", @"A (bottom)", @"B (right)", @"X (left)", @"Y (top)", @"L1", @"R1", @"L2", @"R2", @"Menu", @"Options",
        @"L3", @"R3", @"D-pad ↑", @"D-pad ↓", @"D-pad ←", @"D-pad →", @"L-stick ↑", @"L-stick ↓", @"L-stick ←",
        @"L-stick →", @"R-stick ↑", @"R-stick ↓", @"R-stick ←", @"R-stick →",
    };
    return (e >= 0 && e < PE_COUNT) ? names[e] : @"?";
}

BOOL pad_element_pressed(GCExtendedGamepad *g, int e) {
    if (!g) return NO;
    switch (e) {
    case PE_A: return g.buttonA.pressed;
    case PE_B: return g.buttonB.pressed;
    case PE_X: return g.buttonX.pressed;
    case PE_Y: return g.buttonY.pressed;
    case PE_LB: return g.leftShoulder.pressed;
    case PE_RB: return g.rightShoulder.pressed;
    case PE_LT: return g.leftTrigger.pressed;
    case PE_RT: return g.rightTrigger.pressed;
    case PE_MENU: return g.buttonMenu.pressed;
    case PE_OPTIONS: return g.buttonOptions ? g.buttonOptions.pressed : NO;
    case PE_L3: return g.leftThumbstickButton ? g.leftThumbstickButton.pressed : NO;
    case PE_R3: return g.rightThumbstickButton ? g.rightThumbstickButton.pressed : NO;
    case PE_DUP: return g.dpad.up.pressed;
    case PE_DDOWN: return g.dpad.down.pressed;
    case PE_DLEFT: return g.dpad.left.pressed;
    case PE_DRIGHT: return g.dpad.right.pressed;
    case PE_LSUP: return g.leftThumbstick.yAxis.value > 0.5f;
    case PE_LSDOWN: return g.leftThumbstick.yAxis.value < -0.5f;
    case PE_LSLEFT: return g.leftThumbstick.xAxis.value < -0.5f;
    case PE_LSRIGHT: return g.leftThumbstick.xAxis.value > 0.5f;
    case PE_RSUP: return g.rightThumbstick.yAxis.value > 0.5f;
    case PE_RSDOWN: return g.rightThumbstick.yAxis.value < -0.5f;
    case PE_RSLEFT: return g.rightThumbstick.xAxis.value < -0.5f;
    case PE_RSRIGHT: return g.rightThumbstick.xAxis.value > 0.5f;
    }
    return NO;
}

uint8_t pad_buttons_for_player(int p) {
    int idx = gamepad_index_for_player(p);
    if (idx < 0) return 0;
    uint8_t b = 0;
    for (int a = 0; a < ACT_COUNT; a++)
        for (int k = 0; k < NSLOTS; k++)
            if (gSettings.pad[p][a][k] != PE_NONE && gamepad_pressed(idx, gSettings.pad[p][a][k])) b |= kActionBit[a];
    return b;
}
