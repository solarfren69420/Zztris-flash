/*
 * ZZTRIS for ModRetro Chromatic — 100% Self-Contained Game Boy Color Cartridge (.gbc)
 * MBC5 + 8KB Battery SRAM | CGB Double-Speed (8.38 MHz) | Hardware OAM Sprites
 *
 * Everything lives on-cartridge (flashable directly to a real ModRetro Chromatic!):
 *  - 6 Game Modes: MARATHON, SPRINT 40L, ULTRA 2M, CHEESE 18, ZEN 0G, PC TRAINER
 *  - 4-Page On-Cartridge OPTIONS Menu (Handling, Ruleset, Display/Audio, Presets)
 *  - 3 Rotation Systems (SRS+, Official SRS, Classic) + Spin Detection (All-Spin/T-Spin/Off)
 *  - 3 Bag RNG modes (7-Bag, 14-Bag, Pure) + 4 Built-in CGB Hardware Palettes
 *  - Full TETR.IO B2B Chain/Surge, Combo, & Perfect Clear Tables + CGB Text Chunker
 *  - Native 8-step WRAM Undo (Pause -> UNDO or SELECT+B chord)
 *  - Real Game Boy Hardware APU Korobeiniki Music (Ch2) + SFX & Combo Scale (Ch1/Ch4)
 *  - Battery SRAM Persistence for all settings & personal bests
 */

#include <gb/gb.h>
#include <gb/cgb.h>
#include <stdint.h>
#include <string.h>
#include "data.h"

/* Game Modes */
#define MODE_MARATHON 0
#define MODE_SPRINT   1
#define MODE_ULTRA    2
#define MODE_CHEESE   3
#define MODE_ZEN      4
#define MODE_PCTRAIN  5
#define MODE_COUNT    6

/* App States */
#define ST_TITLE    0
#define ST_PLAYING  1
#define ST_PAUSED   2
#define ST_RESULT   3
#define ST_OPTIONS  4

/* Persistent Cartridge Settings + PBs stored in Battery SRAM (0xA000) */
typedef struct {
    uint8_t das_f;        /* 3..15 frames (default 7 ~ 110ms) */
    uint8_t arr_f;        /* 0=instant, 1..6 frames (default 1) */
    uint8_t sdr_f;        /* 0=instant, 1..6 frames (default 0) */
    uint8_t dcd_f;        /* 0..9 frames (default 0) */
    uint8_t lock_f;       /* 0=infinite, 15..60 frames (default 30) */
    uint8_t lock_rst;     /* 0..30 move resets (default 15) */
    uint8_t rot_sys;      /* 0=SRS+, 1=SRS, 2=CLSC */
    uint8_t spin_det;     /* 0=ALL-SPIN, 1=T-SPIN, 2=OFF */
    uint8_t rot180;       /* 0=OFF, 1=ON */
    uint8_t hold_on;      /* 0=OFF, 1=ON */
    uint8_t next_cnt;     /* 0..3 */
    uint8_t bag_mode;     /* 0=7-BAG, 1=14-BAG, 2=PURE */
    uint8_t start_lv;     /* 1..15 */
    uint8_t ghost_on;     /* 0=OFF, 1=ON */
    uint8_t grid_on;      /* 0=OFF, 1=DOTS */
    uint8_t callout_spd;  /* 0=FAST(35f), 1=NORM(60f), 2=LONG(95f), 3=OFF */
    uint8_t palette_id;   /* 0=CHRM, 1=NEON, 2=PSTL, 3=DMG */
    uint8_t sfx_on;       /* 0=OFF, 1=ON */
    uint8_t music_on;     /* 0=OFF, 1=ON */
} Options;

typedef struct {
    uint8_t  magic[4];    /* 'Z','Z','S','2' */
    Options  opt;
    uint32_t best_marathon;
    uint16_t best_sprint_sec; /* 0 = none, else seconds*10 (tenths) */
    uint32_t best_ultra;
    uint16_t best_cheese_sec; /* tenths */
    uint8_t  best_pc_streak;
} SaveData;

#define SRAM_SAVE ((SaveData *)0xA000)

/* Native On-Cartridge Undo Ring Buffer (8 deep in GBC WRAM!) */
#define UNDO_CAP 8
typedef struct {
    uint8_t  board[TOTAL_H][BOARD_W];
    uint8_t  cur_type, hold_type, can_hold;
    uint8_t  next_q[3];
    uint32_t score;
    uint16_t lines;
    uint8_t  level, cheese_rem, pc_streak;
    int8_t   b2b_chain, combo;
} UndoSnap;

static UndoSnap undo_ring[UNDO_CAP];
static uint8_t  undo_head = 0, undo_count = 0;

/* Active Options & Records (mirrored in WRAM) */
static Options  opt;
static uint32_t best_marathon = 0, best_ultra = 0;
static uint16_t best_sprint_ds = 0, best_cheese_ds = 0;
static uint8_t  best_pc_streak = 0;

/* O(changed tiles) VRAM dirty queue */
#define DIRTY_CAP 240
static uint8_t scr_tile[18][20];
static uint8_t scr_pal[18][20];
static uint8_t dirty_x[DIRTY_CAP];
static uint8_t dirty_y[DIRTY_CAP];
static uint8_t dirty_n = 0;
static uint8_t need_full_flush = 0;

/* In-ROM 4-char CGB HUD Text Chunker */
#define MAX_CHUNKS 4
static char    hud_chunks[MAX_CHUNKS][5];
static uint8_t hud_chunk_pal[MAX_CHUNKS];
static uint8_t hud_chunk_cnt = 0;
static uint8_t hud_chunk_idx = 0;
static uint8_t hud_chunk_tick = 0;
static uint8_t callout_timer = 0;
static uint8_t last_atk_burst = 0;

/* Game state */
static uint8_t  board[TOTAL_H][BOARD_W];
static uint8_t  cur_type, cur_rot;
static int8_t   cur_x, cur_y;
static uint8_t  hold_type, can_hold;
static uint8_t  bag[14], bag_pos, bag_len;
static uint8_t  next_q[4];
static uint32_t score;
static uint16_t lines;
static uint8_t  level;
static uint8_t  state = ST_TITLE;
static uint8_t  prev_state = ST_TITLE;
static uint8_t  game_mode = MODE_MARATHON;
static uint8_t  title_cursor = 0; /* 0..5 = modes, 6 = OPTIONS */
static uint8_t  pause_cursor = 0; /* 0=RESUME,1=UNDO,2=RESTART,3=OPTIONS,4=TITLE */
static uint8_t  opt_page = 0;     /* 0=HANDLING,1=RULESET,2=DISPLAY,3=PRESETS */
static uint8_t  opt_cursor = 0;

static uint8_t  grav_timer, lock_timer, lock_moves;
static int8_t   das_dir;
static uint8_t  das_timer, arr_timer, sdr_timer, dcd_timer;
static uint8_t  last_was_rotate, last_kick_idx;
static int8_t   b2b_chain, combo;
static uint8_t  pc_streak, cheese_rem, last_hole;
static uint16_t elapsed_frames;   /* 0..59 frame counter */
static uint16_t elapsed_ds;       /* tenths of a second (max 6553.5s) */
static uint8_t  result_win;
static uint16_t rng_state = 0xACE1;

static uint8_t  hud_dirty = 0;
static uint8_t  board_dirty = 0;

/* Hardware APU Music Sequencer state (uses Channel 2 exclusively!) */
static uint8_t  bgm_step = 0;
static uint8_t  bgm_tick = 0;

/* ---- Defaults & Presets ---- */
static void apply_preset(uint8_t id) {
    if (id == 0) { /* JSTRIS (Johnny Chrome defaults) */
        opt.das_f = 7; opt.arr_f = 1; opt.sdr_f = 0; opt.dcd_f = 0;
        opt.lock_f = 30; opt.lock_rst = 15;
        opt.rot_sys = 0; opt.spin_det = 0; opt.rot180 = 1; opt.hold_on = 1;
        opt.next_cnt = 3; opt.bag_mode = 0; opt.start_lv = 1;
        opt.ghost_on = 1; opt.grid_on = 1; opt.callout_spd = 0;
        opt.palette_id = 0; opt.sfx_on = 1; opt.music_on = 1;
    } else if (id == 1) { /* 0-ARR SPEED */
        opt.das_f = 6; opt.arr_f = 0; opt.sdr_f = 0; opt.dcd_f = 0;
        opt.lock_f = 30; opt.lock_rst = 15;
        opt.rot_sys = 0; opt.spin_det = 0; opt.rot180 = 1; opt.hold_on = 1;
        opt.next_cnt = 3; opt.bag_mode = 0; opt.ghost_on = 1; opt.callout_spd = 0;
    } else if (id == 2) { /* TETR.IO */
        opt.das_f = 8; opt.arr_f = 1; opt.sdr_f = 0; opt.dcd_f = 0;
        opt.lock_f = 30; opt.lock_rst = 15;
        opt.rot_sys = 0; opt.spin_det = 0; opt.rot180 = 1; opt.hold_on = 1;
        opt.next_cnt = 3; opt.bag_mode = 0; opt.ghost_on = 1; opt.palette_id = 1;
    } else if (id == 3) { /* STANDARD SRS (T-Spin Only) */
        opt.das_f = 8; opt.arr_f = 1; opt.sdr_f = 1; opt.dcd_f = 0;
        opt.lock_f = 30; opt.lock_rst = 15;
        opt.rot_sys = 1; opt.spin_det = 1; opt.rot180 = 0; opt.hold_on = 1;
        opt.next_cnt = 3; opt.bag_mode = 0; opt.ghost_on = 1;
    } else if (id == 4) { /* RETRO GB */
        opt.das_f = 10; opt.arr_f = 3; opt.sdr_f = 2; opt.dcd_f = 0;
        opt.lock_f = 20; opt.lock_rst = 6;
        opt.rot_sys = 2; opt.spin_det = 2; opt.rot180 = 0; opt.hold_on = 0;
        opt.next_cnt = 1; opt.bag_mode = 2; opt.ghost_on = 0; opt.grid_on = 0;
        opt.palette_id = 3;
    }
}

static void sram_save(void) {
    ENABLE_RAM;
    SRAM_SAVE->magic[0] = 'Z'; SRAM_SAVE->magic[1] = 'Z';
    SRAM_SAVE->magic[2] = 'S'; SRAM_SAVE->magic[3] = '2';
    SRAM_SAVE->opt = opt;
    SRAM_SAVE->best_marathon = best_marathon;
    SRAM_SAVE->best_sprint_sec = best_sprint_ds;
    SRAM_SAVE->best_ultra = best_ultra;
    SRAM_SAVE->best_cheese_sec = best_cheese_ds;
    SRAM_SAVE->best_pc_streak = best_pc_streak;
    DISABLE_RAM;
}

static void sram_load(void) {
    ENABLE_RAM;
    if (SRAM_SAVE->magic[0] == 'Z' && SRAM_SAVE->magic[1] == 'Z' &&
        SRAM_SAVE->magic[2] == 'S' && SRAM_SAVE->magic[3] == '2') {
        opt = SRAM_SAVE->opt;
        best_marathon = SRAM_SAVE->best_marathon;
        best_sprint_ds = SRAM_SAVE->best_sprint_sec;
        best_ultra = SRAM_SAVE->best_ultra;
        best_cheese_ds = SRAM_SAVE->best_cheese_sec;
        best_pc_streak = SRAM_SAVE->best_pc_streak;
        DISABLE_RAM;
        /* Clamp sanity */
        if (opt.das_f < 3 || opt.das_f > 15) opt.das_f = 7;
        if (opt.arr_f > 6) opt.arr_f = 1;
        if (opt.rot_sys > 2) opt.rot_sys = 0;
        if (opt.spin_det > 2) opt.spin_det = 0;
        if (opt.palette_id > 3) opt.palette_id = 0;
        if (opt.callout_spd > 3) opt.callout_spd = 0;
        if (opt.start_lv < 1 || opt.start_lv > 15) opt.start_lv = 1;
        return;
    }
    DISABLE_RAM;
    apply_preset(0);
    best_marathon = 0; best_sprint_ds = 0; best_ultra = 0; best_cheese_ds = 0; best_pc_streak = 0;
    sram_save();
}

/* ---- Hardware APU Audio (Ch1/Ch4 = SFX, Ch2 = Korobeiniki Music) ---- */
static void sound_init(void) {
    NR52_REG = 0x80;
    NR50_REG = 0x77;
    NR51_REG = 0xFF;
}

static void bgm_silence(void) {
    NR22_REG = 0x00;
    NR24_REG = 0x80;
}

static void bgm_update(void) {
    uint8_t step_len;
    if (!opt.music_on || state != ST_PLAYING) return;
    step_len = (level >= 12) ? 9 : (level >= 6 ? 11 : 12);
    bgm_tick++;
    if (bgm_tick >= step_len) {
        uint16_t f = BGM_LEAD[bgm_step];
        bgm_tick = 0;
        bgm_step = (uint8_t)((bgm_step + 1) & 63);
        if (f) {
            NR21_REG = 0x80; /* 50% duty */
            NR22_REG = 0x42; /* gentle volume + decay so SFX cut through cleanly */
            NR23_REG = (uint8_t)(f & 0xFF);
            NR24_REG = (uint8_t)(0x80 | ((f >> 8) & 0x07));
        }
    }
}

static void sfx_move(void)   { if (!opt.sfx_on) return; NR10_REG = 0x00; NR11_REG = 0x82; NR12_REG = 0x51; NR13_REG = 0xA0; NR14_REG = 0xC6; }
static void sfx_rotate(void) { if (!opt.sfx_on) return; NR10_REG = 0x15; NR11_REG = 0x84; NR12_REG = 0x72; NR13_REG = 0x00; NR14_REG = 0xC7; }
static void sfx_hold(void)   { if (!opt.sfx_on) return; NR10_REG = 0x24; NR11_REG = 0x42; NR12_REG = 0x82; NR13_REG = 0x40; NR14_REG = 0xC6; }
static void sfx_drop(void)   { if (!opt.sfx_on) return; NR41_REG = 0x10; NR42_REG = 0x91; NR43_REG = 0x53; NR44_REG = 0xC0; }
static void sfx_spin(void)   { if (!opt.sfx_on) return; NR10_REG = 0x37; NR11_REG = 0x80; NR12_REG = 0xD4; NR13_REG = 0x40; NR14_REG = 0x87; }
static void sfx_pc(void)     { if (!opt.sfx_on) return; NR10_REG = 0x27; NR11_REG = 0x80; NR12_REG = 0xF5; NR13_REG = 0x80; NR14_REG = 0x87; }
static void sfx_gameover(void) { if (!opt.sfx_on) return; NR10_REG = 0x4E; NR11_REG = 0x80; NR12_REG = 0xC4; NR13_REG = 0x00; NR14_REG = 0x85; }

static void sfx_combo_clear(uint8_t n, int8_t cmb) {
    uint8_t idx;
    uint16_t freq;
    if (!opt.sfx_on) return;
    idx = (cmb < 0) ? 0 : (cmb > 11 ? 11 : (uint8_t)cmb);
    freq = COMBO_NOTES[idx];
    NR10_REG = (n >= 4) ? 0x35 : 0x00;
    NR11_REG = 0x80;
    NR12_REG = (n >= 4) ? 0xC3 : 0xA2;
    NR13_REG = (uint8_t)(freq & 0xFF);
    NR14_REG = (uint8_t)(0x80 | ((freq >> 8) & 0x07));
}

static uint8_t rng8(void) {
    uint16_t lsb = rng_state & 1;
    rng_state >>= 1;
    if (lsb) rng_state ^= 0xB400;
    return (uint8_t)(rng_state & 0xFF);
}

/* ---- Rendering & Tile Staging ---- */
static void apply_palette_theme(void) {
    if (_cpu == CGB_TYPE) {
        set_bkg_palette(0, 8, PALETTE_THEMES[opt.palette_id]);
        set_sprite_palette(0, 8, PALETTE_THEMES[opt.palette_id]);
    }
}

static void buf_put(uint8_t x, uint8_t y, uint8_t tile, uint8_t pal) {
    if (scr_tile[y][x] == tile && scr_pal[y][x] == pal) return;
    scr_tile[y][x] = tile;
    scr_pal[y][x] = pal;
    if (dirty_n < DIRTY_CAP) {
        dirty_x[dirty_n] = x;
        dirty_y[dirty_n] = y;
        dirty_n++;
    } else {
        need_full_flush = 1;
    }
}

static uint8_t char_to_tile(char c) {
    if (c >= '0' && c <= '9') return (uint8_t)(T_DIGITS + (c - '0'));
    if (c >= 'A' && c <= 'Z') return (uint8_t)(T_LETTERS + (c - 'A'));
    if (c == '>') return T_ARROW;
    if (c == '-') return T_DASH;
    if (c == '!') return T_BANG;
    if (c == '+') return T_PLUS;
    if (c == ':') return T_COLON;
    if (c == '/') return T_SLASH;
    if (c == '.') return T_DOT;
    return T_EMPTY;
}

static void buf_str(uint8_t x, uint8_t y, const char *s, uint8_t pal) {
    while (*s && x < 20) buf_put(x++, y, char_to_tile(*s++), pal);
}

static void buf_num4(uint8_t x, uint8_t y, uint16_t val, uint8_t pal) {
    uint8_t d0, d1, d2, d3;
    if (val > 9999) val = 9999;
    d3 = (uint8_t)(val % 10); val /= 10;
    d2 = (uint8_t)(val % 10); val /= 10;
    d1 = (uint8_t)(val % 10); val /= 10;
    d0 = (uint8_t)(val % 10);
    buf_put(x + 0, y, (uint8_t)(T_DIGITS + d0), pal);
    buf_put(x + 1, y, (uint8_t)(T_DIGITS + d1), pal);
    buf_put(x + 2, y, (uint8_t)(T_DIGITS + d2), pal);
    buf_put(x + 3, y, (uint8_t)(T_DIGITS + d3), pal);
}

static void buf_time4(uint8_t x, uint8_t y, uint16_t ds, uint8_t pal) {
    /* Format M:SS or SS.D within 4 chars! */
    uint16_t secs = ds / 10;
    if (secs < 100) {
        uint8_t s10 = (uint8_t)(secs / 10);
        uint8_t s1  = (uint8_t)(secs % 10);
        uint8_t d   = (uint8_t)(ds % 10);
        buf_put(x + 0, y, (uint8_t)(T_DIGITS + s10), pal);
        buf_put(x + 1, y, (uint8_t)(T_DIGITS + s1), pal);
        buf_put(x + 2, y, T_DOT, pal);
        buf_put(x + 3, y, (uint8_t)(T_DIGITS + d), pal);
    } else {
        uint8_t m = (uint8_t)(secs / 60);
        uint8_t s = (uint8_t)(secs % 60);
        if (m > 9) m = 9;
        buf_put(x + 0, y, (uint8_t)(T_DIGITS + m), pal);
        buf_put(x + 1, y, T_COLON, pal);
        buf_put(x + 2, y, (uint8_t)(T_DIGITS + (s / 10)), pal);
        buf_put(x + 3, y, (uint8_t)(T_DIGITS + (s % 10)), pal);
    }
}

static void buf_score4(uint8_t x, uint8_t y, uint32_t s, uint8_t pal) {
    if (s <= 9999UL) {
        buf_num4(x, y, (uint16_t)s, pal);
    } else if (s < 1000000UL) {
        uint16_t k = (uint16_t)(s / 1000UL);
        uint8_t d2 = (uint8_t)(k % 10); k /= 10;
        uint8_t d1 = (uint8_t)(k % 10); k /= 10;
        uint8_t d0 = (uint8_t)(k % 10);
        buf_put(x + 0, y, d0 ? (uint8_t)(T_DIGITS + d0) : T_EMPTY, pal);
        buf_put(x + 1, y, (uint8_t)(T_DIGITS + d1), pal);
        buf_put(x + 2, y, (uint8_t)(T_DIGITS + d2), pal);
        buf_put(x + 3, y, (uint8_t)(T_LETTERS + ('K' - 'A')), 2);
    } else {
        uint16_t m = (uint16_t)(s / 1000000UL);
        if (m > 99) m = 99;
        buf_put(x + 0, y, T_EMPTY, pal);
        buf_put(x + 1, y, (uint8_t)(T_DIGITS + (uint8_t)(m / 10)), pal);
        buf_put(x + 2, y, (uint8_t)(T_DIGITS + (uint8_t)(m % 10)), pal);
        buf_put(x + 3, y, (uint8_t)(T_LETTERS + ('M' - 'A')), 3);
    }
}

static void chunk_reset(void) { hud_chunk_cnt = 0; hud_chunk_idx = 0; hud_chunk_tick = 0; }
static void chunk_push(const char *s, uint8_t pal) {
    uint8_t i;
    if (hud_chunk_cnt >= MAX_CHUNKS) return;
    for (i = 0; i < 4; i++) hud_chunks[hud_chunk_cnt][i] = s[i] ? s[i] : ' ';
    hud_chunks[hud_chunk_cnt][4] = 0;
    hud_chunk_pal[hud_chunk_cnt] = pal;
    hud_chunk_cnt++;
}

static uint8_t callout_duration_frames(void) {
    if (opt.callout_spd == 0) return 35;  /* FAST ~580ms */
    if (opt.callout_spd == 1) return 60;  /* NORM ~1.0s  */
    if (opt.callout_spd == 2) return 95;  /* LONG ~1.6s  */
    return 0;                             /* OFF */
}

static void buf_clear_all(void) {
    memset(scr_tile, T_EMPTY, sizeof(scr_tile));
    memset(scr_pal, 0, sizeof(scr_pal));
    dirty_n = 0;
    need_full_flush = 1;
}

static void hide_piece_sprites(void) {
    uint8_t i;
    for (i = 0; i < 8; i++) move_sprite(i, 0, 0);
}

static void flush_vram(void) {
    uint8_t i;
    if (need_full_flush) {
        uint8_t y;
        DISPLAY_OFF;
        for (y = 0; y < 18; y++) {
            VBK_REG = 1; set_bkg_tiles(0, y, 20, 1, scr_pal[y]);
            VBK_REG = 0; set_bkg_tiles(0, y, 20, 1, scr_tile[y]);
        }
        DISPLAY_ON;
        need_full_flush = 0;
        dirty_n = 0;
        return;
    }
    if (dirty_n == 0) return;
    for (i = 0; i < dirty_n; i++) {
        uint8_t x = dirty_x[i], y = dirty_y[i];
        uint8_t *vram = (uint8_t *)(0x9800U + ((uint16_t)y << 5) + x);
        uint8_t p = scr_pal[y][x], t = scr_tile[y][x];
        while (STAT_REG & 0x02);
        VBK_REG = 1; *vram = p;
        while (STAT_REG & 0x02);
        VBK_REG = 0; *vram = t;
    }
    dirty_n = 0;
}

static uint8_t piece_bit(uint8_t type, uint8_t rot, uint8_t r, uint8_t c) {
    return (uint8_t)((PIECE_MASK[type][rot] >> (15 - (r * 4 + c))) & 1);
}

static void refill_bag(void) {
    uint8_t i, j, tmp;
    bag_len = (opt.bag_mode == 1) ? 14 : 7;
    for (i = 0; i < bag_len; i++) bag[i] = (uint8_t)(i % 7);
    for (i = (uint8_t)(bag_len - 1); i > 0; i--) {
        j = (uint8_t)(rng8() % (uint8_t)(i + 1));
        tmp = bag[i]; bag[i] = bag[j]; bag[j] = tmp;
    }
    bag_pos = 0;
}

static uint8_t pull_bag(void) {
    if (opt.bag_mode == 2) return (uint8_t)(rng8() % 7); /* Pure RNG */
    if (bag_pos >= bag_len) refill_bag();
    return bag[bag_pos++];
}

static uint8_t can_place(uint8_t type, uint8_t rot, int8_t px, int8_t py) {
    uint8_t i;
    for (i = 0; i < 4; i++) {
        int8_t bx = (int8_t)(px + PIECE_CELLS[type][rot][i][0]);
        int8_t by = (int8_t)(py + PIECE_CELLS[type][rot][i][1]);
        if (bx < 0 || bx >= BOARD_W || by >= TOTAL_H) return 0;
        if (by >= 0 && board[by][bx]) return 0;
    }
    return 1;
}

static int8_t ghost_y(void) {
    int8_t y = cur_y;
    while (can_place(cur_type, cur_rot, cur_x, (int8_t)(y + 1))) y++;
    return y;
}

static void update_piece_sprites(void) {
    uint8_t i, pal = (uint8_t)(cur_type + 1);
    int8_t gy;
    if (state != ST_PLAYING) { hide_piece_sprites(); return; }
    gy = opt.ghost_on ? ghost_y() : -99;
    for (i = 0; i < 4; i++) {
        int8_t ax = (int8_t)(cur_x + PIECE_CELLS[cur_type][cur_rot][i][0]);
        int8_t ay = (int8_t)(cur_y + PIECE_CELLS[cur_type][cur_rot][i][1]);
        if (ay >= HIDDEN && ay < TOTAL_H) {
            set_sprite_tile(i, T_MINO);
            set_sprite_prop(i, pal);
            move_sprite(i, (uint8_t)(((WELL_X + ax) << 3) + 8), (uint8_t)(((ay - HIDDEN) << 3) + 16));
        } else {
            move_sprite(i, 0, 0);
        }
        if (opt.ghost_on) {
            int8_t gyy = (int8_t)(gy + PIECE_CELLS[cur_type][cur_rot][i][1]);
            if (gyy >= HIDDEN && gyy < TOTAL_H && gyy != ay) {
                set_sprite_tile((uint8_t)(i + 4), T_GHOST);
                set_sprite_prop((uint8_t)(i + 4), pal);
                move_sprite((uint8_t)(i + 4), (uint8_t)(((WELL_X + ax) << 3) + 8), (uint8_t)(((gyy - HIDDEN) << 3) + 16));
            } else {
                move_sprite((uint8_t)(i + 4), 0, 0);
            }
        } else {
            move_sprite((uint8_t)(i + 4), 0, 0);
        }
    }
}

/* ---- Native On-Cartridge WRAM Undo ---- */
static void undo_push(void) {
    UndoSnap *s = &undo_ring[undo_head];
    memcpy(s->board, board, sizeof(board));
    s->cur_type = cur_type;
    s->hold_type = hold_type;
    s->can_hold = can_hold;
    s->next_q[0] = next_q[0]; s->next_q[1] = next_q[1]; s->next_q[2] = next_q[2];
    s->score = score;
    s->lines = lines;
    s->level = level;
    s->cheese_rem = cheese_rem;
    s->pc_streak = pc_streak;
    s->b2b_chain = b2b_chain;
    s->combo = combo;
    undo_head = (uint8_t)((undo_head + 1) & (UNDO_CAP - 1));
    if (undo_count < UNDO_CAP) undo_count++;
}

static uint8_t undo_pop(void) {
    uint8_t idx;
    UndoSnap *s;
    if (undo_count < 2) return 0;
    undo_head = (uint8_t)((undo_head - 1) & (UNDO_CAP - 1));
    undo_count--;
    idx = (uint8_t)((undo_head - 1) & (UNDO_CAP - 1));
    s = &undo_ring[idx];
    memcpy(board, s->board, sizeof(board));
    cur_type = s->cur_type;
    cur_rot = 0; cur_x = 3; cur_y = HIDDEN - 2;
    hold_type = s->hold_type;
    can_hold = s->can_hold;
    next_q[0] = s->next_q[0]; next_q[1] = s->next_q[1]; next_q[2] = s->next_q[2];
    score = s->score;
    lines = s->lines;
    level = s->level;
    cheese_rem = s->cheese_rem;
    pc_streak = s->pc_streak;
    b2b_chain = s->b2b_chain;
    combo = s->combo;
    lock_timer = 0; lock_moves = 0; grav_timer = 0;
    board_dirty = 1;
    hud_dirty = 1;
    sfx_hold();
    return 1;
}

/* ---- Cheese Garbage Generator ---- */
static void push_cheese_line(void) {
    uint8_t r, c, hole;
    for (r = 0; r < TOTAL_H - 1; r++) memcpy(board[r], board[r + 1], BOARD_W);
    hole = (uint8_t)(rng8() % BOARD_W);
    if (hole == last_hole) hole = (uint8_t)((hole + 1 + (rng8() % 3)) % BOARD_W);
    last_hole = hole;
    for (c = 0; c < BOARD_W; c++) board[TOTAL_H - 1][c] = (c == hole) ? 0 : CELL_GARB;
}

static uint8_t count_cheese_rows_on_board(void) {
    uint8_t r, c, cnt = 0;
    for (r = HIDDEN; r < TOTAL_H; r++) {
        for (c = 0; c < BOARD_W; c++) {
            if (board[r][c] == CELL_GARB) { cnt++; break; }
        }
    }
    return cnt;
}

/* ---- HUD & Screen Staging ---- */
static void stage_mini_box(uint8_t bx, uint8_t by, uint8_t type) {
    uint8_t r, c;
    for (r = 0; r < 3; r++) {
        for (c = 0; c < 4; c++) {
            if (type != PIECE_NONE && piece_bit(type, 0, (uint8_t)(r + 1), c)) {
                buf_put((uint8_t)(bx + c), (uint8_t)(by + r), T_MINO, (uint8_t)(type + 1));
            } else {
                buf_put((uint8_t)(bx + c), (uint8_t)(by + r), T_EMPTY, 0);
            }
        }
    }
}

static void stage_walls_and_labels(void) {
    uint8_t y;
    for (y = 0; y < 18; y++) {
        buf_put(WELL_X - 1, y, T_WALL, 0);
        buf_put(WELL_X + BOARD_W, y, T_WALL, 0);
    }
    buf_str(0, 1, "HOLD", 0);
    if (game_mode == MODE_SPRINT || game_mode == MODE_CHEESE) {
        buf_str(0, 6, "TIME", 0);
        buf_str(0, 9, "LEFT", 0);
    } else if (game_mode == MODE_ULTRA) {
        buf_str(0, 6, "TIME", 0);
        buf_str(0, 9, "LINE", 0);
    } else if (game_mode == MODE_PCTRAIN) {
        buf_str(0, 6, "PCS ", 0);
        buf_str(0, 9, "LINE", 0);
    } else {
        buf_str(0, 6, "LVL ", 0);
        buf_str(0, 9, "LINE", 0);
    }
    buf_str(0, 12, "SCR ", 0);
    buf_str(16, 1, "NEXT", 0);
}

static void stage_hud(void) {
    stage_mini_box(0, 2, opt.hold_on ? hold_type : PIECE_NONE);

    if (game_mode == MODE_SPRINT) {
        buf_time4(0, 7, elapsed_ds, 2);
        buf_num4(0, 10, (lines < 40) ? (uint16_t)(40 - lines) : 0, 1);
    } else if (game_mode == MODE_CHEESE) {
        buf_time4(0, 7, elapsed_ds, 2);
        buf_num4(0, 10, cheese_rem, 5);
    } else if (game_mode == MODE_ULTRA) {
        uint16_t rem = (elapsed_ds < 1200) ? (uint16_t)(1200 - elapsed_ds) : 0;
        buf_time4(0, 7, rem, (rem < 150) ? 5 : 2);
        buf_num4(0, 10, lines, 1);
    } else if (game_mode == MODE_PCTRAIN) {
        buf_num4(0, 7, pc_streak, 2);
        buf_num4(0, 10, lines, 1);
    } else {
        buf_num4(0, 7, level, 2);
        buf_num4(0, 10, lines, 1);
    }
    buf_score4(0, 13, score, 0);

    stage_mini_box(16, 2, (opt.next_cnt >= 1) ? next_q[0] : PIECE_NONE);
    stage_mini_box(16, 6, (opt.next_cnt >= 2) ? next_q[1] : PIECE_NONE);
    stage_mini_box(16, 10, (opt.next_cnt >= 3) ? next_q[2] : PIECE_NONE);

    /* Left Row 15: Colorful Chunker Callout */
    if (callout_timer > 0 && hud_chunk_cnt > 0) {
        buf_str(0, 15, hud_chunks[hud_chunk_idx], hud_chunk_pal[hud_chunk_idx]);
    } else {
        buf_str(0, 15, "    ", 0);
    }

    /* Left Row 16: Persistent TETR.IO B2B Chain or Combo */
    if (b2b_chain >= 1) {
        char btxt[5] = {'B','2','B',' ',0};
        uint8_t bpal = (b2b_chain >= 4) ? 5 : (b2b_chain >= 2 ? 7 : 2);
        if (b2b_chain <= 9) btxt[3] = (char)('0' + b2b_chain);
        else { btxt[0] = 'B'; btxt[1] = 'X'; btxt[2] = (char)('0' + (uint8_t)((b2b_chain / 10) % 10)); btxt[3] = (char)('0' + (uint8_t)(b2b_chain % 10)); }
        buf_str(0, 16, btxt, bpal);
    } else if (combo >= 1) {
        char ctxt[5] = {'C','M','B',' ',0};
        ctxt[3] = (combo > 9) ? '!' : (char)('0' + (uint8_t)combo);
        buf_str(0, 16, ctxt, 4);
    } else {
        buf_str(0, 16, "ZZGB", 3);
    }

    /* Right Row 15: Attack Burst or Ruleset Badge */
    if (callout_timer > 0 && last_atk_burst > 0) {
        char atxt[5] = {'+',' ',' ','A',0};
        uint8_t a = last_atk_burst > 99 ? 99 : last_atk_burst;
        if (a >= 10) { atxt[1] = (char)('0' + (a / 10)); atxt[2] = (char)('0' + (a % 10)); }
        else { atxt[1] = (char)('0' + a); atxt[2] = 'A'; atxt[3] = '!'; }
        buf_str(16, 15, atxt, (a >= 8) ? 5 : (a >= 4 ? 2 : 1));
    } else {
        const char *badge = (opt.rot_sys == 2) ? "CLSC" : (opt.spin_det == 0 ? "ASPN" : (opt.rot_sys == 0 ? "SRS+" : "SRS "));
        buf_str(16, 15, badge, 4);
    }

    /* Right Row 16: Combo Counter */
    if (combo >= 1) {
        char c2[5] = {' ', '0', 'C', '!', 0};
        uint8_t c = combo > 9 ? 9 : (uint8_t)combo;
        c2[1] = (char)('0' + c);
        buf_str(16, 16, c2, (c >= 5) ? 5 : (c >= 3 ? 3 : 4));
    } else {
        buf_str(16, 16, "    ", 0);
    }
    hud_dirty = 0;
}

static void stage_board_full(void) {
    uint8_t r, c;
    uint8_t empty_t = opt.grid_on ? T_GRID : T_EMPTY;
    for (r = 0; r < VIS_H; r++) {
        for (c = 0; c < BOARD_W; c++) {
            uint8_t cell = board[r + HIDDEN][c];
            if (cell == CELL_GARB) buf_put((uint8_t)(WELL_X + c), r, T_GARB, 0);
            else if (cell)         buf_put((uint8_t)(WELL_X + c), r, T_MINO, cell);
            else                   buf_put((uint8_t)(WELL_X + c), r, empty_t, 0);
        }
    }
    board_dirty = 0;
}

/* ---- Menus (100% On-Cartridge! Zero-flicker incremental updates!) ---- */
static void draw_title(uint8_t full) {
    uint8_t x, i;
    static const char *MODE_NAMES[7] = {
        "MARATHON  ", "SPRINT 40L", "ULTRA 2MIN", "CHEESE 18 ", "ZEN 0G    ", "PC TRAINER", "OPTIONS   "
    };
    hide_piece_sprites();
    bgm_silence();
    if (full) {
        buf_clear_all();
        for (x = 0; x < 20; x++) {
            buf_put(x, 0, T_BAR, (uint8_t)(1 + (x % 7)));
            buf_put(x, 17, T_BAR, (uint8_t)(1 + ((x + 3) % 7)));
        }
        buf_str(7, 2, "ZZTRIS", 2);
        buf_str(3, 3, "CHROMATIC CGB!", 1);
        buf_str(2, 16, "U/D:SEL  A/ENT:GO", 0);
    }

    for (i = 0; i < 7; i++) {
        uint8_t sel = (i == title_cursor);
        buf_put(3, (uint8_t)(5 + i), sel ? T_ARROW : T_EMPTY, 2);
        buf_str(5, (uint8_t)(5 + i), MODE_NAMES[i], sel ? (i == 6 ? 1 : 2) : 0);
    }

    buf_str(2, 14, "                ", 0);
    if (title_cursor == MODE_MARATHON) {
        buf_str(2, 14, "BEST SCR:", 0); buf_score4(12, 14, best_marathon, 2);
    } else if (title_cursor == MODE_SPRINT) {
        buf_str(2, 14, "BEST 40L:", 0);
        if (best_sprint_ds) buf_time4(12, 14, best_sprint_ds, 4); else buf_str(12, 14, "----", 0);
    } else if (title_cursor == MODE_ULTRA) {
        buf_str(2, 14, "BEST ULT:", 0); buf_score4(12, 14, best_ultra, 2);
    } else if (title_cursor == MODE_CHEESE) {
        buf_str(2, 14, "BEST DIG:", 0);
        if (best_cheese_ds) buf_time4(12, 14, best_cheese_ds, 4); else buf_str(12, 14, "----", 0);
    } else if (title_cursor == MODE_PCTRAIN) {
        buf_str(2, 14, "MAX PCS :", 0); buf_num4(12, 14, best_pc_streak, 3);
    } else {
        buf_str(2, 14, "ALL SAVED SRAM!", 4);
    }
}

static void draw_pause_menu(void) {
    uint8_t i, x;
    static const char *P_ITEMS[5] = { "RESUME ", "UNDO   ", "RESTART", "OPTIONS", "TITLE  " };
    hide_piece_sprites();
    bgm_silence();
    for (i = 4; i <= 12; i++) {
        for (x = WELL_X; x < WELL_X + BOARD_W; x++) buf_put(x, i, T_EMPTY, 0);
    }
    buf_str(WELL_X + 2, 5, "PAUSED", 2);
    for (i = 0; i < 5; i++) {
        uint8_t sel = (i == pause_cursor);
        buf_put(WELL_X + 1, (uint8_t)(7 + i), sel ? T_ARROW : T_EMPTY, 1);
        buf_str(WELL_X + 2, (uint8_t)(7 + i), P_ITEMS[i], sel ? 2 : 0);
    }
}

static void draw_result_overlay(void) {
    uint8_t i, x;
    hide_piece_sprites();
    bgm_silence();
    for (i = 4; i <= 12; i++) {
        for (x = WELL_X; x < WELL_X + BOARD_W; x++) buf_put(x, i, T_EMPTY, 0);
    }
    buf_str(WELL_X + 1, 5, result_win ? "FINISH!!" : "GAMEOVR!", result_win ? 4 : 5);
    if (game_mode == MODE_SPRINT || game_mode == MODE_CHEESE) {
        buf_str(WELL_X + 1, 7, "TIME", 0);
        buf_time4(WELL_X + 5, 7, elapsed_ds, 2);
    } else {
        buf_str(WELL_X + 1, 7, "SCR ", 0);
        buf_score4(WELL_X + 5, 7, score, 2);
    }
    buf_str(WELL_X + 1, 9, "A:RETRY ", 1);
    buf_str(WELL_X + 1, 11, "B:TITLE ", 0);
}

static uint8_t opt_page_item_count(uint8_t page) {
    if (page == 0) return 6; /* HANDLING */
    if (page == 1) return 7; /* RULESET */
    if (page == 2) return 6; /* DISPLAY/AUDIO */
    return 6;                /* PRESETS */
}

static void draw_opt_val_f(uint8_t y, uint8_t f, uint8_t pal) {
    if (f == 0) buf_str(14, y, "INST", 4);
    else {
        buf_put(14, y, (f >= 10) ? (uint8_t)(T_DIGITS + (f / 10)) : T_EMPTY, pal);
        buf_put(15, y, (uint8_t)(T_DIGITS + (f % 10)), pal);
        buf_str(16, y, "F ", pal);
    }
}

static void draw_options_screen(uint8_t full) {
    uint8_t x, i, cnt;
    static const char *PAGE_TITLES[4] = {
        "1/4 HANDLING", "2/4 RULESET ", "3/4 DISPLAY ", "4/4 PRESETS "
    };
    hide_piece_sprites();
    if (full) {
        buf_clear_all();
        for (x = 0; x < 20; x++) buf_put(x, 0, T_BAR, (uint8_t)(1 + (x % 7)));
        buf_str(1, 2, "OPT:", 2);
        buf_str(6, 2, PAGE_TITLES[opt_page], 1);
        buf_str(1, 3, "SEL:PAGE  L/R:EDIT", 0);
        buf_str(1, 16, "B/ENT:SAVE+EXIT", 4);
    }

    cnt = opt_page_item_count(opt_page);
    for (i = 0; i < cnt; i++) {
        uint8_t y = (uint8_t)(5 + i * 1 + (i >= 3 ? 1 : 0));
        uint8_t sel = (i == opt_cursor);
        uint8_t lp = sel ? 2 : 0;
        buf_put(1, y, sel ? T_ARROW : T_EMPTY, 2);

        if (opt_page == 0) {
            if (i == 0)      { buf_str(3, y, "DAS DELAY", lp); draw_opt_val_f(y, opt.das_f, 1); }
            else if (i == 1) { buf_str(3, y, "ARR RATE ", lp); draw_opt_val_f(y, opt.arr_f, 1); }
            else if (i == 2) { buf_str(3, y, "SOFT DROP", lp); draw_opt_val_f(y, opt.sdr_f, 1); }
            else if (i == 3) { buf_str(3, y, "DCD CUT  ", lp); draw_opt_val_f(y, opt.dcd_f, 1); }
            else if (i == 4) { buf_str(3, y, "LOCK DLY ", lp); if (opt.lock_f == 0) buf_str(14, y, "INF ", 4); else draw_opt_val_f(y, opt.lock_f, 1); }
            else if (i == 5) { buf_str(3, y, "LOCK RST ", lp); buf_num4(14, y, opt.lock_rst, 1); }
        } else if (opt_page == 1) {
            if (i == 0)      { buf_str(3, y, "ROT SYS  ", lp); buf_str(14, y, opt.rot_sys == 0 ? "SRS+" : (opt.rot_sys == 1 ? "SRS " : "CLSC"), 3); }
            else if (i == 1) { buf_str(3, y, "SPIN DET ", lp); buf_str(14, y, opt.spin_det == 0 ? "ALL " : (opt.spin_det == 1 ? "TSPN" : "OFF "), 3); }
            else if (i == 2) { buf_str(3, y, "180 ROT  ", lp); buf_str(14, y, opt.rot180 ? "ON  " : "OFF ", opt.rot180 ? 4 : 5); }
            else if (i == 3) { buf_str(3, y, "HOLD QUE ", lp); buf_str(14, y, opt.hold_on ? "ON  " : "OFF ", opt.hold_on ? 4 : 5); }
            else if (i == 4) { buf_str(3, y, "NEXT CNT ", lp); buf_num4(14, y, opt.next_cnt, 1); }
            else if (i == 5) { buf_str(3, y, "BAG RNG  ", lp); buf_str(14, y, opt.bag_mode == 0 ? "7BAG" : (opt.bag_mode == 1 ? "14BG" : "PURE"), 1); }
            else if (i == 6) { buf_str(3, y, "START LV ", lp); buf_num4(14, y, opt.start_lv, 2); }
        } else if (opt_page == 2) {
            if (i == 0)      { buf_str(3, y, "GHOST    ", lp); buf_str(14, y, opt.ghost_on ? "ON  " : "OFF ", opt.ghost_on ? 4 : 5); }
            else if (i == 1) { buf_str(3, y, "GRID     ", lp); buf_str(14, y, opt.grid_on ? "DOTS" : "OFF ", opt.grid_on ? 4 : 0); }
            else if (i == 2) { buf_str(3, y, "CALLOUT  ", lp); buf_str(14, y, opt.callout_spd == 0 ? "FAST" : (opt.callout_spd == 1 ? "NORM" : (opt.callout_spd == 2 ? "LONG" : "OFF ")), 2); }
            else if (i == 3) { buf_str(3, y, "PALETTE  ", lp); buf_str(14, y, opt.palette_id == 0 ? "CHRM" : (opt.palette_id == 1 ? "NEON" : (opt.palette_id == 2 ? "PSTL" : "DMG ")), 3); }
            else if (i == 4) { buf_str(3, y, "SFX      ", lp); buf_str(14, y, opt.sfx_on ? "ON  " : "OFF ", opt.sfx_on ? 4 : 5); }
            else if (i == 5) { buf_str(3, y, "MUSIC    ", lp); buf_str(14, y, opt.music_on ? "ON  " : "OFF ", opt.music_on ? 4 : 5); }
        } else {
            static const char *PN[6] = { "JSTRIS DEFAULT ", "0-ARR SPEED    ", "TETR.IO STYLE  ", "GUIDELINE SRS  ", "RETRO GAME BOY ", "CLEAR SAVED PBS" };
            buf_str(3, y, PN[i], sel ? (i == 5 ? 5 : 4) : 0);
        }
    }
}

static void adjust_option(int8_t dir) {
    if (opt_page == 0) {
        if (opt_cursor == 0)      { int8_t v = (int8_t)opt.das_f + dir; opt.das_f = (v < 3) ? 15 : (v > 15 ? 3 : (uint8_t)v); }
        else if (opt_cursor == 1) { int8_t v = (int8_t)opt.arr_f + dir; opt.arr_f = (v < 0) ? 6 : (v > 6 ? 0 : (uint8_t)v); }
        else if (opt_cursor == 2) { int8_t v = (int8_t)opt.sdr_f + dir; opt.sdr_f = (v < 0) ? 6 : (v > 6 ? 0 : (uint8_t)v); }
        else if (opt_cursor == 3) { int8_t v = (int8_t)opt.dcd_f + dir; opt.dcd_f = (v < 0) ? 9 : (v > 9 ? 0 : (uint8_t)v); }
        else if (opt_cursor == 4) {
            static const uint8_t LD[6] = { 0, 15, 20, 30, 45, 60 };
            uint8_t idx = 3, k;
            for (k = 0; k < 6; k++) if (LD[k] == opt.lock_f) idx = k;
            idx = (uint8_t)((idx + 6 + dir) % 6);
            opt.lock_f = LD[idx];
        } else if (opt_cursor == 5) {
            int8_t v = (int8_t)opt.lock_rst + (dir * 3);
            opt.lock_rst = (v < 0) ? 30 : (v > 30 ? 0 : (uint8_t)v);
        }
    } else if (opt_page == 1) {
        if (opt_cursor == 0)      opt.rot_sys = (uint8_t)((opt.rot_sys + 3 + dir) % 3);
        else if (opt_cursor == 1) opt.spin_det = (uint8_t)((opt.spin_det + 3 + dir) % 3);
        else if (opt_cursor == 2) opt.rot180 ^= 1;
        else if (opt_cursor == 3) opt.hold_on ^= 1;
        else if (opt_cursor == 4) opt.next_cnt = (uint8_t)((opt.next_cnt + 4 + dir) % 4);
        else if (opt_cursor == 5) opt.bag_mode = (uint8_t)((opt.bag_mode + 3 + dir) % 3);
        else if (opt_cursor == 6) { int8_t v = (int8_t)opt.start_lv + dir; opt.start_lv = (v < 1) ? 15 : (v > 15 ? 1 : (uint8_t)v); }
    } else if (opt_page == 2) {
        if (opt_cursor == 0)      opt.ghost_on ^= 1;
        else if (opt_cursor == 1) opt.grid_on ^= 1;
        else if (opt_cursor == 2) opt.callout_spd = (uint8_t)((opt.callout_spd + 4 + dir) % 4);
        else if (opt_cursor == 3) { opt.palette_id = (uint8_t)((opt.palette_id + 4 + dir) % 4); apply_palette_theme(); }
        else if (opt_cursor == 4) opt.sfx_on ^= 1;
        else if (opt_cursor == 5) { opt.music_on ^= 1; if (!opt.music_on) bgm_silence(); }
    } else {
        if (opt_cursor < 5) {
            apply_preset(opt_cursor);
            apply_palette_theme();
            sfx_spin();
        } else {
            best_marathon = 0; best_sprint_ds = 0; best_ultra = 0; best_cheese_ds = 0; best_pc_streak = 0;
            sfx_gameover();
        }
    }
    sfx_move();
    draw_options_screen(0);
}

/* ---- Core Gameplay ---- */
static void finish_game(uint8_t win) {
    state = ST_RESULT;
    result_win = win;
    if (game_mode == MODE_MARATHON && score > best_marathon) best_marathon = score;
    else if (game_mode == MODE_ULTRA && score > best_ultra) best_ultra = score;
    else if (game_mode == MODE_SPRINT && win && (best_sprint_ds == 0 || elapsed_ds < best_sprint_ds)) best_sprint_ds = elapsed_ds;
    else if (game_mode == MODE_CHEESE && win && (best_cheese_ds == 0 || elapsed_ds < best_cheese_ds)) best_cheese_ds = elapsed_ds;
    else if (game_mode == MODE_PCTRAIN && pc_streak > best_pc_streak) best_pc_streak = pc_streak;
    sram_save();
    if (win) sfx_pc(); else sfx_gameover();
    draw_result_overlay();
}

static void spawn_piece(void) {
    cur_type = next_q[0];
    next_q[0] = next_q[1];
    next_q[1] = next_q[2];
    next_q[2] = pull_bag();
    cur_rot = 0; cur_x = 3; cur_y = HIDDEN - 2;
    can_hold = 1; lock_timer = 0; lock_moves = 0; grav_timer = 0;
    last_was_rotate = 0; last_kick_idx = 0; dcd_timer = opt.dcd_f;
    hud_dirty = 1;
    if (!can_place(cur_type, cur_rot, cur_x, cur_y)) {
        finish_game(0);
    }
}

static void start_game(void) {
    uint8_t i;
    memset(board, 0, sizeof(board));
    rng_state ^= (uint16_t)(DIV_REG << 8) | (uint16_t)(DIV_REG ^ 0x5A);
    if (rng_state == 0) rng_state = 0xACE1;
    bag_len = 7; bag_pos = 7;
    next_q[0] = pull_bag(); next_q[1] = pull_bag(); next_q[2] = pull_bag();
    hold_type = PIECE_NONE;
    score = 0; lines = 0;
    level = (game_mode == MODE_MARATHON) ? opt.start_lv : 1;
    das_dir = 0; das_timer = 0; arr_timer = 0; sdr_timer = 0; dcd_timer = 0;
    b2b_chain = -1; combo = -1; pc_streak = 0;
    elapsed_frames = 0; elapsed_ds = 0;
    callout_timer = 0; last_atk_burst = 0;
    chunk_reset();
    undo_head = 0; undo_count = 0;
    bgm_step = 0; bgm_tick = 0;

    if (game_mode == MODE_CHEESE) {
        cheese_rem = 18;
        last_hole = 99;
        for (i = 0; i < 8; i++) push_cheese_line();
    } else {
        cheese_rem = 0;
    }

    state = ST_PLAYING;
    spawn_piece();
    undo_push();
    buf_clear_all();
    stage_walls_and_labels();
    stage_hud();
    stage_board_full();
}

static uint8_t try_move(int8_t dx, int8_t dy) {
    if (can_place(cur_type, cur_rot, (int8_t)(cur_x + dx), (int8_t)(cur_y + dy))) {
        cur_x = (int8_t)(cur_x + dx);
        cur_y = (int8_t)(cur_y + dy);
        last_was_rotate = 0;
        if (!can_place(cur_type, cur_rot, cur_x, (int8_t)(cur_y + 1)) && lock_moves < opt.lock_rst) {
            lock_timer = 0;
            lock_moves++;
        }
        return 1;
    }
    return 0;
}

static uint8_t try_rotate(uint8_t delta) {
    uint8_t from = cur_rot, to = (uint8_t)((from + delta) & 3);
    uint8_t idx = (uint8_t)((from << 2) | to);
    uint8_t cnt, i;
    const Kick *kicks;
    if (cur_type == PIECE_O) return 0;
    if (delta == 2 && !opt.rot180) return 0;

    if (opt.rot_sys == 2) {
        /* Classic: no wall kicks */
        if (can_place(cur_type, to, cur_x, cur_y)) {
            cur_rot = to; last_was_rotate = 1; last_kick_idx = 0;
            sfx_rotate(); return 1;
        }
        return 0;
    }

    if (cur_type == PIECE_I) {
        cnt = I_KICK_CNT[idx];
        kicks = (opt.rot_sys == 0) ? I_KICKS_PLUS[idx] : I_KICKS_SRS[idx];
    } else {
        cnt = N_KICK_CNT[idx];
        kicks = N_KICKS[idx];
    }
    for (i = 0; i < cnt; i++) {
        int8_t nx = (int8_t)(cur_x + kicks[i].x);
        int8_t ny = (int8_t)(cur_y - kicks[i].y);
        if (can_place(cur_type, to, nx, ny)) {
            cur_x = nx; cur_y = ny; cur_rot = to;
            last_was_rotate = 1; last_kick_idx = i;
            if (!can_place(cur_type, cur_rot, cur_x, (int8_t)(cur_y + 1)) && lock_moves < opt.lock_rst) {
                lock_timer = 0; lock_moves++;
            }
            sfx_rotate();
            return 1;
        }
    }
    return 0;
}

static uint8_t cell_blocked(int8_t x, int8_t y) {
    if (x < 0 || x >= BOARD_W || y >= TOTAL_H) return 1;
    if (y < 0) return 0;
    return board[y][x] != 0;
}

static uint8_t detect_spin(void) {
    if (!last_was_rotate || opt.spin_det == 2) return 0;
    if (cur_type == PIECE_T) {
        int8_t cx = (int8_t)(cur_x + 1), cy = (int8_t)(cur_y + 2);
        uint8_t tl = cell_blocked((int8_t)(cx - 1), (int8_t)(cy - 1));
        uint8_t tr = cell_blocked((int8_t)(cx + 1), (int8_t)(cy - 1));
        uint8_t bl = cell_blocked((int8_t)(cx - 1), (int8_t)(cy + 1));
        uint8_t br = cell_blocked((int8_t)(cx + 1), (int8_t)(cy + 1));
        uint8_t front = 0;
        if ((uint8_t)(tl + tr + bl + br) < 3) return 0;
        if (last_kick_idx == 4) return 2;
        if (cur_rot == 0) front = (uint8_t)(tl + tr);
        else if (cur_rot == 1) front = (uint8_t)(tr + br);
        else if (cur_rot == 2) front = (uint8_t)(bl + br);
        else front = (uint8_t)(tl + bl);
        return (front == 2) ? 2 : 1;
    }
    if (opt.spin_det == 0 && cur_type != PIECE_O) {
        if (!can_place(cur_type, cur_rot, (int8_t)(cur_x - 1), cur_y) &&
            !can_place(cur_type, cur_rot, (int8_t)(cur_x + 1), cur_y) &&
            !can_place(cur_type, cur_rot, cur_x, (int8_t)(cur_y - 1))) {
            return 3;
        }
    }
    return 0;
}

static void lock_and_clear(void) {
    uint8_t i, r, c, cleared = 0, cheese_cleared = 0;
    uint8_t full_rows[4];
    uint8_t spin = detect_spin();
    uint8_t locked_type = cur_type;
    uint8_t dur = callout_duration_frames();

    for (i = 0; i < 4; i++) {
        int8_t bx = (int8_t)(cur_x + PIECE_CELLS[cur_type][cur_rot][i][0]);
        int8_t by = (int8_t)(cur_y + PIECE_CELLS[cur_type][cur_rot][i][1]);
        if (by >= 0 && by < TOTAL_H && bx >= 0 && bx < BOARD_W) {
            board[by][bx] = (uint8_t)(cur_type + 1);
            if (by >= HIDDEN) buf_put((uint8_t)(WELL_X + bx), (uint8_t)(by - HIDDEN), T_MINO, (uint8_t)(cur_type + 1));
        }
    }

    for (r = 0; r < TOTAL_H; r++) {
        uint8_t full = 1, has_garb = 0;
        for (c = 0; c < BOARD_W; c++) {
            if (!board[r][c]) { full = 0; break; }
            if (board[r][c] == CELL_GARB) has_garb = 1;
        }
        if (full && cleared < 4) {
            full_rows[cleared++] = r;
            if (has_garb) cheese_cleared++;
        }
    }

    if (cleared) {
        uint8_t k, empty_all = 1;
        uint8_t difficult = (cleared == 4 || spin > 0);
        uint8_t b2b_active = 0;
        uint8_t base_atk = 0, b2b_atk = 0, cmb_atk = 0, total_atk = 0;
        uint32_t base_pts = 0, total_pts = 0;

        combo++;
        for (k = 0; k < cleared; k++) {
            uint8_t row = full_rows[k];
            for (r = row; r > 0; r--) memcpy(board[r], board[r - 1], BOARD_W);
            memset(board[0], 0, BOARD_W);
        }

        for (r = 0; r < TOTAL_H && empty_all; r++) {
            for (c = 0; c < BOARD_W; c++) if (board[r][c]) { empty_all = 0; break; }
        }

        /* TETR.IO B2B Chain & Surge */
        if (difficult) {
            b2b_chain++;
            if (b2b_chain >= 1) {
                b2b_active = 1;
                b2b_atk = B2B_ATK_TABLE[b2b_chain > 24 ? 24 : b2b_chain];
            }
        } else {
            if (b2b_chain >= 4) b2b_atk = (uint8_t)(b2b_chain > 20 ? 20 : b2b_chain);
            b2b_chain = -1;
        }

        chunk_reset();
        if (spin == 2) {
            base_pts = TSPIN_PTS[cleared > 3 ? 3 : cleared];
            base_atk = TSPIN_ATK[cleared > 3 ? 3 : cleared];
            if (cleared == 3) chunk_push("TST!", 3);
            else if (cleared == 2) chunk_push("TSD!", 3);
            else chunk_push("TSS!", 3);
        } else if (spin == 1) {
            base_pts = TMINI_PTS[cleared > 2 ? 2 : cleared];
            base_atk = TMINI_ATK[cleared > 2 ? 2 : cleared];
            chunk_push(cleared == 2 ? "TSM2" : "TSM!", 3);
        } else if (spin == 3) {
            base_pts = ALLSPIN_PTS[cleared];
            base_atk = ALLSPIN_ATK[cleared];
            if (locked_type == PIECE_I) chunk_push("I-SP", 1);
            else if (locked_type == PIECE_S) chunk_push("S-SP", 4);
            else if (locked_type == PIECE_Z) chunk_push("Z-SP", 5);
            else if (locked_type == PIECE_J) chunk_push("J-SP", 6);
            else chunk_push("L-SP", 7);
            if (cleared == 2) chunk_push("DBL!", (uint8_t)(locked_type + 1));
            else if (cleared == 3) chunk_push("TRPL", (uint8_t)(locked_type + 1));
            else if (cleared == 4) chunk_push("QUAD", 1);
        } else {
            base_pts = CLEAR_PTS[cleared];
            base_atk = CLEAR_ATK[cleared];
            if (cleared == 4)      { chunk_push("TETR", 1); chunk_push("QUAD", 2); }
            else if (cleared == 3) { chunk_push("TRPL", 2); }
            else if (cleared == 2) { chunk_push("DBL ", 0); }
        }

        total_pts = base_pts * (uint32_t)level;
        if (b2b_active) total_pts += (total_pts >> 1);
        if (combo >= 1) {
            total_pts += (uint32_t)(50U * (uint16_t)combo * (uint16_t)level);
            cmb_atk = COMBO_ATK_TABLE[combo > 20 ? 20 : combo];
        }
        total_atk = (uint8_t)(base_atk + b2b_atk + cmb_atk);

        if (empty_all) {
            uint16_t pc_base = (cleared == 4 && b2b_active) ? PC_B2B_QUAD_PTS : PC_PTS[cleared];
            total_pts += (uint32_t)pc_base * (uint32_t)level;
            total_atk = (uint8_t)(total_atk + PC_ATK_BONUS);
            pc_streak++;
            chunk_push("ALL ", 2); chunk_push("CLR!", 1);
            sfx_pc();
        } else if (spin > 0) {
            sfx_spin();
        } else {
            sfx_combo_clear(cleared, combo);
        }

        score += total_pts;
        lines = (uint16_t)(lines + cleared);
        if (game_mode == MODE_MARATHON) {
            uint8_t nl = (uint8_t)(opt.start_lv + (lines / 10));
            if (nl > level) level = nl;
        }
        last_atk_burst = total_atk;
        if (dur > 0 && (hud_chunk_cnt > 0 || empty_all || combo >= 1 || b2b_active)) {
            callout_timer = dur;
            hud_chunk_idx = 0; hud_chunk_tick = 0;
        }

        /* Mode Win Checks & Cheese Refill */
        if (game_mode == MODE_CHEESE && cheese_cleared > 0) {
            cheese_rem = (cheese_cleared >= cheese_rem) ? 0 : (uint8_t)(cheese_rem - cheese_cleared);
            if (cheese_rem == 0) {
                board_dirty = 1; hud_dirty = 1;
                stage_board_full(); stage_hud();
                finish_game(1);
                return;
            }
            /* Keep up to 8 rows of cheese on board while more remain */
            {
                uint8_t on_b = count_cheese_rows_on_board();
                while (on_b < 8 && on_b < cheese_rem) {
                    push_cheese_line();
                    on_b++;
                }
            }
        }
        if (game_mode == MODE_SPRINT && lines >= 40) {
            board_dirty = 1; hud_dirty = 1;
            stage_board_full(); stage_hud();
            finish_game(1);
            return;
        }
        hud_dirty = 1;
        board_dirty = 1;
    } else {
        combo = -1;
        last_atk_burst = 0;
        if (spin > 0 && dur > 0) {
            chunk_reset();
            if (spin == 2) chunk_push("TS0 ", 3);
            else if (spin == 1) chunk_push("TSM0", 3);
            else {
                if (locked_type == PIECE_I) chunk_push("ISPN", 1);
                else if (locked_type == PIECE_S) chunk_push("SSPN", 4);
                else if (locked_type == PIECE_Z) chunk_push("ZSPN", 5);
                else if (locked_type == PIECE_J) chunk_push("JSPN", 6);
                else chunk_push("LSPN", 7);
            }
            score += (uint32_t)(spin == 2 ? TSPIN_PTS[0] : ALLSPIN_PTS[0]) * level;
            callout_timer = dur;
            hud_chunk_idx = 0; hud_chunk_tick = 0;
            sfx_spin();
            hud_dirty = 1;
        }
    }

    spawn_piece();
    if (state == ST_PLAYING) undo_push();
}

static void do_hold(void) {
    uint8_t tmp;
    if (!opt.hold_on || !can_hold) return;
    can_hold = 0;
    sfx_hold();
    if (hold_type == PIECE_NONE) {
        hold_type = cur_type;
        spawn_piece();
        can_hold = 0;
    } else {
        tmp = hold_type; hold_type = cur_type; cur_type = tmp;
        cur_rot = 0; cur_x = 3; cur_y = HIDDEN - 2;
        lock_timer = 0; lock_moves = 0; grav_timer = 0; last_was_rotate = 0;
    }
    hud_dirty = 1;
}

static void load_tiles_and_palettes(void) {
    uint8_t t, row, buf[16];
    if (_cpu == CGB_TYPE) cpu_fast();
    DISPLAY_OFF;
    apply_palette_theme();
    set_bkg_data(0, 7, BASE_TILES);
    set_sprite_data(0, 4, BASE_TILES);
    for (t = 0; t < 43; t++) {
        for (row = 0; row < 8; row++) {
            uint8_t b = FONT_1BPP[t][row];
            buf[row * 2] = b; buf[row * 2 + 1] = b;
        }
        set_bkg_data((uint8_t)(T_DIGITS + t), 1, buf);
    }
    hide_piece_sprites();
    SHOW_BKG;
    SHOW_SPRITES;
    DISPLAY_ON;
}

void main(void) {
    uint8_t prev = 0, cur, pressed;
    sound_init();
    sram_load();
    load_tiles_and_palettes();

    state = ST_TITLE;
    title_cursor = 0;
    draw_title(1);
    vsync();
    flush_vram();

    while (1) {
        cur = joypad();
        pressed = (uint8_t)(cur & (uint8_t)(~prev));
        prev = cur;

        if (state == ST_TITLE) {
            if (pressed & J_UP) {
                title_cursor = (title_cursor == 0) ? 6 : (uint8_t)(title_cursor - 1);
                sfx_move(); draw_title(0);
            } else if (pressed & J_DOWN) {
                title_cursor = (title_cursor >= 6) ? 0 : (uint8_t)(title_cursor + 1);
                sfx_move(); draw_title(0);
            } else if (pressed & (J_START | J_A)) {
                sfx_rotate();
                if (title_cursor == 6) {
                    prev_state = ST_TITLE;
                    state = ST_OPTIONS;
                    opt_page = 0; opt_cursor = 0;
                    draw_options_screen(1);
                } else {
                    game_mode = title_cursor;
                    start_game();
                }
            }
            vsync(); flush_vram(); continue;
        }

        if (state == ST_OPTIONS) {
            uint8_t cnt = opt_page_item_count(opt_page);
            if (pressed & J_SELECT) {
                opt_page = (uint8_t)((opt_page + 1) & 3);
                opt_cursor = 0;
                sfx_move(); draw_options_screen(1);
            } else if (pressed & J_UP) {
                opt_cursor = (opt_cursor == 0) ? (uint8_t)(cnt - 1) : (uint8_t)(opt_cursor - 1);
                sfx_move(); draw_options_screen(0);
            } else if (pressed & J_DOWN) {
                opt_cursor = (opt_cursor + 1 >= cnt) ? 0 : (uint8_t)(opt_cursor + 1);
                sfx_move(); draw_options_screen(0);
            } else if (pressed & J_LEFT) {
                adjust_option(-1);
            } else if (pressed & (J_RIGHT | J_A)) {
                adjust_option(1);
            } else if (pressed & (J_B | J_START)) {
                sram_save();
                sfx_hold();
                if (prev_state == ST_PAUSED) {
                    state = ST_PAUSED;
                    buf_clear_all();
                    stage_walls_and_labels();
                    stage_hud();
                    stage_board_full();
                    draw_pause_menu();
                } else {
                    state = ST_TITLE;
                    draw_title(1);
                }
            }
            vsync(); flush_vram(); continue;
        }

        if (state == ST_PAUSED) {
            if (pressed & J_UP) {
                pause_cursor = (pause_cursor == 0) ? 4 : (uint8_t)(pause_cursor - 1);
                sfx_move(); draw_pause_menu();
            } else if (pressed & J_DOWN) {
                pause_cursor = (pause_cursor >= 4) ? 0 : (uint8_t)(pause_cursor + 1);
                sfx_move(); draw_pause_menu();
            } else if (pressed & J_B) {
                state = ST_PLAYING;
                board_dirty = 1; stage_board_full(); update_piece_sprites();
            } else if (pressed & (J_START | J_A)) {
                if (pause_cursor == 0) {
                    state = ST_PLAYING;
                    board_dirty = 1; stage_board_full(); update_piece_sprites();
                } else if (pause_cursor == 1) {
                    undo_pop();
                    state = ST_PLAYING;
                    stage_board_full(); stage_hud(); update_piece_sprites();
                } else if (pause_cursor == 2) {
                    start_game();
                } else if (pause_cursor == 3) {
                    prev_state = ST_PAUSED;
                    state = ST_OPTIONS;
                    opt_page = 0; opt_cursor = 0;
                    draw_options_screen(1);
                } else {
                    state = ST_TITLE;
                    draw_title(1);
                }
            }
            vsync(); flush_vram(); continue;
        }

        if (state == ST_RESULT) {
            if (pressed & (J_START | J_A)) { start_game(); }
            else if (pressed & J_B) { state = ST_TITLE; draw_title(1); }
            vsync(); flush_vram(); continue;
        }

        /* ---- ST_PLAYING ---- */
        bgm_update();

        /* Timer (tenths of a second every 6 frames) */
        elapsed_frames++;
        if (elapsed_frames >= 6) {
            elapsed_frames = 0;
            if (elapsed_ds < 60000) elapsed_ds++;
            if (game_mode == MODE_SPRINT || game_mode == MODE_ULTRA || game_mode == MODE_CHEESE) {
                hud_dirty = 1;
            }
            if (game_mode == MODE_ULTRA && elapsed_ds >= 1200) {
                finish_game(1);
                vsync(); flush_vram(); continue;
            }
        }

        /* Cycle CGB callout chunks */
        if (callout_timer > 0) {
            callout_timer--;
            if (hud_chunk_cnt > 1) {
                hud_chunk_tick++;
                if (hud_chunk_tick >= 16) {
                    hud_chunk_tick = 0;
                    hud_chunk_idx = (uint8_t)((hud_chunk_idx + 1) % hud_chunk_cnt);
                    hud_dirty = 1;
                }
            }
            if (callout_timer == 0) hud_dirty = 1;
        }

        if (pressed & J_START) {
            state = ST_PAUSED;
            pause_cursor = 0;
            draw_pause_menu();
            vsync(); flush_vram(); continue;
        }

        /* Native On-Cartridge Undo chord: SELECT + B on same frame! */
        if ((pressed & J_SELECT) && (pressed & J_B)) {
            undo_pop();
        } else {
            if (pressed & J_SELECT) do_hold();
            if ((pressed & J_A) && (pressed & J_B)) try_rotate(2);
            else if (pressed & J_A) try_rotate(1);
            else if (pressed & J_B) try_rotate(3);
        }

        /* Horizontal DAS / ARR / DCD */
        if (pressed & J_LEFT) {
            das_dir = -1; das_timer = 0; arr_timer = 0; dcd_timer = 0;
            if (try_move(-1, 0)) sfx_move();
        } else if (pressed & J_RIGHT) {
            das_dir = 1; das_timer = 0; arr_timer = 0; dcd_timer = 0;
            if (try_move(1, 0)) sfx_move();
        } else {
            if (das_dir == -1 && !(cur & J_LEFT)) { das_dir = (cur & J_RIGHT) ? 1 : 0; das_timer = 0; arr_timer = 0; }
            else if (das_dir == 1 && !(cur & J_RIGHT)) { das_dir = (cur & J_LEFT) ? -1 : 0; das_timer = 0; arr_timer = 0; }
            if (das_dir != 0) {
                if (dcd_timer > 0) dcd_timer--;
                else if (das_timer < opt.das_f) das_timer++;
                else if (opt.arr_f == 0) { while (try_move(das_dir, 0)); }
                else {
                    arr_timer++;
                    if (arr_timer >= opt.arr_f) { arr_timer = 0; try_move(das_dir, 0); }
                }
            }
        }

        /* Soft Drop */
        if (cur & J_DOWN) {
            if (opt.sdr_f == 0) {
                uint8_t moved = 0;
                while (try_move(0, 1)) { moved = 1; score++; }
                if (moved) hud_dirty = 1;
            } else {
                sdr_timer++;
                if (sdr_timer >= opt.sdr_f) {
                    sdr_timer = 0;
                    if (try_move(0, 1)) { score++; hud_dirty = 1; }
                }
            }
        } else {
            sdr_timer = 0;
        }

        /* Hard Drop */
        if (pressed & J_UP) {
            uint8_t dist = 0;
            while (try_move(0, 1)) dist++;
            score += (uint32_t)(dist * 2);
            hud_dirty = 1;
            sfx_drop();
            lock_and_clear();
        } else {
            if (game_mode != MODE_ZEN && game_mode != MODE_PCTRAIN) {
                uint8_t g_lim = (game_mode == MODE_MARATHON) ? GRAV_FRAMES[level > 15 ? 15 : (level - 1)] : 48;
                grav_timer++;
                if (grav_timer >= g_lim) { grav_timer = 0; try_move(0, 1); }
            }
            if (!can_place(cur_type, cur_rot, cur_x, (int8_t)(cur_y + 1))) {
                if (opt.lock_f > 0 && game_mode != MODE_ZEN && game_mode != MODE_PCTRAIN) {
                    lock_timer++;
                    if (lock_timer >= opt.lock_f) { sfx_drop(); lock_and_clear(); }
                }
            } else {
                lock_timer = 0;
            }
        }

        if (state == ST_PLAYING) {
            if (hud_dirty) stage_hud();
            if (board_dirty) stage_board_full();
            update_piece_sprites();
        }
        vsync();
        flush_vram();
    }
}
