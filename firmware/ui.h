/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket X — UI v4 (v36): a PLAY screen and an EDIT screen, like the big multi-effects (Helix / HX Stomp,
 * Boss GT / GX): the preset readable from a distance, the chain in colour, big clear settings. No flicker: nothing
 * is cleared, every element is a fixed box redrawn in one pixel stream, and only when it changed.
 *
 *  PLAY                                   EDIT (a block)
 *  +------------------------------+       +------------------------------+
 *  | VOL 80     EDITED     C1 42% |       |#AMP ######################ON#|  band in the block's colour
 *  | 07   JCM900                  |       | <         JCM900          >  |  model
 *  |      4x12 GREEN              |       | GAIN                     55  |
 *  |        BRIT CRUNCH           |       | ==========-----------------  |  up to 5 settings, bar + value
 *  | [GT][CMP][PIT][SFX][SYN][DRV]|       | BASS                     50  |
 *  | [AMP][CAB][EQ][MOD][DLY][REV]|       | ...                          |
 *  | AMP   JCM900             ON  |       |                              |
 *  | PUSH EDIT   FOOT: PRESETS    |       | PUSH EDIT   HOME BACK DSP 42%|
 *  +------------------------------+       +------------------------------+
 *
 * Controls (ui_buttons, ui_turn and ui_action below: the main loop and the simulator both use them):
 * KNOB = select / adjust; PUSH = open / edit / confirm; HOME = back to PLAY, on PLAY the preset list (v42), hold 0.7 s =
 * tuner, release and hold again = GLOBAL; FOOTSWITCHES = next / previous preset, both together = tuner (v42);
 * AMP CAB DLY REV MOD = that block's page (press again = on/off); FX = the next of GT, BST, CMP, SFX, EQ in the
 * preset's chain order (v42). Hold PUSH = SAVE (into one of the 52 slots, in flash). Hold FX = MIDI.
 * Double-click PUSH on PLAY = MOVE the selected block: KNOB moves it along the chain, PUSH drops it, HOME puts it back.
 * Patch volume is independent of the gate, on PATCH SETTINGS (FX after Valve Level).
 * v48: hold CAB = STOMP mode on / off (PATCH mode: the footswitches change presets). In STOMP mode each footswitch
 * switches what the preset assigns it: a block on / off, or BYPASS (the dry guitar, DSP off); both together = tuner.
 * To assign: hold the footswitch and press a block button (MOD AMP CAB DLY REV), or FX to step through GT BST CMP PIT SYN SFX EQ
 * MOD DLY REV, BYPASS, nothing (v75: BST, PRE / BOOST, is a block like the others). The assignment is part of the preset (EDITED, hold PUSH to save).
 */
#pragma once
#include "px_scene.h"

enum { M_CHAIN, M_BLOCK, M_EDIT, M_TUNER, M_SAVE, M_MOVE, M_MIDI, M_LIST, M_DIAG, M_VALVE, M_GLOBAL, M_PATCH, M_SCENES, M_FOOTSWITCH };
static uint32_t st_gen;                 /* bumped on each save: the "EDITED" reference reloads */
static void st_get(uint32_t k, px_preset_t *p);
static int st_save(uint32_t k, const px_preset_t *p);
static int st_save_fs(uint32_t k, const px_preset_t *p, uint8_t fs);   /* v48: with the footswitches' assignment */
static int st_save_fsg(uint32_t k, const px_preset_t *p, uint8_t fs, const uint8_t *gs);   /* v75: and their gestures */
static void st_scene_of(uint32_t k, px_scene_record *scene);
static int st_save_scene(uint32_t k, const px_preset_t *p, uint8_t fs, const uint8_t *gs,
                         const px_scene_record *scene, uint8_t mode);
static int ui_gs_diff(void);
static uint8_t st_fs_of(uint32_t k);
static void st_gs_of(uint32_t k, uint8_t *out);
static int st_reset(uint32_t k);
static int st_saved(uint32_t k);
static void ui_restore_shed(void);
static void save_draw(void);
static void midi_draw(void);
static void list_draw(void);
static void global_open(void);
static void global_draw(void);
static void global_turn(int dd, int fast);
static void global_push(void);
static void global_back(void);
static uint32_t ui_mode = M_CHAIN, ui_blk = PX_B_SYN, ui_item = 0;
#define UI_PAGE (ui_mode == M_BLOCK || ui_mode == M_EDIT)   /* the block page has the focus */

#define C_OFF  0x2124                  /* a block switched off */
#define C_LINE 0x2945                  /* thin lines, connectors */
#define C_CARD 0x18E3                  /* a selected row */
#define C_BAR  0x3186                  /* the empty part of a bar */
#include "ui_colors.h"                 /* BLK_COL: the blocks' colours (also the web editor's, px_editor.h) */

/* geometry (font heights: FT_SM 15, FT_MD 23, FT_NM 32, FT_XL 45 px) */
#define S_H      20u                   /* status bar */
#define P_NUM_Y  26u                   /* PLAY: preset number */
#define P_NAME_Y 76u                   /* PLAY: preset name */
#define T_Y0     122u                  /* PLAY: 1st row of tiles */
#define T_DY     30u
#define T_COLS   5                     /* v70: 9 blocks, 5 + 4; v75: 10 blocks, 5 + 5 */
#define T_PITCH  47u
#define T_W      43u
#define T_H      24u
#define P_INFO_Y 186u                  /* PLAY: the selected block */
#define F_Y      222u                  /* footer (both screens) */
#define E_BAND   30u                   /* EDIT: block band */
#define E_TYPE_Y 36u                   /* EDIT: model row */
#define E_P0     70u                   /* EDIT: 1st setting */
#define E_ROW    30u
#define BAR_X    10u
#define BAR_W    220u
#define ST_X     164u                  /* the load figure's box: top right of PLAY, bottom right of a block page */
#define ST_W     72u                   /* (wide enough for "SAFE 999%", 70 px, and "PEAK 999%", 71 px) */
#define C_ALERT  0xB000                /* the overload banner: white text on it reads (contrast 7.1) */

static void num3(char *b, uint32_t v)  /* number without leading zeros */
{
    int i = 0;
    if (v >= 100u) b[i++] = (char)('0' + v / 100u);
    if (v >= 10u) b[i++] = (char)('0' + (v / 10u) % 10u);
    b[i++] = (char)('0' + v % 10u); b[i] = 0;
}
static uint16_t ui_dark(uint16_t c)    /* a colour at ~1/3: the "off" version of a block colour */
{
    return (uint16_t)((((c >> 11) & 31u) / 3u) << 11 | (((c >> 5) & 63u) / 3u) << 5 | ((c & 31u) / 3u));
}

/* what the load figure stands for: the overload banner (BYPASS), LOADING a NAM model (amber on the MODEL row, the amp name
 * greyed on PLAY), a late block (the figure in red), little headroom left (v42: the figure in amber) */
enum { UI_ST_NORM, UI_ST_LATE, UI_ST_BYPASS, UI_ST_LOADING, UI_ST_HIGH };
#define UI_LOAD_HIGH 80u               /* above this load the figure turns amber */

/* ---- cache of what is on screen ---- */
static struct {
    int full, screen;                  /* screen: 0 PLAY, 1 EDIT, -1 another page was drawn over it */
    uint32_t preset, vol; char name[14];
    int dirty;
    char play_title[20], play_level[16];
    uint8_t tile_on[PX_NBLK], tile_sel[PX_NBLK], tile_blk[PX_NBLK], tile_mv[PX_NBLK];
    int info_b, info_t, info_on, info_m;
    int blk, type, np, item, mode, on;
    uint8_t val[PX_NPAR];
    int hint, row_ld; uint32_t bnum;
    char status[12]; int status_kind;
} uc;
static void ui_invalidate(void) { uc.full = 1; }
static int ui_np(void) { return px_nparams((int)ui_blk, PRESET.type[ui_blk]); }
static int ui_nitems(void) { return 2 + ui_np(); }     /* 0 = type, 1 = on/off, 2.. = parameters */
static const char *ui_block_name(int b) { return b == PX_B_SYN ? "SYNTH" : px_block_name(b); }   /* (the documents' name) */

/* v42: a setting that picks from a list stepped one item a detent. v70: the lists (NAM MODEL, USER IR) are gone. */
static int ui_list_n(int b, int t, int k) { (void)b; (void)t; (void)k; return 0; }
static int ui_list_of(int b, int v) { (void)b; return v; }
static int ui_list_val(int b, int i) { (void)b; return i; }
static int ui_list_name(int b, int i, char *nm12) { (void)b; (void)i; nm12[0] = 0; return 0; }
static int ui_list_place(int b, int n, int cur, int *count)   /* cur's place among the filled items (1..), 0: an empty one */
{
    char nm[12];
    int at = 0;
    *count = 0;
    for (int i = 0; i < n; i++) if (ui_list_name(b, i, nm)) { ++*count; if (i == cur) at = *count; }
    return at;
}
static void ui_order_fix(void) { if (!px_order_valid(PRESET.order)) px_order_default(PRESET.order); }
static int ui_pos_of(uint32_t b) { for (int i = 0; i < PX_NBLK; i++) if (PRESET.order[i] == b) return i; return 0; }

static int bat_percent(int mv)         /* a Li-ion cell at rest: 4.15 V full, 3.30 V empty */
{
    static const int16_t V[12] = {3300, 3500, 3630, 3690, 3720, 3750, 3790, 3840, 3900, 3970, 4050, 4150};
    static const int8_t P[12] = {0, 5, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100};
    if (mv <= V[0]) return 0;
    for (int i = 1; i < 12; i++) if (mv < V[i]) return P[i - 1] + (P[i] - P[i - 1]) * (mv - V[i - 1]) / (V[i] - V[i - 1]);
    return 100;
}
/* battery, top centre of PLAY: a cell icon + "78%" (green / amber / red), "USB" when the 5 V supply is there, an empty cell and
 * "--" while there is no reading (v37: shown, not hidden: the raw readings are on the tuner page, bat_raw) */
static void draw_battery(int force)
{
    static int last = -100;
    int usb = bat_usb_mv > 4300, pct = bat_pct >= 0 ? bat_pct : bat_mv ? bat_percent(bat_mv) : -1, key = usb ? 1000 + (pct < 0 ? 0 : pct) : pct;
    if (!force && key == last) return;
    last = key;
    const uint32_t x = 84u, y = 4u;                    /* icon 22 x 12 + tip, then the text */
    uint16_t c = usb ? GRN : pct <= 15 ? RED : pct <= 30 ? YEL : GRN;
    lcd_rect(x, 0, 74, y, UI_PANEL); lcd_rect(x, y + 12u, 74, S_H - y - 12u, UI_PANEL);
    lcd_rect(x, y, 22, 1, UI_TXT); lcd_rect(x, y + 11u, 22, 1, UI_TXT);
    lcd_rect(x, y + 1u, 1, 10, UI_TXT); lcd_rect(x + 21u, y + 1u, 1, 10, UI_TXT);
    lcd_rect(x + 22u, y + 3u, 2, 6, UI_TXT); lcd_rect(x + 22u, y, 2, 3, UI_PANEL); lcd_rect(x + 22u, y + 9u, 2, 3, UI_PANEL);
    uint32_t f = pct < 0 ? (usb ? 18u : 0u) : (uint32_t)pct * 18u / 100u;
    if (f) lcd_rect(x + 2u, y + 2u, f, 8, c);
    if (f < 18u) lcd_rect(x + 2u + f, y + 2u, 18u - f, 8, UI_PANEL);
    lcd_rect(x + 1u, y + 1u, 1, 10, UI_PANEL); lcd_rect(x + 20u, y + 1u, 1, 10, UI_PANEL);
    lcd_rect(x + 2u, y + 1u, 18, 1, UI_PANEL); lcd_rect(x + 2u, y + 10u, 18, 1, UI_PANEL);
    char b[8] = "USB";
    if (!usb && pct < 0) { b[0] = '-'; b[1] = '-'; b[2] = 0; }
    else if (!usb) { num3(b, (uint32_t)pct); int i = 0; while (b[i]) i++; b[i] = '%'; b[i + 1] = 0; }
    lcd_rect(x + 24u, y, 4, 12, UI_PANEL);
    ft_box(x + 28u, 3, 46, b, &FT_SM, usb ? GRN : pct < 0 ? UI_DIM : (pct <= 15 ? RED : UI_TXT), UI_PANEL, 0);
}

/* ---- status bar / footer, shared ---- */
static px_preset_t ui_ref;             /* what the current slot holds */
static px_scene_sound ui_sounds[PX_SCENES];
static char ui_scene_names[PX_SCENES][PX_SCENE_NAME];
static uint8_t ui_scene_start, ui_scene, ui_scene_mode, ui_scene_recall;
static uint8_t ui_scene_count = PX_SCENES;
static uint32_t ui_scene_revision;

static void ui_scene_pack(px_preset_t *base, px_scene_record *record)
{
    *base = PRESET;
    memset(record, 0, sizeof *record);
    record->start = (uint8_t)(ui_scene_start | (ui_scene_start && ui_scene_count == 2u ? PX_SCENE_TWO : 0u));
    if (!ui_scene_start) return;
    px_scene_sound active;
    px_scene_capture(&active, &PRESET);
    memcpy(record->name, ui_scene_names, sizeof record->name);
    unsigned other = 0;
    for (unsigned i = 0; i < PX_SCENES; i++) {
        const px_scene_sound *sound = i == ui_scene ? &active : &ui_sounds[i];
        if (i + 1u == ui_scene_start) px_scene_apply(base, sound);
        else record->other[other++] = *sound;
    }
}

static void ui_scene_load(const px_scene_record *record)
{
    uc.hint = -1;
    ui_scene_revision++;
    ui_scene_start = record->start & (PX_SCENE_TWO - 1u);
    ui_scene_count = record->start & PX_SCENE_TWO ? 2u : PX_SCENES;
    ui_scene = ui_scene_start ? ui_scene_start - 1u : 0u;
    if (!ui_scene_start) ui_scene_mode = 0;
    memcpy(ui_scene_names, record->name, sizeof ui_scene_names);
    unsigned other = 0;
    for (unsigned i = 0; i < PX_SCENES; i++) {
        if (!ui_scene_start || i == ui_scene) px_scene_capture(&ui_sounds[i], &PRESET);
        else ui_sounds[i] = record->other[other++];
    }
}

static void ui_scene_select(unsigned scene)
{
    if (!ui_scene_start || scene >= ui_scene_count || scene == ui_scene) return;
    px_scene_capture(&ui_sounds[ui_scene], &PRESET);
    ui_scene = (uint8_t)scene;
    px_scene_apply(&PRESET, &ui_sounds[scene]);
    ui_scene_recall = 1;
}

static void ui_scene_enable(int enabled)
{
    if (!!ui_scene_start == !!enabled) return;
    const px_scene_record empty = {0};
    ui_scene_load(&empty);
    ui_scene_start = enabled ? 1u : 0u;
}

static void ui_scene_set_count(unsigned count)
{
    if (!ui_scene_start || count == ui_scene_count || (count != 2u && count != PX_SCENES)) return;
    if (ui_scene >= count) ui_scene_select(0);
    if (ui_scene_start > count) ui_scene_start = 1;
    ui_scene_count = (uint8_t)count;
    ui_scene_revision++;
}

static void ui_scene_default(unsigned scene)
{
    ui_scene_start = (uint8_t)(scene + 1u);
    ui_scene_revision++;
}

static void ui_scene_copy(unsigned scene)
{
    px_scene_capture(&ui_sounds[scene], &PRESET);
    ui_scene_revision++;
}

static void ui_scene_name(unsigned scene, const char *name)
{
    memset(ui_scene_names[scene], 0, PX_SCENE_NAME);
    for (unsigned i = 0; i < PX_SCENE_NAME - 1u && name[i]; i++)
        ui_scene_names[scene][i] = name[i];
    uc.hint = -1;
    ui_scene_revision++;
}

static int ui_dirty(void)              /* the preset differs from what its slot holds (hold PUSH to save) */
{
    static uint32_t ref_slot = ~0u, ref_gen = ~0u;
    static px_scene_record saved;
    if (ref_slot != cur_preset || ref_gen != st_gen) {
        st_get(cur_preset, &ui_ref);
        st_scene_of(cur_preset, &saved);
        ref_slot = cur_preset;
        ref_gen = st_gen;
    }
    px_preset_t base;
    px_scene_record live;
    ui_scene_pack(&base, &live);
    return memcmp(&ui_ref, &base, sizeof base) || memcmp(&saved, &live, sizeof live) ||
           ui_fs != st_fs_of(cur_preset) || ui_gs_diff();
}
/* v75: the footswitches' gestures, beside ui_fs: [0] left double tap, [1] left hold, [2] right double tap, [3] right hold; each an action: 0..9 a block on / off, 12 BYPASS,
 * 16 the tuner, 17 the next preset, 18 the previous preset, 19 footswitch mode. 15 is explicitly off; 0xFF uses the default. */
static uint8_t ui_gs[4] = {0xFF, 0xFF, 0xFF, 0xFF};
static uint8_t ui_fs_mode(void);
static int ui_save_patch(uint32_t k)
{
    px_preset_t base;
    px_scene_record scene;
    ui_scene_pack(&base, &scene);
    return st_save_scene(k, &base, ui_fs, ui_gs, &scene, ui_fs_mode());
}

static int ui_gs_diff(void) { uint8_t s[4]; st_gs_of(cur_preset, s); return memcmp(s, ui_gs, 4) != 0; }
enum { UI_GA_NONE = 15, UI_GA_TUNER = 16, UI_GA_NEXT = 17, UI_GA_PREV = 18, UI_GA_MODE = 19, UI_GA_DEFAULT = 0xFF };
static int ui_ga_valid(uint32_t a) { return a < PX_NBLK || a == PX_VALVE_ACTION || a == 12u || (a >= UI_GA_TUNER && a <= UI_GA_MODE); }
static uint8_t ui_ga_resolve(unsigned gesture, uint8_t action)
{
    if (action == UI_GA_DEFAULT) return gesture & 1u ? UI_GA_NONE : UI_GA_NEXT;
    return ui_ga_valid(action) ? action : UI_GA_NONE;
}
/* v48: STOMP mode (the footswitches' assignment: below, at ui_fs_toggle) */
#define UI_FS_BYP    12u
#define UI_FS_WHAMMY 13u
#define UI_FS_NONE   15u
#define UI_HOLD_CAB 800u               /* hold CAB: STOMP mode on / off */
static uint8_t ui_stomp, ui_byp;       /* STOMP mode; BYPASS engaged (the main loop hands it to the audio) */
static uint8_t ui_whammy_down;       /* one bit per footswitch, cleared on release */
static void ui_scene_switches(int enabled)
{
    ui_scene_mode = (uint8_t)enabled;
    if (enabled) ui_stomp = ui_byp = ui_whammy_down = 0;
}
/* v100: the footswitch mode is saved with each preset (px_store.h, ST_MODE_OFF): 0 PATCH, 1 STOMP, 2 SCENE */
static uint8_t ui_fs_mode(void) { return ui_scene_mode ? 2u : ui_stomp ? 1u : 0u; }
static void ui_fs_mode_load(uint8_t m)          /* after ui_scene_load; m > 2 (none saved): the mode stays as it is */
{
    ui_whammy_down = 0;
    if (m > 2u) return;
    ui_scene_mode = m == 2u && ui_scene_start;
    ui_stomp = m == 1u;
    if (!ui_stomp) ui_byp = 0;
}
static int ui_fs_valid(uint32_t t) { return t < PX_NBLK || t == PX_VALVE_ACTION || t == UI_FS_BYP || t == UI_FS_WHAMMY; }
static uint32_t ui_fs_get(int i) { uint32_t t = (uint32_t)(ui_fs >> (4 * i)) & 15u; return ui_fs_valid(t) ? t : UI_FS_NONE; }   /* (v75: 10 blocks, 0..9; 10 and 11 were accepted by the editor of v48..v74 but never meant: nothing; a stored 9 is cleared by st_migrate6) */
static const char *ui_fs_name(uint32_t t) { return t < PX_NBLK ? px_block_label((int)t) : t == PX_VALVE_ACTION ? "VLV" : t == UI_FS_BYP ? "BYP" : t == UI_FS_WHAMMY ? "WHM" : "---"; }
static int ui_whammy_enabled(void)
{
    return ui_stomp && PRESET.on[PX_B_PITCH] && PRESET.type[PX_B_PITCH] == PX_PIT_WHAMMY
        && (ui_fs_get(0) == UI_FS_WHAMMY || ui_fs_get(1) == UI_FS_WHAMMY);
}
static int ui_whammy_unison(void)
{
    return ui_whammy_enabled() && (!ui_whammy_down || ui_byp);
}
static void draw_status(int force)
{
    if (uc.screen != 0) return;        /* (EDIT: its band takes the top) */
    if (uc.status_kind == UI_ST_BYPASS) {                /* overload: the whole bar is the banner */
        if (force) { lcd_rect(0, 0, 240, 3, C_ALERT); ft_box(0, 3, 240, "OVERLOAD: SOUND BYPASSED", &FT_SM, WHT, C_ALERT, 1); lcd_rect(0, 18, 240, S_H - 18u, C_ALERT); }
        return;
    }
    if (force || uc.vol != master_vol) {
        char b[10] = "VOL "; num3(b + 4, master_vol);
        ft_box(0, 3, 66, b, &FT_SM, UI_DIM, UI_PANEL, 1);     /* (v36: 66 px; v35's 48 px cut "VOL 100" to "VOL 10") */
        uc.vol = master_vol;
    }
    lcd_rect(66, 0, 18, S_H, UI_PANEL); lcd_rect(158, 0, ST_X - 158u, S_H, UI_PANEL);
    draw_battery(force);
}
/* the DSP load, from the main loop: "DSP 42%", "DSP 88%!" (a block ran late), "SAFE 42%", "PEAK 150%" (bypassed). v42: which
 * cores ran is on the diagnostics page (ui_dg). Every text fits ST_W (tests/uisim.c checks the worst ones). */
static struct {                        /* the main loop's last DSP figures, for the diagnostics page */
    uint32_t load, peak, cl[2];        /* the load (the peak while bypassed), the peak since the preset, each core's (layer split) */
    uint8_t cores, split, guard, late, bypass;   /* cores: 0 C0, 1 C1, 2 both ("2C"); guard: the safety bypass's limit, % */
} ui_dg = {.guard = 85};
static uint16_t ui_shed;                               /* v75: the blocks the load safeguard switched off (px_shed.h): the status reads SHED */
static void ui_load_text(char *c, uint32_t l, int safe, int bypass, int late)
{
    if (l > 999u) l = 999u;
    c[0] = 0;
    b_str(c, safe ? "SAFE " : bypass ? "PEAK " : ui_shed ? "SHED " : ua_reamp ? "RMP " : "DSP ");   /* (v110: RMP = reamp is on: the computer's playback is the input) */
    b_num(c, l); b_str(c, "%");
    if (!safe && !bypass && late) b_str(c, "!");
}
static int ui_load_kind(uint32_t l, int safe, int bypass, int late, int loading)
{
    return loading ? UI_ST_LOADING : bypass ? UI_ST_BYPASS : late ? UI_ST_LATE : !safe && (l > UI_LOAD_HIGH || ui_shed) ? UI_ST_HIGH : UI_ST_NORM;
}
static void ui_status(const char *s, int kind)
{
    if (ui_mode == M_TUNER || ui_mode == M_SAVE || ui_mode == M_MIDI || ui_mode == M_LIST || ui_mode == M_DIAG || ui_mode == M_GLOBAL || ui_mode == M_SCENES || ui_mode == M_FOOTSWITCH) return;
    int same = uc.status_kind == kind;
    for (int i = 0; i < 12; i++) { if (uc.status[i] != s[i]) same = 0; if (!s[i]) break; }
    if (same && !uc.full) return;
    int was = uc.status_kind;
    for (int i = 0; i < 12; i++) { uc.status[i] = s[i]; if (!s[i]) break; }
    uc.status[11] = 0;
    uc.status_kind = kind;
    if ((was == UI_ST_BYPASS) != (kind == UI_ST_BYPASS)) { uc.full = 1; return; }   /* the banner comes or goes: redraw the page */
    if (kind == UI_ST_BYPASS) { uc.hint = -1; return; }                              /* (on PLAY the footer shows the peak; a block page's red footer has the instruction alone) */
    int ld = kind == UI_ST_LOADING && uc.screen == 0;     /* on a block page the MODEL row says it instead */
    ft_box(ST_X, uc.screen ? F_Y + 3u : 3u, ST_W, ld ? "LOADING" : s, &FT_SM, kind == UI_ST_LATE ? RED : ld || kind == UI_ST_HIGH ? UI_ACC : UI_DIM, UI_PANEL, 2);
}
static void draw_hint(int force)
{
    int h = (int)ui_mode, alert = uc.status_kind == UI_ST_BYPASS;
    int scene = !alert && h == M_CHAIN && ui_scene_start;
    int stomp = !alert && h == M_CHAIN && ui_stomp;      /* v48: STOMP mode on PLAY: the footswitches' assignment */
    int save = !alert && !stomp && h == M_CHAIN && uc.dirty;   /* EDITED shows on PLAY: the footer names SAVE */
    int shed = !alert && h == M_CHAIN && ui_shed;
    int key = h | alert << 4 | save << 5 | stomp << 6 | (stomp && ui_byp) << 7 | (stomp ? (int)ui_fs << 8 : 0);
    if (shed) key |= 1 << 22;
    if (scene) key |= (1 + ui_scene + (ui_scene_mode ? 4 : 0)) << 16 | uc.dirty << 20 | (ui_scene_count == 2u) << 21;
    if (!force && uc.hint == key) return;
    uc.hint = key;
    if (alert) {                                         /* overload: what to do (a block page's whole footer turns red) */
        char t[40]; t[0] = 0;
        b_str(t, uc.screen ? "OVERLOAD: TURN A BLOCK OFF" : "TURN A BLOCK OFF  ");
        if (!uc.screen) b_str(t, uc.status);
        if (uc.screen) lcd_rect(0, F_Y, 240, 3, C_ALERT);
        ft_box(0, F_Y + 3u, 240, t, &FT_SM, WHT, uc.screen ? C_ALERT : UI_PANEL, 1);
        return;
    }
    if (shed) {
        ft_box(0, F_Y + 3u, 240, "FX+PUSH: RESTORE BLOCKS", &FT_SM, UI_ACC, UI_PANEL, 1);
        return;
    }
    if (scene && ui_scene_mode) {
        ft_box(0, F_Y + 3u, 240, ui_scene_count == 2u ? "EITHER SWITCH: A / B" : "LEFT: PREV   RIGHT: NEXT", &FT_SM, UI_ACC, UI_PANEL, 1);
        return;
    }
    if (stomp) {
        char t[40]; t[0] = 0;
        b_str(t, ui_byp ? "BYPASSED   L: " : "STOMP   L: "); b_str(t, ui_fs_name(ui_fs_get(0)));
        b_str(t, "   R: "); b_str(t, ui_fs_name(ui_fs_get(1)));
        ft_box(0, F_Y + 3u, 240, t, &FT_SM, ui_byp ? WHT : UI_ACC, ui_byp ? C_ALERT : UI_PANEL, 1);
        return;
    }
    if (save) {
        ft_box(0, F_Y + 3u, 116, "PUSH: EDIT", &FT_SM, UI_DIM, UI_PANEL, 2);
        ft_box(116, F_Y + 3u, 124, "  HOLD: SAVE", &FT_SM, UI_ACC, UI_PANEL, 0);
        return;
    }
    const char *t = h == M_MOVE ? "KNOB: MOVE    PUSH: DROP"
                  : h == M_EDIT ? "KNOB: VALUE   PUSH: OK"
                  : h == M_BLOCK ? "KNOB: SELECT  PUSH: EDIT"
                  : "KNOB: BLOCK  PUSH: EDIT  HOME: LIST";
    ft_box(0, F_Y + 3u, uc.screen ? ST_X - 2u : 240u, t, &FT_SM, UI_DIM, UI_PANEL, uc.screen ? 0 : 1);
}

/* ===================================================== PLAY ======== */
static const char *ui_type_label(int b, int t)   /* (v75: a retired type never reaches the screen: px_preset_canonical turns it into a live type, off) */
{ return px_type_name(b, t); }
static void draw_play_top(int force)
{
    if (force || uc.preset != cur_preset) {
        char b[4]; uint32_t n = cur_preset + 1u;
        b[0] = (char)('0' + n / 10u); b[1] = (char)('0' + n % 10u); b[2] = 0;
        ft_box(6, P_NUM_Y, 84, b, &FT_XL, UI_ACC, UI_BG, 0);
        uc.preset = cur_preset;
    }
    char title[20] = "", level[16] = "";
    if (ui_scene_start) {
        if (ui_scene_names[ui_scene][0]) {
            title[0] = (char)('A' + ui_scene);
            b_str(title, " ");
            b_str(title, ui_scene_names[ui_scene]);
        } else {
            b_str(title, "SCENE A");
            title[6] = (char)('A' + ui_scene);
        }
    } else b_str(title, ui_stomp ? "STOMP MODE" : "PATCH MODE");
    const int db = ((int)PRESET.patch_volume - 50) * 3;
    const unsigned magnitude = (unsigned)(db < 0 ? -db : db);
    if (db) b_str(level, db < 0 ? "-" : "+");
    b_num(level, magnitude / 10u);
    if (magnitude % 10u) { b_str(level, "."); b_num(level, magnitude % 10u); }
    b_str(level, " DB");
    if (force || memcmp(uc.play_title, title, sizeof title)) {
        ft_box(94, P_NUM_Y + 4u, 142, title, &FT_MD, ui_scene_start ? UI_ACC : UI_TXT, UI_BG, 0);
        memcpy(uc.play_title, title, sizeof title);
    }
    if (force || memcmp(uc.play_level, level, sizeof level)) {
        ft_box(94, P_NUM_Y + 29u, 88, level, &FT_SM, UI_DIM, UI_BG, 0);
        memcpy(uc.play_level, level, sizeof level);
    }
    int d = ui_dirty();                                /* EDITED: the sound differs from its saved slot */
    if (force || d != uc.dirty) { ft_box(182, P_NUM_Y + 29u, 54, d ? "EDITED" : "", &FT_SM, UI_ACC, UI_BG, 2); uc.dirty = d; }
    int nchg = force;
    for (int i = 0; i < 14; i++) if (uc.name[i] != PRESET.name[i]) nchg = 1;
    if (nchg) {
        ft_box(0, P_NAME_Y, 240, PRESET.name, &FT_NM, UI_TXT, UI_BG, 1);
        for (int i = 0; i < 14; i++) uc.name[i] = PRESET.name[i];
    }
}
/* ---- chain tiles: position i shows block PRESET.order[i] ---- */
static uint32_t tile_x(int i) { return 4u + (uint32_t)(i % T_COLS) * T_PITCH; }
static uint32_t tile_y(int i) { return T_Y0 + (uint32_t)(i / T_COLS) * T_DY; }
static void draw_tile(int i)
{
    int b = PRESET.order[i];
    uint32_t x = tile_x(i), y = tile_y(i);
    int on = PRESET.on[b] != 0, sel = (b == (int)ui_blk), mv = sel && ui_mode == M_MOVE;
    uint16_t bg = mv ? UI_ACC : (on ? BLK_COL[b] : C_OFF), fg = (on || mv) ? BLK : ft_mix(BLK_COL[b], C_OFF, 11);   /* (an off label: the block's colour at 11/15, contrast 2.6 to 7.2) */
    ui_rbox(x - 2u, y - 2u, T_W + 4u, T_H + 4u, 5, sel ? WHT : UI_BG, UI_BG);   /* selection ring (or nothing) */
    ui_rbox(x, y, T_W, T_H, 4, bg, sel ? WHT : UI_BG);
    ft_box(x + 2u, y + 5u, T_W - 4u, px_block_label(b), &FT_SM, fg, bg, 1);
    uc.tile_on[i] = (uint8_t)on; uc.tile_sel[i] = (uint8_t)sel; uc.tile_blk[i] = (uint8_t)b; uc.tile_mv[i] = (uint8_t)mv;
}
static void draw_tiles(int force)
{
    ui_order_fix();
    for (int i = 0; i < PX_NBLK; i++) {
        int b = PRESET.order[i], on = PRESET.on[b] != 0, sel = (b == (int)ui_blk), mv = sel && ui_mode == M_MOVE;
        if (force || uc.tile_blk[i] != b || uc.tile_on[i] != on || uc.tile_sel[i] != sel || uc.tile_mv[i] != mv) draw_tile(i);
    }
    if (force)                                         /* v70: the grid's cells after the last block, empty */
        for (int i = PX_NBLK; i % T_COLS; i++) lcd_rect(tile_x(i) - 2u, tile_y(i) - 2u, T_W + 4u, T_H + 4u, UI_BG);
}
static void draw_info(int force)       /* the selected block: label, model, on/off */
{
    int b = (int)ui_blk, t = PRESET.type[b], on = PRESET.on[b] != 0;
    int m = ui_list_n(b, t, 0) ? ui_list_of(b, PRESET.p[b][0]) : -1;
    if (!force && uc.info_b == b && uc.info_t == t && uc.info_on == on && uc.info_m == m) return;
    char nm[12];
    const char *tn = ui_type_label(b, t);
    if (m >= 0) { ui_list_name(b, m, nm); tn = nm; }
    ft_box(0, P_INFO_Y, 8, "", &FT_MD, UI_TXT, UI_BG, 0);
    ft_box(8, P_INFO_Y, 54, px_block_label(b), &FT_MD, BLK_COL[b], UI_BG, 0);
    ft_box(62, P_INFO_Y, 132, tn, &FT_MD, on ? UI_TXT : UI_DIM, UI_BG, 0);
    lcd_rect(194, P_INFO_Y, 40, 4, UI_BG); lcd_rect(194, P_INFO_Y + 19u, 40, 4, UI_BG);
    ft_box(194, P_INFO_Y + 4u, 40, on ? "ON" : "OFF", &FT_SM, on ? BLK_COL[b] : UI_DIM, UI_BG, 2);
    lcd_rect(234, P_INFO_Y, 6, 23, UI_BG);
    uc.info_b = b; uc.info_t = t; uc.info_on = on; uc.info_m = m;
}

/* ===================================================== EDIT ======== */
static void draw_band(int force)       /* the block's name on its colour, ON / OFF pill (item 1) */
{
    int on = PRESET.on[ui_blk] != 0, sel = (UI_PAGE && ui_item == 1u);
    if (!(force || uc.blk != (int)ui_blk || uc.bnum != cur_preset || uc.on != on || (uc.item == 1) != sel)) return;
    uint16_t c = BLK_COL[ui_blk];
    if (force || uc.blk != (int)ui_blk || uc.bnum != cur_preset) {   /* (the preset number: a change over MIDI does not leave the page) */
        char n[4]; num3(n, cur_preset + 1u);
        lcd_rect(0, 0, 240, 4, c); lcd_rect(0, 27, 240, E_BAND - 27u, c); lcd_rect(0, 4, 8, 23, c);
        lcd_rect(8, 4, 24, 23, c); ui_rbox(8, 6, 24, 19, 5, BLK, c);
        ft_box(10, 8, 20, n, &FT_SM, c, BLK, 1);
        lcd_rect(32, 4, 4, 23, c);
        ft_box(36, 4, 136, ui_block_name((int)ui_blk), &FT_MD, BLK, c, 0);
        lcd_rect(172, 4, 4, 23, c); lcd_rect(232, 4, 8, 23, c);
        uc.bnum = cur_preset;
    }
    ui_rbox(176, 4, 56, 23, 6, sel ? WHT : c, c);
    ui_rbox(178, 6, 52, 19, 5, on ? BLK : ui_dark(c), sel ? WHT : c);
    ft_box(182, 8, 44, on ? "ON" : "OFF", &FT_SM, on ? c : UI_TXT, on ? BLK : ui_dark(c), 1);
}
static void draw_type(void)
{
    int sel = (UI_PAGE && ui_item == 0u), ed = sel && ui_mode == M_EDIT, many = px_ntypes((int)ui_blk) > 1;
    uint16_t bg = sel ? C_CARD : UI_BG, fg = ed ? UI_ACC : UI_TXT;
    ui_rbox(4, E_TYPE_Y - 2u, 232, 28, 5, bg, UI_BG);
    ft_box(8, E_TYPE_Y, 20, sel && many ? "<" : "", &FT_MD, UI_ACC, bg, 1);   /* (v42: no arrows on a block of one model) */
    ft_box(28, E_TYPE_Y, 184, ui_type_label((int)ui_blk, PRESET.type[ui_blk]), &FT_MD, fg, bg, 1);
    ft_box(212, E_TYPE_Y, 20, sel && many ? ">" : "", &FT_MD, UI_ACC, bg, 1);
}
static int ui_loading_row(int k)       /* the NAM amp's MODEL row while its model loads */
{
    (void)k; return 0;                                 /* (v70: nothing loads) */
}
#define E_LIST_X 96u                   /* a list setting: its place at the left, the item's name from here */
static void draw_bar(int k)            /* value + bar: the only thing that moves while adjusting */
{
    uint32_t y = E_P0 + (uint32_t)k * E_ROW;
    int sel = (UI_PAGE && (int)ui_item == k + 2), ed = sel && ui_mode == M_EDIT, t = PRESET.type[ui_blk];
    int ln = ui_list_n((int)ui_blk, t, k), ld = ui_loading_row(k);
    uint16_t bg = sel ? C_CARD : UI_BG, vc = ld ? UI_DIM : ed ? UI_ACC : UI_TXT;   /* (the new name stays grey until it plays) */
    uint16_t fc = ed ? UI_ACC : BLK_COL[ui_blk];
    uint32_t v = PRESET.p[ui_blk][k]; if (v > 100u) v = 100u;
    char b[16];
    uc.val[k] = (uint8_t)v;
    if (ln) {                          /* "MODEL 6/14", the name, one segment per filled item */
        int cur = ui_list_of((int)ui_blk, (int)v), n, at = ui_list_place((int)ui_blk, ln, cur, &n);
        char nm[12];
        b[0] = 0; b_str(b, px_param_name((int)ui_blk, t, k)); b_str(b, " ");
        if (at) b_num(b, (uint32_t)at); else b_str(b, "-");
        b_str(b, "/"); b_num(b, (uint32_t)n);
        ft_box(BAR_X, y + 5u, E_LIST_X - BAR_X, ld ? "LOADING" : b, &FT_SM, ld ? UI_ACC : sel ? WHT : UI_DIM, bg, 0);
        ui_list_name((int)ui_blk, cur, nm);
        ft_box(E_LIST_X, y + 1u, 230u - E_LIST_X, nm, &FT_MD, vc, bg, 2);
        uint32_t sw = n ? BAR_W / (uint32_t)n : BAR_W;
        for (int i = 0; i < n; i++) {
            lcd_rect(BAR_X + (uint32_t)i * sw, y + 24u, sw - 1u, 4, i + 1 == at ? fc : C_BAR);
            lcd_rect(BAR_X + (uint32_t)i * sw + sw - 1u, y + 24u, 1, 4, bg);
        }
        if (sw * (uint32_t)n < BAR_W) lcd_rect(BAR_X + sw * (uint32_t)n, y + 24u, BAR_W - sw * (uint32_t)n, 4, n ? bg : C_BAR);
        return;
    }
    if (!px_param_text((int)ui_blk, t, k, (int)v, b)) num3(b, v);   /* "+5TH", "440 MS"... */
    ft_box(140, y + 1u, 90, b, &FT_MD, vc, bg, 2);
    uint32_t w = v * BAR_W / 100u;
    if (w) lcd_rect(BAR_X, y + 24u, w, 4, fc);
    if (w < BAR_W) lcd_rect(BAR_X + w, y + 24u, BAR_W - w, 4, C_BAR);
}
static void draw_row(int k)            /* one full setting row */
{
    uint32_t y = E_P0 + (uint32_t)k * E_ROW;
    if (k >= ui_np()) { lcd_rect(0, y, 240, E_ROW, UI_BG); return; }
    int sel = (UI_PAGE && (int)ui_item == k + 2);
    uint16_t bg = sel ? C_CARD : UI_BG;
    ui_rbox(4, y, 232, E_ROW - 1u, 5, bg, UI_BG);
    lcd_rect(0, y + E_ROW - 1u, 240, 1, UI_BG);
    if (sel) lcd_rect(4, y + 6u, 3, 14, UI_ACC);                 /* accent marker */
    int ld = ui_loading_row(k);
    if (!ui_list_n((int)ui_blk, PRESET.type[ui_blk], k))         /* (a list setting draws its label with its place) */
        ft_box(BAR_X, y + 5u, 130, ld ? "LOADING" : px_param_name((int)ui_blk, PRESET.type[ui_blk], k), &FT_SM, ld ? UI_ACC : sel ? WHT : UI_DIM, bg, 0);
    if (k == 0) uc.row_ld = ld;
    draw_bar(k);
}
static void draw_item(int it)
{
    if (it == 0) draw_type();
    else if (it == 1) draw_band(1);
    else draw_row(it - 2);
}
static void draw_edit(int force)
{
    int type = PRESET.type[ui_blk], np = ui_np(), on = PRESET.on[ui_blk] != 0;
    if (force || uc.blk != (int)ui_blk || uc.type != type) {
        draw_band(1); draw_type();
        lcd_rect(0, E_TYPE_Y + 26u, 240, E_P0 - E_TYPE_Y - 26u, UI_BG);
        for (int k = 0; k < PX_NPAR; k++) draw_row(k);
        lcd_rect(0, E_P0 + PX_NPAR * E_ROW, 240, F_Y - (E_P0 + PX_NPAR * E_ROW), UI_BG);
        uc.blk = (int)ui_blk; uc.type = type; uc.np = np; uc.item = (int)ui_item; uc.mode = (int)ui_mode; uc.on = on;
        return;
    }
    if (uc.item != (int)ui_item || uc.mode != (int)ui_mode) {   /* highlight moved: 2 items only */
        int old = uc.item;
        uc.item = (int)ui_item; uc.mode = (int)ui_mode;
        if (old != (int)ui_item) draw_item(old);
        draw_item((int)ui_item);
    }
    if (uc.on != on || uc.bnum != cur_preset) { draw_band(1); uc.on = on; }
    if (np > 0 && ui_loading_row(0) != uc.row_ld) draw_row(0);
    for (int k = 0; k < np; k++) if (uc.val[k] != PRESET.p[ui_blk][k]) draw_bar(k);
}

/* ---- render: sends only what changed to the screen ---- */
static void ui_valve_draw(void)
{
    static unsigned shown;
    const int edit_level = ui_item == 1u;
    const unsigned state = PRESET.valve_drive | (unsigned)PRESET.valve_on << 8
                         | (unsigned)PRESET.valve_level << 9 | (unsigned)edit_level << 16;
    if (uc.screen != 2 || uc.full) {
        uc.screen = 2; uc.full = 0; shown = ~0u;
        lcd_rect(0, 0, 240, 240, UI_BG);
        ft_box(0, 4, 240, "VALVE INPUT", &FT_MD, BLK, UI_ACC, 1);
    }
    if (shown == state) return;
    shown = state;
    char drive[16] = "DRIVE ";
    b_num(drive, (unsigned)px_valve_drive_db(PRESET.valve_drive));
    b_str(drive, " DB");
    char level[16] = "LEVEL ";
    const int halves = (int)PRESET.valve_level - (int)PX_VALVE_LEVEL_UNITY;
    unsigned magnitude = (unsigned)(halves < 0 ? -halves : halves);
    if (halves) b_str(level, halves < 0 ? "-" : "+");
    b_num(level, magnitude / 2u);
    if (magnitude % 2u) b_str(level, ".5");
    b_str(level, " DB");
    ft_box(0, 55, 240, PRESET.valve_on ? "ON" : "OFF", &FT_MD, UI_ACC, UI_BG, 1);
    ft_box(0, 101, 240, drive, &FT_MD, edit_level ? UI_TXT : BLK, edit_level ? UI_BG : UI_ACC, 1);
    ft_box(0, 143, 240, level, &FT_MD, edit_level ? BLK : UI_TXT, edit_level ? UI_ACC : UI_BG, 1);
    ft_box(0, F_Y + 3u, 240, edit_level ? "FX: NEXT   PUSH: ON/OFF" : "FX: LEVEL   PUSH: ON/OFF", &FT_SM, UI_DIM, UI_PANEL, 1);
}
static void ui_patch_draw(void)
{
    static unsigned shown = ~0u;
    if (uc.screen != 3 || uc.full) {
        uc.screen = 3; uc.full = 0; shown = ~0u;
        lcd_rect(0, 0, 240, 240, UI_BG);
        ft_box(0, 4, 240, "PATCH SETTINGS", &FT_MD, BLK, UI_ACC, 1);
        ft_box(0, 85, 240, "PATCH VOLUME", &FT_MD, UI_TXT, UI_BG, 1);
        ft_box(0, F_Y + 3u, 240, "PUSH: SCENES  FX: SWITCHES", &FT_SM, UI_DIM, UI_PANEL, 1);
    }
    if (shown != PRESET.patch_volume) {
        shown = PRESET.patch_volume;
        char value[16] = "";
        int db = ((int)shown - 50) * 3;
        if (db) b_str(value, db < 0 ? "-" : "+");
        unsigned v = (unsigned)(db < 0 ? -db : db);
        b_num(value, v / 10u); if (v % 10u) { b_str(value, "."); b_num(value, v % 10u); }
        b_str(value, " DB");
        ft_box(0, 125, 240, value, &FT_MD, BLK, UI_ACC, 1);
    }
}
enum { SC_ENABLE, SC_ACTIVE, SC_NAME, SC_COPY, SC_DEFAULT, SC_SWITCHES, SC_COUNT, SC_ROWS };
static struct {
    uint8_t row, editing, value, cursor, source;
    char name[PX_SCENE_NAME];
} sc;

static void ui_scenes_open(void)
{
    memset(&sc, 0, sizeof sc);
    ui_mode = M_SCENES;
}

static void ui_scenes_draw(void)
{
    static uint32_t last_revision;
    static int last_row, last_editing, last_value, last_cursor, last_scene, last_mode;
    static char last_name[PX_SCENE_NAME];
    const int redraw = uc.screen != 4 || uc.full;
    if (redraw) {
        uc.screen = 4;
        uc.full = 0;
        lcd_rect(0, 0, 240, 240, UI_BG);
        ft_box(0, 4, 240, "SCENES", &FT_MD, BLK, UI_ACC, 1);
    }
    if (!redraw && last_revision == ui_scene_revision && last_row == sc.row &&
        last_editing == sc.editing && last_value == sc.value && last_cursor == sc.cursor &&
        last_scene == ui_scene && last_mode == ui_scene_mode &&
        !memcmp(last_name, sc.name, sizeof last_name)) return;
    last_revision = ui_scene_revision;
    last_row = sc.row; last_editing = sc.editing; last_value = sc.value; last_cursor = sc.cursor;
    last_scene = ui_scene; last_mode = ui_scene_mode;
    memcpy(last_name, sc.name, sizeof last_name);

    static const char *const labels[SC_ROWS] = {"SCENES", "ACTIVE", "NAME", "COPY TO", "DEFAULT", "FOOTSWITCHES", "SCENE COUNT"};
    for (unsigned row = 0; row < SC_ROWS; row++) {
        const int selected = row == sc.row;
        const int editing = selected && sc.editing;
        const uint16_t bg = editing ? UI_ACC : selected ? C_CARD : UI_BG;
        const uint16_t fg = editing ? BLK : (row == SC_ENABLE || ui_scene_start) ? UI_TXT : UI_DIM;
        const unsigned y = 32u + row * 25u;
        const char *value = "";
        char letter[2] = {0};
        if (row == SC_ENABLE) value = (editing ? sc.value : ui_scene_start) ? "ON" : "OFF";
        else if (ui_scene_start) {
            switch (row) {
            case SC_COUNT: value = (editing ? sc.value : ui_scene_count) == 2u ? "2 (A/B)" : "3 (A/B/C)"; break;
            case SC_ACTIVE: letter[0] = (char)('A' + (editing ? sc.value : ui_scene)); value = letter; break;
            case SC_NAME: value = ui_scene_names[ui_scene]; break;
            case SC_COPY: if (editing) letter[0] = (char)('A' + sc.value); value = letter; break;
            case SC_DEFAULT: letter[0] = (char)('A' + (editing ? sc.value : ui_scene_start - 1u)); value = letter; break;
            case SC_SWITCHES: value = (editing ? sc.value : ui_scene_mode) ? "SCENE" : ui_stomp ? "STOMP" : "PATCH"; break;
            }
        }
        lcd_rect(0, y, 240, 24, bg);
        ft_box(8, y + 6u, 115, labels[row], &FT_SM, fg, bg, 0);
        if (row == SC_NAME && editing) {
            for (unsigned i = 0; i < PX_SCENE_NAME - 1u; i++) {
                const char ch[2] = {sc.name[i] == ' ' ? '_' : sc.name[i], 0};
                ft_box(124u + i * 12u, y + 6u, 12, ch, &FT_SM, i == sc.cursor ? WHT : BLK,
                       i == sc.cursor ? BLK : bg, 1);
            }
        } else ft_box(124, y + 6u, 108, value, &FT_SM, fg, bg, 2);
    }
    const char *hint = !sc.editing ? "PUSH: EDIT   HOME: BACK" :
        sc.row == SC_NAME ? "PUSH: NEXT   FX: DONE" : "PUSH: APPLY   HOME: CANCEL";
    ft_box(0, F_Y + 3u, 240, hint, &FT_SM, UI_DIM, UI_PANEL, 1);
}

static void ui_scenes_turn(int delta, int fast)
{
    const unsigned count = ui_scene_start ? SC_ROWS : 1u;
    const unsigned direction = delta > 0 ? 1u : count - 1u;
    if (!sc.editing) sc.row = (sc.row + direction) % count;
    else if (sc.row == SC_NAME) {
        const int step = fast ? 5 : 1;
        const int ch = sc.name[sc.cursor] - ' ';
        sc.name[sc.cursor] = (char)(' ' + (ch + 95 + delta * step) % 95);
    } else if (sc.row == SC_COUNT) sc.value = (uint8_t)(5u - sc.value);
    else if (sc.row == SC_ENABLE || sc.row == SC_SWITCHES) sc.value ^= 1u;
    else {
        const unsigned step = delta > 0 ? 1u : ui_scene_count - 1u;
        do { sc.value = (sc.value + step) % ui_scene_count; } while (sc.row == SC_COPY && sc.value == ui_scene);
    }
}

static void ui_scenes_name_done(void)
{
    unsigned len = PX_SCENE_NAME - 1u;
    while (len && sc.name[len - 1u] == ' ') len--;
    sc.name[len] = 0;
    ui_scene_name(sc.source, sc.name);
    sc.editing = 0;
}

static void ui_scenes_push(void)
{
    if (!sc.editing) {
        if (sc.row != SC_ENABLE && !ui_scene_start) return;
        sc.editing = 1;
        switch (sc.row) {
        case SC_COUNT: sc.value = ui_scene_count; break;
        case SC_ENABLE: sc.value = !ui_scene_start; break;
        case SC_ACTIVE: sc.value = ui_scene; break;
        case SC_NAME: {
            const char *name = ui_scene_names[ui_scene];
            unsigned i = 0;
            for (; i < PX_SCENE_NAME - 1u && name[i]; i++) sc.name[i] = name[i];
            for (; i < PX_SCENE_NAME - 1u; i++) sc.name[i] = ' ';
            sc.cursor = 0; sc.source = ui_scene;
            break;
        }
        case SC_COPY: sc.value = (ui_scene + 1u) % ui_scene_count; break;
        case SC_DEFAULT: sc.value = ui_scene_start - 1u; break;
        case SC_SWITCHES: sc.value = !ui_scene_mode; break;
        }
        return;
    }
    if (sc.row == SC_NAME) {
        if (sc.cursor == PX_SCENE_NAME - 2u) ui_scenes_name_done();
        else sc.cursor++;
        return;
    }
    if ((sc.row == SC_ACTIVE || sc.row == SC_DEFAULT || sc.row == SC_COPY) && sc.value >= ui_scene_count) {
        sc.editing = 0;
        return;
    }
    switch (sc.row) {
    case SC_COUNT: ui_scene_set_count(sc.value); break;
    case SC_ENABLE: ui_scene_enable(sc.value); break;
    case SC_ACTIVE: ui_scene_select(sc.value); break;
    case SC_COPY: ui_scene_copy(sc.value); break;
    case SC_DEFAULT: ui_scene_default(sc.value); break;
    case SC_SWITCHES: ui_scene_switches(sc.value); break;
    }
    sc.editing = 0;
}

static struct { uint8_t row, editing, action; } uf;
static const uint8_t UI_GA_OPTIONS[] = {
    UI_GA_NEXT, UI_GA_PREV, UI_GA_TUNER, UI_GA_MODE, UI_GA_NONE, 12u, PX_VALVE_ACTION,
    PX_B_GATE, PX_B_BST, PX_B_COMP, PX_B_PITCH, PX_B_SYN, PX_B_FILTER, PX_B_DRIVE, PX_B_SFX, PX_B_EQ, PX_B_MOD,
    UI_GA_DEFAULT
};

static const char *ui_ga_name(uint8_t action, unsigned row)
{
    if (action < PX_NBLK) return px_block_label(action);
    switch (action) {
    case PX_VALVE_ACTION: return "VALVE";
    case 12u: return "BYPASS";
    case UI_GA_NEXT: return "NEXT PATCH";
    case UI_GA_PREV: return "PREV PATCH";
    case UI_GA_TUNER: return "TUNER";
    case UI_GA_MODE: return "SWITCH MODE";
    case UI_GA_DEFAULT: return row & 1u ? "OFF" : "NEXT (DEFAULT)";
    default: return "OFF";
    }
}

static void ui_foot_open(void)
{
    memset(&uf, 0, sizeof uf);
    ui_mode = M_FOOTSWITCH;
}

static void ui_foot_draw(void)
{
    static uint32_t shown;
    static unsigned shown_edit;
    uint32_t gestures = (uint32_t)ui_gs[0] | (uint32_t)ui_gs[1] << 8 |
                        (uint32_t)ui_gs[2] << 16 | (uint32_t)ui_gs[3] << 24;
    unsigned edit = uf.row | uf.editing << 2 | uf.action << 3;
    if (uc.screen != 5 || uc.full) {
        uc.screen = 5;
        uc.full = 0;
        shown_edit = ~0u;
        lcd_rect(0, 0, 240, 240, UI_BG);
        ft_box(0, 4, 240, "FOOTSWITCHES", &FT_MD, BLK, UI_ACC, 1);
        ft_box(0, 184, 240, "DOUBLE TAP: STOMP / SCENE", &FT_SM, UI_DIM, UI_BG, 1);
        lcd_rect(0, F_Y, 240, 240u - F_Y, UI_PANEL);
    }
    if (shown == gestures && shown_edit == edit) return;
    shown = gestures;
    shown_edit = edit;
    static const char *const labels[] = {"LEFT DOUBLE", "LEFT HOLD", "RIGHT DOUBLE", "RIGHT HOLD"};
    for (unsigned row = 0; row < 4; row++) {
        int editing = row == uf.row && uf.editing;
        uint16_t bg = editing ? UI_ACC : row == uf.row ? C_CARD : UI_BG;
        uint16_t fg = editing ? BLK : UI_TXT;
        unsigned y = 40u + row * 32u;
        lcd_rect(0, y, 240, 30, bg);
        ft_box(8, y + 9u, 108, labels[row], &FT_SM, fg, bg, 0);
        ft_box(116, y + 9u, 116, ui_ga_name(editing ? uf.action : ui_gs[row], row), &FT_SM, fg, bg, 2);
    }
    ft_box(0, F_Y + 3u, 240, uf.editing ? "PUSH: APPLY  HOME: CANCEL" : "PUSH: EDIT  HOLD: SAVE", &FT_SM, UI_DIM, UI_PANEL, 1);
}

static void ui_foot_turn(int delta)
{
    if (!uf.editing) {
        uf.row = (uint8_t)((uf.row + (delta > 0 ? 1u : 3u)) % 4u);
        return;
    }
    /* A hold has no factory action. Show one OFF choice for it. */
    unsigned count = sizeof UI_GA_OPTIONS - (uf.row & 1u);
    unsigned i = 0;
    while (i < count && UI_GA_OPTIONS[i] != uf.action) i++;
    if (i == count) i = 0;
    uf.action = UI_GA_OPTIONS[(i + (delta > 0 ? 1u : count - 1u)) % count];
}

static void ui_render(void)
{
    if (ui_mode == M_TUNER || ui_mode == M_DIAG) return;   /* (the main loop draws them every 100 ms: tuner_draw, diag_draw) */
    if (ui_mode == M_SAVE) { save_draw(); return; }
    if (ui_mode == M_MIDI) { midi_draw(); return; }
    if (ui_mode == M_LIST) { list_draw(); return; }
    if (ui_mode == M_PATCH) { ui_patch_draw(); return; }
    if (ui_mode == M_FOOTSWITCH) { ui_foot_draw(); return; }
    if (ui_mode == M_SCENES) {
        if (!ui_scene_start && sc.row != SC_ENABLE) sc.row = sc.editing = 0;
        ui_scenes_draw();
        return;
    }
    if (ui_mode == M_VALVE) { ui_valve_draw(); return; }
    if (ui_mode == M_GLOBAL) { global_draw(); return; }
    int scr = UI_PAGE ? 1 : 0;
    if (scr != uc.screen) { uc.screen = scr; uc.full = 1; }
    int f = uc.full;
    if (f) {                                                     /* page change: background drawn once */
        if (scr == 0) {
            lcd_rect(0, 0, 240, S_H, UI_PANEL);
            lcd_rect(0, S_H, 240, P_NUM_Y - S_H, UI_BG);
            lcd_rect(0, P_NUM_Y, 6, 45, UI_BG); lcd_rect(90, P_NUM_Y, 4, 45, UI_BG);
            lcd_rect(94, P_NUM_Y, 142, 4, UI_BG); lcd_rect(94, P_NUM_Y + 27u, 142, 2, UI_BG); lcd_rect(94, P_NUM_Y + 44u, 142, 1, UI_BG);
            lcd_rect(236, P_NUM_Y, 4, 45, UI_BG);
            lcd_rect(0, P_NUM_Y + 45u, 240, P_NAME_Y - P_NUM_Y - 45u, UI_BG);
            lcd_rect(0, P_NAME_Y + 32u, 240, T_Y0 - 2u - P_NAME_Y - 32u, UI_BG);
            lcd_rect(16, P_NAME_Y + 36u, 208, 1, C_LINE);
            lcd_rect(0, T_Y0 - 2u, 2, 2u * T_DY + 2u, UI_BG); lcd_rect(236, T_Y0 - 2u, 4, 2u * T_DY + 2u, UI_BG);
            lcd_rect(0, T_Y0 + T_H + 2u, 240, T_DY - T_H - 4u, UI_BG);     /* between the two rows of tiles */
            lcd_rect(0, T_Y0 + T_DY + T_H + 2u, 240, P_INFO_Y - (T_Y0 + T_DY + T_H + 2u), UI_BG);
            lcd_rect(0, P_INFO_Y + 23u, 240, F_Y - P_INFO_Y - 23u, UI_BG);
        } else {
            lcd_rect(0, E_BAND, 240, 4, UI_BG);
            lcd_rect(0, E_BAND + 4u, 4, F_Y - E_BAND - 4u, UI_BG); lcd_rect(236, E_BAND + 4u, 4, F_Y - E_BAND - 4u, UI_BG);
        }
        lcd_rect(0, F_Y, 240, 3, UI_PANEL); lcd_rect(0, F_Y + 18u, 240, 240u - F_Y - 18u, UI_PANEL);
        if (scr) { lcd_rect(ST_X - 2u, F_Y + 3u, 2, 15, UI_PANEL); lcd_rect(ST_X + ST_W, F_Y + 3u, 240u - ST_X - ST_W, 15, UI_PANEL); }
        uc.full = 0;
    }
    if (scr == 0) {
        draw_status(f);
        draw_play_top(f);
        draw_tiles(f);
        draw_info(f);
    } else draw_edit(f);
    draw_hint(f);
    if (f) { char s[12]; for (int i = 0; i < 12; i++) s[i] = uc.status[i]; uc.full = 1; ui_status(s, uc.status_kind); uc.full = 0; }
}

/* ---- actions ---- */
static void ui_enter_block(uint32_t b)
{
    if (ui_blk == b && UI_PAGE) PRESET.on[b] ^= 1u;   /* 2nd press on the same button: on/off */
    ui_blk = b; ui_mode = M_BLOCK; ui_item = 0;
}
static uint8_t mv_orig[PX_NBLK];            /* the order before the move (HOME puts it back) */
static void ui_move_start(void)
{
    ui_order_fix();
    for (int i = 0; i < PX_NBLK; i++) mv_orig[i] = PRESET.order[i];
    ui_mode = M_MOVE;
}
static void ui_move_drop(void) { ui_mode = M_CHAIN; }
static void ui_move_cancel(void) { for (int i = 0; i < PX_NBLK; i++) PRESET.order[i] = mv_orig[i]; ui_mode = M_CHAIN; }
static void ui_knob(int dd, int fast)
{
    if (ui_mode == M_CHAIN) {                          /* along the chain, in the preset's order */
        ui_order_fix();
        ui_blk = PRESET.order[(ui_pos_of(ui_blk) + PX_NBLK + dd) % PX_NBLK];
    } else if (ui_mode == M_MOVE) {                    /* the grabbed block swaps with its neighbour */
        int i = ui_pos_of(ui_blk), j = i + (dd > 0 ? 1 : -1);
        if (j >= 0 && j < PX_NBLK) { uint8_t t = PRESET.order[i]; PRESET.order[i] = PRESET.order[j]; PRESET.order[j] = t; }
    } else if (ui_mode == M_BLOCK) {                   /* v42: in the order drawn: ON (item 1) at the top, MODEL, the settings */
        int n = ui_nitems(), p = ui_item < 2u ? 1 - (int)ui_item : (int)ui_item;
        p = (p + n + dd) % n;
        ui_item = (uint32_t)(p < 2 ? 1 - p : p);
    } else if (ui_mode == M_EDIT) {
        if (ui_item == 0u) {
            int nt = px_ntypes((int)ui_blk);
            int type = PRESET.type[ui_blk];
            do { type = (type + nt + dd) % nt; } while (!px_type_name((int)ui_blk, type)[0]);
            if (PRESET.type[ui_blk] != (uint8_t)type) px_type_defaults((int)ui_blk, type, PRESET.p[ui_blk]);   /* v76: a new type starts at its own settings */
            PRESET.type[ui_blk] = (uint8_t)type;
        } else if (ui_item >= 2u) {
            int k = (int)ui_item - 2, t = PRESET.type[ui_blk], ln = ui_list_n((int)ui_blk, t, k);
            if (ln) {                                  /* one filled item a detent, at any speed; it stops at the ends */
                char nm[12];
                for (int i = ui_list_of((int)ui_blk, PRESET.p[ui_blk][k]) + dd; i >= 0 && i < ln; i += dd)
                    if (ui_list_name((int)ui_blk, i, nm)) { PRESET.p[ui_blk][k] = (uint8_t)ui_list_val((int)ui_blk, i); break; }
                return;
            }
            int v = PRESET.p[ui_blk][k] + dd * (fast ? 5 : 1);
            if (v < 0) v = 0;
            if (v > 100) v = 100;
            PRESET.p[ui_blk][k] = (uint8_t)v;
        }
    }
}
static void ui_push(void)
{
    if (ui_mode == M_PATCH) { ui_scenes_open(); return; }
    if (ui_mode == M_VALVE) { PRESET.valve_on ^= 1u; return; }
    if (ui_mode == M_MOVE) { ui_move_drop(); return; }
    if (ui_mode == M_CHAIN) { ui_mode = M_BLOCK; ui_item = 0; }
    else if (ui_mode == M_BLOCK) {
        if (ui_item == 1u) PRESET.on[ui_blk] ^= 1u;
        else ui_mode = M_EDIT;
    } else ui_mode = M_BLOCK;
}
static void ui_home(void) { if (ui_mode == M_MOVE) ui_move_cancel(); ui_mode = M_CHAIN; ui_item = 0; }

/* ===================================================== save page ======== */
/* hold PUSH: SAVE. KNOB picks the slot (01..52, then "FACTORY": this slot back to its factory preset), PUSH saves,
 * HOME cancels. Saving to another slot copies the sound there and moves to it. */
#define SV_FACTORY 52u
static uint32_t sv_dest, sv_shown = ~0u;
static void save_open(void)
{
    ui_mode = M_SAVE; sv_dest = cur_preset; sv_shown = ~0u;
    lcd_rect(0, 0, 240, 240, UI_BG);
    lcd_rect(0, 0, 240, 4, UI_ACC); lcd_rect(0, 27, 240, 3, UI_ACC); lcd_rect(0, 4, 8, 23, UI_ACC);
    ft_box(8, 4, 232, "SAVE PRESET", &FT_MD, BLK, UI_ACC, 0);
    ft_box(0, 40, 240, PRESET.name, &FT_MD, UI_TXT, UI_BG, 1);
    lcd_rect(20, 70, 200, 1, C_LINE);
    lcd_rect(0, F_Y, 240, 240u - F_Y, UI_PANEL);
}
static void save_draw(void)
{
    if (sv_shown == sv_dest) return;
    sv_shown = sv_dest;
    char b[20];
    int restore = sv_dest == SV_FACTORY, can = !restore || st_saved(cur_preset);   /* (v42: nothing to restore: PUSH does nothing) */
    ft_box(0, F_Y + 3u, 240, !can ? "KNOB: SLOT   HOME: NO" : restore ? "PUSH: RESTORE   HOME: NO" : "KNOB: SLOT  PUSH: SAVE  HOME: NO", &FT_SM, UI_DIM, UI_PANEL, 1);
    /* v42: the pedal cannot rename: a copy keeps the name (the web editor renames) */
    ft_box(0, 186, 240, restore || sv_dest == cur_preset ? "" : "NAME STAYS: RENAME IN THE EDITOR", &FT_SM, UI_DIM, UI_BG, 1);
    if (restore) {
        ft_box(0, 82, 240, "", &FT_XL, UI_ACC, UI_BG, 1);
        ft_box(0, 132, 240, "RESTORE FACTORY", &FT_MD, UI_TXT, UI_BG, 1);
        b[0] = 'S'; b[1] = 'L'; b[2] = 'O'; b[3] = 'T'; b[4] = ' ';
        b[5] = (char)('0' + (cur_preset + 1u) / 10u); b[6] = (char)('0' + (cur_preset + 1u) % 10u); b[7] = 0;
        ft_box(0, 160, 240, can ? b : "ALREADY THE FACTORY SOUND", &FT_SM, UI_DIM, UI_BG, 1);
        return;
    }
    px_preset_t d;
    st_get(sv_dest, &d);
    b[0] = (char)('0' + (sv_dest + 1u) / 10u); b[1] = (char)('0' + (sv_dest + 1u) % 10u); b[2] = 0;
    ft_box(0, 82, 240, b, &FT_XL, UI_ACC, UI_BG, 1);
    ft_box(0, 132, 240, sv_dest == cur_preset ? "THIS SLOT" : "REPLACES", &FT_MD, sv_dest == cur_preset ? UI_TXT : UI_DIM, UI_BG, 1);
    ft_box(0, 160, 240, sv_dest == cur_preset ? "" : d.name, &FT_SM, UI_TXT, UI_BG, 1);
}
static void save_close(void)
{
    ui_mode = M_CHAIN; ui_item = 0;
    lcd_rect(0, 0, 240, 240, UI_BG);
    uc.screen = -1;
    ui_invalidate();
}
static void save_knob(int dd)
{
    sv_dest = (sv_dest + SV_FACTORY + 1u + (uint32_t)(dd > 0 ? 1 : SV_FACTORY)) % (SV_FACTORY + 1u);
}
static void save_confirm(void)
{
    int rc;
    if (sv_dest == SV_FACTORY && !st_saved(cur_preset)) return;
    ft_box(0, 186, 240, "SAVING...", &FT_MD, UI_ACC, UI_BG, 1);
    if (sv_dest == SV_FACTORY) { rc = st_reset(cur_preset); }
    else { rc = ui_save_patch(sv_dest); if (!rc) cur_preset = sv_dest; }
    st_gen++;
    if (!rc) load_preset(cur_preset);
    {
        char b[16] = "ERROR -";
        if (rc) { b[7] = (char)('0' + (uint32_t)(-rc) % 10u); b[8] = 0; }
        ft_box(0, 186, 240, rc ? b : "SAVED", &FT_MD, rc ? RED : GRN, UI_BG, 1);
    }
    for (int i = 0; i < 7; i++) { fm1_wdt_feed(); fm1_delay_ms(100); }
    save_close();
}
/* ===================================================== MIDI page ======== */
/* hold FX: the MIDI settings (docs/MIDI.md). KNOB changes the selected row, PUSH moves to the next row and, after the
 * last one, leaves; HOME leaves. The settings are saved (a flash write, as SAVE) only if something changed.
 * v42: a fourth row, USB AUDIO (docs/USB-AUDIO.md): the row shows mi_ua, and the setting (px_ua_on) follows only on
 * leaving, because a change takes the pedal off USB for a second. */
#if OP_UAUDIO
enum { MI_CHAN, MI_SEND, MI_UAUDIO, MI_REAMP, MI_RIN, MI_ROUT, MI_ROWS };   /* (v99: CLOCK > DELAY removed; v110: the reamp rows) */
#else
enum { MI_CHAN, MI_SEND, MI_ROWS };
#endif
static uint32_t mi_row, mi_shown_hash = ~0u;
static uint8_t mi_orig, mi_ua, mi_ra_in, mi_ra_out;
static void midi_persist(void);                 /* openpocket.c: writes the settings to the store */
static void midi_open(void)
{
    ui_mode = M_MIDI; mi_row = 0; mi_shown_hash = ~0u; mi_orig = px_midi_cfg_pack(&mid_cfg); mi_ua = px_ua_on;
#if OP_UAUDIO
    mi_ra_in = px_ra_in; mi_ra_out = px_ra_out;
#endif
    lcd_rect(0, 0, 240, 240, UI_BG);
    lcd_rect(0, 0, 240, 4, UI_ACC); lcd_rect(0, 27, 240, 3, UI_ACC); lcd_rect(0, 4, 8, 23, UI_ACC);
    ft_box(8, 4, 232, "MIDI", &FT_MD, BLK, UI_ACC, 0);
    lcd_rect(0, F_Y, 240, 240u - F_Y, UI_PANEL);
    ft_box(0, F_Y + 3u, 240, "KNOB: SET   PUSH: NEXT   HOME: OK", &FT_SM, UI_DIM, UI_PANEL, 1);
}
static void midi_draw(void)
{
    uint32_t h = mi_row | (uint32_t)px_midi_cfg_pack(&mid_cfg) << 4 | (uint32_t)mid_usb_up << 12 |
                 (uint32_t)mid_last[0] << 13 | (uint32_t)mid_last[1] << 16 | (uint32_t)mid_last[2] << 23 | (uint32_t)mi_ua << 31;
    h ^= (uint32_t)mid_c1_off * 0x27D4EB2Fu;
#if OP_UAUDIO
    h ^= ((uint32_t)px_ra_in | (uint32_t)px_ra_out << 6 | (uint32_t)ua_reamp << 12 | (uint32_t)px_ua_on << 13) * 0x9E3779B1u;
#endif
    if (h == mi_shown_hash) return;
    mi_shown_hash = h;
#if OP_UAUDIO
    static const char *const NAME[MI_ROWS] = {"CHANNEL", "SEND", "USB AUDIO", "REAMP", "REAMP IN", "REAMP OUT"};
#else
    static const char *const NAME[MI_ROWS] = {"CHANNEL", "SEND"};
#endif
    char v[MI_ROWS][8];
    if (mid_cfg.chan) { v[0][0] = (char)(mid_cfg.chan >= 10 ? '0' + mid_cfg.chan / 10 : ' '); v[0][1] = (char)('0' + mid_cfg.chan % 10); v[0][2] = 0; }
    else { v[0][0] = 'O'; v[0][1] = 'M'; v[0][2] = 'N'; v[0][3] = 'I'; v[0][4] = 0; }
    v[1][0] = 0;
    b_str(v[1], mid_cfg.send ? "ON" : "OFF");
#if OP_UAUDIO
    v[MI_UAUDIO][0] = 0;
    b_str(v[MI_UAUDIO], mi_ua ? "ON" : "OFF");
    v[MI_REAMP][0] = 0;
    b_str(v[MI_REAMP], ua_reamp ? "ON" : px_ua_on ? "OFF" : "NO USB");   /* (v110: reamp is live and never stored; it needs USB audio on) */
    for (uint32_t q = 0; q < 2u; q++) {
        const int db = (int)(q ? px_ra_out : px_ra_in) - (int)PX_RA_ZERO;   /* 1 dB steps, 0 dB at PX_RA_ZERO */
        char *s = v[MI_RIN + q];
        s[0] = 0;
        if (db) { s[0] = db < 0 ? '-' : '+'; s[1] = 0; b_num(s, (uint32_t)(db < 0 ? -db : db)); }
        else b_num(s, 0u);
        b_str(s, " DB");
    }
#endif
    const uint32_t pitch = MI_ROWS > 3u ? 22u : 30u;   /* (v110: six rows of 22 px; four of 30 before) */
    for (uint32_t r = 0; r < MI_ROWS; r++) {
        uint32_t y = (MI_ROWS > 3u ? 33u : 36u) + r * pitch;
        uint16_t bg = r == mi_row ? C_CARD : UI_BG;
        lcd_rect(0, y, 240, MI_ROWS > 3u ? 22u : 24u, bg);
        ft_box(8, y + (MI_ROWS > 3u ? 4u : 6u), 130, NAME[r], &FT_SM, r == mi_row ? UI_TXT : UI_DIM, bg, 0);
        ft_box(140, y + (MI_ROWS > 3u ? 1u : 2u), 92, v[r], &FT_MD, r == mi_row ? UI_ACC : UI_TXT, bg, 2);
    }
    const uint32_t yb = MI_ROWS > 3u ? 166u : 162u;
    ft_box(0, yb, 240, mid_usb_up ? "USB: HOST CONNECTED" : "USB: NO HOST", &FT_SM, mid_usb_up ? GRN : UI_DIM, UI_BG, 1);
    char l[24]; l[0] = 0;
    if (mid_last[0] == PXM_PC) { b_str(l, "LAST: PC "); b_num(l, mid_last[1] + 1u); }
    else if (mid_last[0] == PXM_CC) { b_str(l, "LAST: CC "); b_num(l, mid_last[1]); b_str(l, " = "); b_num(l, mid_last[2]); }
    else b_str(l, "LAST: NONE");
    ft_box(0, yb + (MI_ROWS > 3u ? 18u : 24u), 240, l, &FT_SM, UI_TXT, UI_BG, 1);
    /* v41: the second core retired (one core left until a power cycle: presets that need both go to BYP), and why */
    char c[32]; c[0] = 0;
    if (mid_c1_off) {
        static const char *const WHY[] = {"", "MISREAD", "LATE", "UNTIL POWER-OFF", "FAULT", "SILENT"};
        b_str(c, "CORE 2 OFF: "); b_str(c, mid_c1_off <= 5u ? WHY[mid_c1_off] : "?");
    }
    ft_box(0, yb + (MI_ROWS > 3u ? 37u : 42u), 240, c, &FT_SM, RED, UI_BG, 1);
}
static void midi_close(void)
{
    ui_mode = M_CHAIN; ui_item = 0;
    #if OP_UAUDIO
    const int ra_changed = mi_ra_in != px_ra_in || mi_ra_out != px_ra_out;
#else
    const int ra_changed = 0;
#endif
    if (px_midi_cfg_pack(&mid_cfg) != mi_orig || mi_ua != px_ua_on || ra_changed) { px_ua_on = mi_ua; midi_persist(); }
#if OP_UAUDIO
    if (!px_ua_on) ua_reamp = 0;                  /* (reamp needs USB audio) */
#endif
    lcd_rect(0, 0, 240, 240, UI_BG);
    uc.screen = -1;
    ui_invalidate();
}
static void midi_knob(int dd)
{
    if (mi_row == MI_CHAN) mid_cfg.chan = (uint8_t)((mid_cfg.chan + 17u + (uint32_t)(dd > 0 ? 1 : 16)) % 17u);
    else if (mi_row == MI_SEND) mid_cfg.send ^= 1u;
#if OP_UAUDIO
    else if (mi_row == MI_REAMP) { if (px_ua_on) ua_reamp ^= 1u; }          /* v110: live, never stored; only with USB audio on */
    else if (mi_row == MI_RIN || mi_row == MI_ROUT) {
        uint8_t *q = mi_row == MI_RIN ? &px_ra_in : &px_ra_out;
        if (dd > 0 && *q < PX_RA_MAX) (*q)++; else if (dd < 0 && *q > 0u) (*q)--;
    }
#endif
    else mi_ua ^= 1u;
}
static void midi_push(void) { if (++mi_row >= MI_ROWS) midi_close(); }

/* v42: one unsaved edit survives a preset change by foot or from the list: stepping away keeps it, coming back to its slot
 * gives it back (still EDITED). An edit elsewhere takes its place; it is dropped if its slot was saved over meanwhile. */
static px_preset_t ui_kept;
static px_scene_record ui_kept_scenes;
static uint8_t ui_kept_active, ui_kept_fs, ui_kept_gs[4];
static uint32_t ui_kept_slot = ~0u, ui_kept_sum;     /* (the sum of what the slot held when the edit was kept) */
static uint32_t ui_sum(const px_preset_t *p)
{
    const uint8_t *b = (const uint8_t *)p;
    uint32_t h = 2166136261u;
    for (uint32_t i = 0; i < sizeof *p; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}
static void ui_goto(uint32_t n)
{
    if (ui_dirty()) {
        ui_scene_pack(&ui_kept, &ui_kept_scenes);
        ui_kept_active = ui_scene;
        ui_kept_fs = ui_fs;
        memcpy(ui_kept_gs, ui_gs, sizeof ui_gs);
        ui_kept_slot = cur_preset;
        ui_kept_sum = ui_sum(&ui_ref);
    }
    cur_preset = n;
    load_preset(n);
    if (ui_kept_slot == n) {
        if (ui_sum(&PRESET) == ui_kept_sum) {
            PRESET = ui_kept;
            ui_scene_load(&ui_kept_scenes);
            ui_scene_select(ui_kept_active);
            ui_fs = ui_kept_fs;
            memcpy(ui_gs, ui_kept_gs, sizeof ui_gs);
        }
        ui_kept_slot = ~0u;
    }
}
static int ui_stepped;                 /* the last footswitch's step (+1, -1; 0: none): both footswitches take it back */
static void ui_preset_step(int dd)
{
    int n = px_preset_count();
    ui_goto((uint32_t)(((int)cur_preset + n + dd) % n));
    ui_stepped = dd;
    if (UI_PAGE || ui_mode == M_LIST || ui_mode == M_VALVE) { ui_mode = M_CHAIN; ui_item = 0; }
}
/* the FX button's blocks (the FX light follows them: px_lights.h) */
/* v70: FX is INPUT / TONE / UTILITY: the gate, the compressor, the special effects and the EQ; v75: and PRE / BOOST (BST) */
#define UI_NFX 5
static const uint8_t UI_FXB[UI_NFX] = {PX_B_GATE, PX_B_BST, PX_B_COMP, PX_B_SFX, PX_B_EQ};
static int ui_is_fx(uint32_t b) { for (int i = 0; i < UI_NFX; i++) if (UI_FXB[i] == b) return 1; return 0; }
static void ui_fx_cycle(void)          /* FX: the next of its blocks along the preset's chain, as the tiles read (v42), else the first */
{
    if (ui_mode == M_VALVE && ui_item == 1u) { ui_mode = M_PATCH; ui_item = 0; return; }
    if (ui_mode == M_PATCH) { ui_mode = M_CHAIN; ui_blk = PX_NBLK; }
    if (ui_mode == M_VALVE && ui_item == 0u) { ui_item = 1; return; }
    ui_order_fix();
    int from = ui_mode != M_VALVE && ui_is_fx(ui_blk) ? ui_pos_of(ui_blk) + 1 : 0;
    for (int i = from; i < PX_NBLK; i++) {
        uint32_t b = PRESET.order[i];
        if (ui_is_fx(b)) { ui_blk = b; ui_mode = M_BLOCK; ui_item = 0; return; }
    }
    ui_mode = M_VALVE; ui_item = 0;
}


/* ===================================================== preset list ======== */
/* v42: HOME on PLAY: the knob browses the presets by name without loading them, PUSH loads the one in the middle, HOME goes
 * back. The playing preset's number is amber. */
#define LS_Y0  38u
#define LS_ROW 36u
static uint32_t ls_at, ls_shown = ~0u;
static void list_open(void)
{
    ui_mode = M_LIST; ls_at = cur_preset; ls_shown = ~0u;
    lcd_rect(0, 0, 240, 240, UI_BG);
    lcd_rect(0, 0, 240, 4, UI_ACC); lcd_rect(0, 27, 240, 3, UI_ACC); lcd_rect(0, 4, 8, 23, UI_ACC);
    ft_box(8, 4, 232, "PRESETS", &FT_MD, BLK, UI_ACC, 0);
    lcd_rect(0, F_Y, 240, 240u - F_Y, UI_PANEL);
    ft_box(0, F_Y + 3u, 240, "PUSH: LOAD   FX: VOLUME", &FT_SM, UI_DIM, UI_PANEL, 1);
    uc.screen = -1;
}
static void list_draw(void)
{
    uint32_t key = ls_at | cur_preset << 8 | st_gen << 16;
    if (key == ls_shown) return;
    ls_shown = key;
    int n = px_preset_count();
    for (uint32_t r = 0; r < 5u; r++) {
        uint32_t k = (uint32_t)(((int)ls_at + n + (int)r - 2) % n), y = LS_Y0 + r * LS_ROW;
        int sel = r == 2u;
        uint16_t bg = sel ? C_CARD : UI_BG;
        px_preset_t q;
        char b[4];
        st_get(k, &q);
        b[0] = (char)('0' + (k + 1u) / 10u); b[1] = (char)('0' + (k + 1u) % 10u); b[2] = 0;
        ui_rbox(4, y, 232, LS_ROW - 2u, 5, bg, UI_BG);
        if (sel) lcd_rect(4, y + 10u, 3, 14, UI_ACC);
        ft_box(12, y + 5u, 40, b, &FT_MD, k == cur_preset ? UI_ACC : sel ? UI_TXT : UI_DIM, bg, 0);
        ft_box(52, y + 5u, 135, q.name, &FT_MD, sel ? WHT : UI_DIM, bg, 0);
        char vol[12] = ""; int db = ((int)q.patch_volume - 50) * 3;
        if (db) b_str(vol, db < 0 ? "-" : "+");
        unsigned v = (unsigned)(db < 0 ? -db : db); b_num(vol, v / 10);
        if (v % 10) { b_str(vol, "."); b_num(vol, v % 10); }
        ft_box(186, y + 9u, 44, vol, &FT_SM, UI_DIM, bg, 2);
    }
}
static void list_knob(int dd) { int n = px_preset_count(); ls_at = (uint32_t)(((int)ls_at + n + dd) % n); }
static void list_close(void) { ui_mode = M_CHAIN; ui_item = 0; uc.screen = -1; ui_invalidate(); }
static void list_load(void) { if (ls_at != cur_preset) ui_goto(ls_at); list_close(); }

/* ===================================================== tuner ======== */
/* v42: the tuner only; the readings for a photo are on the diagnostics page, HOME held on past the tuner */
static const char *NOTE_N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static int tn_last_note = -2, tn_last_x = -1, tn_last_c = 1000, tn_last_dir = 2;
/* v75: the reference A of the tuner, 415 .. 466 Hz (the PARA knob on the tuner page, one hertz a detent); ui_tn_dirty: it changed, for the main loop to keep;
 * ui_tn_fresh: the page was just opened, for the main loop to start its smoothing again */
static float ui_tn_ref = 440.0f;
static uint8_t ui_tn_dirty, ui_tn_fresh, tn_in_tune;
static int tn_last_ok = -1;
static int ui_tn_c;                                    /* v75: the reading for the lights (px_lights.h): the cents off, and whether there is a note */
static uint8_t ui_tn_have;
static void tuner_ref_text(void)
{
    char b[12] = "A = "; num3(b + 4, (uint32_t)(ui_tn_ref + 0.5f));
    ft_box(148, 8, 88, b, &FT_SM, BLK, GRN, 2);
}
static void tuner_ref_turn(int dd)
{
    float r = ui_tn_ref + (float)dd;
    if (r < 415.0f) r = 415.0f;
    if (r > 466.0f) r = 466.0f;
    if (r == ui_tn_ref) return;
    ui_tn_ref = r; ui_tn_dirty = 1; tuner_ref_text();
    tn_last_note = -2; tn_last_c = 1000; tn_last_ok = -1;     /* the note is read again against the new A */
}
#define TN_BAR_Y 172u
static void tuner_open(void)
{
    ui_mode = M_TUNER;
    a_tmute = 1;                                              /* v36: silent while tuning */
    lcd_rect(0, 0, 240, 240, UI_BG);
    lcd_rect(0, 0, 240, 30, GRN);
    ft_box(8, 4, 140, "TUNER", &FT_MD, BLK, GRN, 0);
    tuner_ref_text();
    ui_rbox(18, TN_BAR_Y - 2u, 204, 14, 5, C_BAR, UI_BG);
    lcd_rect(110, TN_BAR_Y - 2u, 20, 14, ui_dark(GRN));
    lcd_rect(119, TN_BAR_Y - 10u, 2, 30, UI_TXT);
    ft_box(10, TN_BAR_Y + 18u, 40, "-50", &FT_SM, UI_DIM, UI_BG, 1);
    ft_box(100, TN_BAR_Y + 18u, 40, "0", &FT_SM, UI_DIM, UI_BG, 1);
    ft_box(190, TN_BAR_Y + 18u, 40, "+50", &FT_SM, UI_DIM, UI_BG, 1);
    lcd_rect(0, F_Y, 240, 240u - F_Y, UI_PANEL);
    ft_box(0, F_Y + 3u, 240, "KNOB: A REF   HOLD HOME: GLOBAL", &FT_SM, UI_DIM, UI_PANEL, 1);
    tn_last_note = -2; tn_last_x = -1; tn_last_c = 1000; tn_last_dir = 2; tn_in_tune = 0; tn_last_ok = -1; ui_tn_fresh = 1;
}
static void tuner_close(void) { ui_tn_have = 0; a_tmute = 0; ui_mode = M_CHAIN; lcd_rect(0, 0, 240, 240, UI_BG); uc.screen = -1; ui_invalidate(); }
static void tuner_draw(float hz)       /* hz <= 0: no note */
{
    int note = -1, c = 0; float cents = 0.0f;
    if (hz > 20.0f) {
        float st = 12.0f * logf(hz / ui_tn_ref) * 1.44269504f;   /* semitones from the reference A */
        int r = (int)(st + (st >= 0 ? 0.5f : -0.5f));
        cents = (st - (float)r) * 100.0f;
        note = ((r % 12) + 12 + 9) % 12;                      /* A = 9 */
        c = (int)(cents + (cents >= 0 ? 0.5f : -0.5f));
    }
    ui_tn_have = note >= 0; ui_tn_c = c;                      /* (the lights') */
    if (note < 0) tn_in_tune = 0;                             /* in tune from 4 cents, until 7 (v75: it does not flicker at the edge) */
    else if (c > -4 && c < 4) tn_in_tune = 1;
    else if (c < -7 || c > 7) tn_in_tune = 0;
    int ok = note >= 0 && tn_in_tune;
    if (note != tn_last_note || (note >= 0 && ok != tn_last_ok)) {
        ft_box(56, 60, 128, note < 0 ? "-" : NOTE_N[note], &FT_LG, note < 0 ? UI_DIM : (ok ? GRN : UI_TXT), UI_BG, 1);
        tn_last_note = note; tn_last_ok = ok;
    }
    int dir = note < 0 || ok ? 0 : c < 0 ? -1 : 1;           /* which way to turn: an arrow toward in tune, on the side the note is */
    if (dir != tn_last_dir) {
        ft_box(10, 76, 46, dir < 0 ? ">>" : "", &FT_MD, UI_ACC, UI_BG, 1);
        ft_box(184, 76, 46, dir > 0 ? "<<" : "", &FT_MD, UI_ACC, UI_BG, 1);
        tn_last_dir = dir;
    }
    if (c != tn_last_c || note < 0) {
        char b[8] = "";
        if (note >= 0) { int a = c < 0 ? -c : c; b[0] = (char)(c < 0 ? '-' : '+'); num3(b + 1, (uint32_t)a); }
        int i = 0; while (b[i]) i++;
        if (note >= 0) { b[i++] = ' '; b[i++] = 'c'; b[i++] = 't'; b[i] = 0; }
        ft_box(60, 128, 120, b, &FT_MD, ok ? GRN : UI_TXT, UI_BG, 1);
        tn_last_c = note < 0 ? 1000 : c;
    }
    int x = -1;
    if (note >= 0) { x = 120 + c * 2; if (x < 22) x = 22; if (x > 216) x = 216; }
    if (x != tn_last_x) {                                     /* needle: erase the old one, draw the new one */
        if (tn_last_x >= 0) {
            uint16_t under = (tn_last_x >= 108 && tn_last_x <= 132) ? ui_dark(GRN) : C_BAR;
            lcd_rect((uint32_t)tn_last_x - 3u, TN_BAR_Y - 2u, 7, 14, under);
            if (tn_last_x >= 107 && tn_last_x <= 133) { lcd_rect(110, TN_BAR_Y - 2u, 20, 14, ui_dark(GRN)); }
            lcd_rect(119, TN_BAR_Y - 10u, 2, 30, UI_TXT);
        }
        if (x >= 0) lcd_rect((uint32_t)x - 3u, TN_BAR_Y - 2u, 7, 14, (x >= 110 && x <= 130) ? GRN : UI_ACC);
        tn_last_x = x;
    }
}

/* ===================================================== diagnostics ======== */
/* v42 (on the tuner page before): what a bug report needs a photo of, as pictures with every figure written beside them.
 * HOME held on past the tuner; the knob turns the page (1: the DSP, 2: input and power); any control leaves. The sound
 * plays. Colours: green, amber above UI_LOAD_HIGH, red when a block ran late or the effects are bypassed. */
#define DG_X   8u
#define DG_W   228u
#define DG_BLK 4                       /* the blocks shown in "CPU PER BLOCK": the costliest, the first one highlighted */
static uint32_t dg_page, dg_hash[4], dg_clip_seen, dg_clip_hold;
static uint16_t dg_col(uint32_t pct, int bad) { return bad ? RED : pct > UI_LOAD_HIGH ? UI_ACC : GRN; }
static uint32_t dg_w(uint32_t v, uint32_t full, uint32_t w) { return v >= full ? w : v * w / full; }
/* a bar of w px for v of full, and a white tick at tick (0: none) with 2 px above and below it */
static void dg_bar(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t v, uint32_t full, uint16_t col, uint32_t tick)
{
    uint32_t f = dg_w(v, full, w);
    lcd_rect(x, y - 2u, w, 2, UI_BG); lcd_rect(x, y + h, w, 2, UI_BG);
    if (f) lcd_rect(x, y, f, h, col);
    if (f < w) lcd_rect(x + f, y, w - f, h, C_BAR);
    if (tick) { uint32_t t = dg_w(tick, full, w); lcd_rect(x + (t ? t - 1u : 0u), y - 2u, 2, h + 4u, WHT); }
}
static void dg_chip(uint32_t x, uint32_t y, uint32_t w, const char *s, uint16_t col)   /* a counter: its text on a dark chip */
{
    ui_rbox(x, y, w, 18, 4, C_CARD, UI_BG);
    ft_box(x + 3u, y + 2u, w - 6u, s, &FT_SM, col, C_CARD, 1);
}
static int dg_top(uint8_t *idx, int n)  /* the costliest blocks (a_pf), most first: how many */
{
    uint8_t used[PX_NBLK] = {0};
    int c = 0;
    for (; c < n; c++) {
        int best = -1;
        for (int k = 0; k < PX_NBLK; k++) if (!used[k] && a_pf[k] && (best < 0 || a_pf[k] > a_pf[best])) best = k;
        if (best < 0) break;
        used[best] = 1; idx[c] = (uint8_t)best;
    }
    return c;
}
static void dg_pct(char *b, const char *label, uint32_t v) { b[0] = 0; b_str(b, label); b_num(b, v > 999u ? 999u : v); b_str(b, "%"); }
static int dg_changed(int k, uint32_t h) { if (h == dg_hash[k]) return 0; dg_hash[k] = h; return 1; }
static uint32_t dg_mix(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }
static void diag_dsp(void)             /* page 1: the load against the guard, each core, the counters, the CPU per block */
{
    static const char *const CORES[3] = {"C0", "C1", "2C"};
    uint32_t late = (uint32_t)bat_raw[2], clip = (uint32_t)bat_raw[3], pk = (uint32_t)bat_raw[4];
    int bad = ui_dg.late || ui_dg.bypass;
    uint16_t c = dg_col(ui_dg.load, bad);
    char b[32];
    uint32_t h = 2166136261u;
    h = dg_mix(h, ui_dg.load); h = dg_mix(h, ui_dg.peak); h = dg_mix(h, ui_dg.cores); h = dg_mix(h, ui_dg.guard); h = dg_mix(h, (uint32_t)bad);
    if (dg_changed(0, h)) {
        dg_pct(b, "DSP ", ui_dg.load);
        ft_box(DG_X, 34, 120, b, &FT_MD, c, UI_BG, 0);
        dg_pct(b, "PEAK ", ui_dg.peak);
        ft_box(128, 38, 104, b, &FT_SM, UI_TXT, UI_BG, 2);
        dg_bar(10, 60, 220, 6, ui_dg.load, 100, c, ui_dg.guard);
        b[0] = 0; b_str(b, "CORES "); b_str(b, CORES[ui_dg.cores < 3u ? ui_dg.cores : 0u]);
        ft_box(DG_X, 70, 80, b, &FT_SM, UI_TXT, UI_BG, 0);
        dg_pct(b, "GUARD ", ui_dg.guard);
        ft_box(152, 70, 80, b, &FT_SM, UI_DIM, UI_BG, 2);
    }
    h = 2166136261u;
    for (int k = 0; k < 2; k++) h = dg_mix(h, ui_dg.cl[k]);
    h = dg_mix(h, ui_dg.split); h = dg_mix(h, ui_dg.guard);
    if (dg_changed(1, h)) {
        for (uint32_t k = 0; k < 2u; k++) {                  /* each core (with the layer split; else "--") */
            uint32_t y = 88u + k * 16u;
            b[0] = 0; b_str(b, k ? "CPU1 " : "CPU0 ");
            if (ui_dg.split) { b_num(b, ui_dg.cl[k]); b_str(b, "%"); } else b_str(b, "--");
            ft_box(DG_X, y, 78, b, &FT_SM, ui_dg.split ? UI_TXT : UI_DIM, UI_BG, 0);
            dg_bar(88, y + 5u, 144, 6, ui_dg.split ? ui_dg.cl[k] : 0u, 100, dg_col(ui_dg.cl[k], 0), ui_dg.guard);
        }
    }
    h = dg_mix(dg_mix(dg_mix(dg_mix(2166136261u, late), clip), pk), ui_dg.bypass);
    if (dg_changed(2, h)) {                                /* the counters since boot, red (or amber) once not zero */
        dg_pct(b, "PK ", pk);                              /* (the highest block load since boot) */
        ft_box(88, 70, 64, b, &FT_SM, dg_col(pk, pk >= 100u), UI_BG, 1);
        b[0] = 0; b_str(b, "LATE "); b_num(b, late > 9999u ? 9999u : late); dg_chip(2, 122, 76, b, late ? RED : GRN);
        b[0] = 0; b_str(b, "CLIP "); b_num(b, clip > 9999u ? 9999u : clip); dg_chip(79, 122, 76, b, clip ? UI_ACC : GRN);
        dg_chip(156, 122, 82, ui_dg.bypass ? "BYPASS ON" : "BYPASS OFF", ui_dg.bypass ? RED : GRN);
    }
    uint8_t top[DG_BLK];
    int n = dg_top(top, DG_BLK);
    h = 2166136261u;
    for (int i = 0; i < n; i++) h = dg_mix(dg_mix(h, top[i]), a_pf[top[i]]);
    if (dg_changed(3, dg_mix(h, (uint32_t)n))) {
        ft_box(DG_X, 143, 140, "CPU PER BLOCK %", &FT_SM, UI_DIM, UI_BG, 0);
        for (int i = 0; i < DG_BLK; i++) {                   /* sorted, the heaviest in amber */
            uint32_t y = 160u + (uint32_t)i * 15u;
            if (i >= n) { lcd_rect(0, y, 240, 15, UI_BG); continue; }
            const char *l = px_block_label(top[i]);
            ft_box(DG_X, y, 42, l, &FT_SM, i ? UI_TXT : WHT, UI_BG, 0);
            dg_bar(52, y + 5u, 148, 5, a_pf[top[i]], 100, i ? UI_DIM : UI_ACC, 0);
            b[0] = 0; b_num(b, a_pf[top[i]]);
            ft_box(202, y, 34, b, &FT_SM, i ? UI_TXT : UI_ACC, UI_BG, 2);
        }
    }
}
#define DG_DB_MIN 90                    /* the input meters: -90 dB to full scale; the last 3 dB are the clip zone */
static int r_str(char *b, int32_t v) { if (v < 0) { b[0] = '-'; b[1] = '-'; return 2; } char t[8]; t[0] = 0; b_num(t, (uint32_t)v); int i = 0; while (t[i]) { b[i] = t[i]; i++; } return i; }
static void diag_power(void)           /* page 2: the input levels, the output's soft clip, the battery, the raw readings */
{
    char b[40];
    int lv[2] = {a_level_db(0), a_level_db(1)};
    uint32_t clip = (uint32_t)bat_raw[3];
    if (clip != dg_clip_seen) { dg_clip_seen = clip; dg_clip_hold = 20u; }   /* lit for 20 draws (2 s) after a clip */
    else if (dg_clip_hold) dg_clip_hold--;
    uint32_t h = dg_mix(dg_mix(2166136261u, (uint32_t)lv[0]), (uint32_t)lv[1]);
    if (dg_changed(0, h)) {
        for (int ch = 0; ch < 2; ch++) {                     /* "L -62 DB" and a meter: green, amber above -18, red above -6 */
            uint32_t y = 54u + (uint32_t)ch * 18u;
            int v = lv[ch] < -DG_DB_MIN ? -DG_DB_MIN : lv[ch] > 0 ? 0 : lv[ch];
            b[0] = 0; b_str(b, ch ? "R " : "L ");
            if (lv[ch] <= -199) b_str(b, "---"); else { if (lv[ch] < 0) b_str(b, "-"); b_num(b, (uint32_t)(lv[ch] < 0 ? -lv[ch] : lv[ch])); }
            b_str(b, " DB");
            ft_box(DG_X, y, 74, b, &FT_SM, UI_TXT, UI_BG, 0);
            uint32_t w = 150u, zone = w * 3u / DG_DB_MIN, f = dg_w((uint32_t)(v + DG_DB_MIN), DG_DB_MIN, w);
            lcd_rect(82, y + 2u, w, 2, UI_BG); lcd_rect(82, y + 12u, w, 2, UI_BG);
            if (f) lcd_rect(82, y + 4u, f, 8, v > -6 ? RED : v > -18 ? UI_ACC : GRN);
            if (f < w - zone) lcd_rect(82 + f, y + 4u, w - zone - f, 8, C_BAR);
            if (f < w) { uint32_t s = f > w - zone ? f : w - zone; lcd_rect(82 + s, y + 4u, w - s, 8, ui_dark(RED)); }   /* the clip zone */
        }
    }
    h = dg_mix(dg_mix(2166136261u, clip), dg_clip_hold ? 1u : 0u);
    if (dg_changed(1, h)) {                                  /* the output: a marker lit while it reaches the soft clipper */
        lcd_rect(DG_X, 112, 14, 14, dg_clip_hold ? RED : C_BAR);
        b[0] = 0; b_str(b, "SOFT CLIP: "); b_num(b, clip); b_str(b, " BLOCKS");
        ft_box(28, 111, 204, b, &FT_SM, dg_clip_hold ? RED : UI_TXT, UI_BG, 0);
    }
    int usb = bat_usb_mv > 4300, pct = bat_pct >= 0 ? bat_pct : bat_mv ? bat_percent(bat_mv) : -1;
    h = dg_mix(dg_mix(dg_mix(2166136261u, (uint32_t)bat_mv), (uint32_t)usb), (uint32_t)pct);
    if (dg_changed(2, h)) {                                  /* the battery: a cell, its volts, its percent (or USB) */
        uint16_t c = usb ? GRN : pct <= 15 ? RED : pct <= 30 ? UI_ACC : GRN;
        uint32_t f = pct < 0 ? 0u : (uint32_t)pct * 40u / 100u;
        lcd_rect(DG_X, 156, 46, 22, UI_TXT); lcd_rect(DG_X + 2u, 158, 42, 18, UI_BG); lcd_rect(DG_X + 46u, 162, 3, 10, UI_TXT);
        if (f) lcd_rect(DG_X + 3u, 159, f, 16, c);
        if (f < 40u) lcd_rect(DG_X + 3u + f, 159, 40u - f, 16, UI_BG);
        b[0] = 0;
        if (bat_mv) { b_num(b, (uint32_t)bat_mv / 1000u); b_str(b, "."); b_num(b, (uint32_t)bat_mv / 100u % 10u); b_num(b, (uint32_t)bat_mv / 10u % 10u); b_str(b, " V"); }
        else b_str(b, "-- V");
        ft_box(62, 156, 96, b, &FT_MD, UI_TXT, UI_BG, 0);
        b[0] = 0;
        if (usb) b_str(b, "USB"); else if (pct >= 0) { b_num(b, (uint32_t)pct); b_str(b, "%"); } else b_str(b, "--");
        ft_box(158, 160, 74, b, &FT_SM, c, UI_BG, 2);
    }
    h = dg_mix(dg_mix(2166136261u, (uint32_t)bat_raw[0]), (uint32_t)bat_raw[1]);
    if (dg_changed(3, h)) {                                  /* the battery's raw reading (PC9) and the status bit beside it */
        int i = 0; b[0] = 0; b_str(b, "RAW  C9 "); while (b[i]) i++;
        i += r_str(b + i, bat_raw[0]); b[i] = 0; b_str(b, "  CH "); while (b[i]) i++; i += r_str(b + i, bat_raw[1]); b[i] = 0;
        ft_box(DG_X, 190, DG_W, b, &FT_SM, UI_DIM, UI_BG, 0);
    }
}
static int dg_footer;
static void diag_frame(void)           /* the page's fixed parts */
{
    lcd_rect(0, 0, 240, 240, UI_BG);
    lcd_rect(0, 0, 240, 30, UI_DIM);
    ft_box(8, 4, 150, "DIAGNOSTICS", &FT_MD, BLK, UI_DIM, 0);
    {
        char b[16]; b[0] = 0;
        b_str(b, dg_page ? "2/2" : "1/2");
#ifdef OP_VERSION
        b_str(b, "  " OP_VERSION);
#endif
        ft_box(158, 8, 78, b, &FT_SM, BLK, UI_DIM, 2);
    }
    if (dg_page) {
        ft_box(DG_X, 36, DG_W, "INPUT (DB BELOW FULL SCALE)", &FT_SM, UI_DIM, UI_BG, 0);
        ft_box(DG_X, 94, DG_W, "OUTPUT", &FT_SM, UI_DIM, UI_BG, 0);
        ft_box(DG_X, 138, DG_W, "BATTERY", &FT_SM, UI_DIM, UI_BG, 0);
    }
    lcd_rect(0, F_Y, 240, 240u - F_Y, UI_PANEL);
    for (int k = 0; k < 4; k++) dg_hash[k] = ~0u;
    dg_footer = -1;
}
static void diag_open(void)
{
    ui_mode = M_DIAG;
    a_tmute = 0;                                              /* (the sound plays: the figures are of it) */
    dg_page = 0;
    dg_clip_seen = (uint32_t)bat_raw[3]; dg_clip_hold = 0;   /* (the marker lights for a clip from now on) */
    diag_frame();
}
static void diag_turn(void) { dg_page ^= 1u; diag_frame(); }
static void diag_close(void) { ui_mode = M_CHAIN; ui_item = 0; lcd_rect(0, 0, 240, 240, UI_BG); uc.screen = -1; ui_invalidate(); }
static void diag_draw(void)
{
    if (dg_page) diag_power(); else diag_dsp();
    int can_restore = ui_shed != 0;
    if (dg_footer != can_restore) {
        dg_footer = can_restore;
        ft_box(0, F_Y + 3u, 240, can_restore ? "PUSH: RESTORE   HOME: BACK" : "KNOB: PAGE   HOME: BACK",
               &FT_SM, can_restore ? UI_ACC : UI_DIM, UI_PANEL, 1);
    }
}

/* ===================================================== controls ======== */
/* What each control does on each page, in one place: the main loop (openpocket.c) and the simulator (tests/edsim.c) give
 * ui_buttons the debounced buttons and ui_turn the knob; the simulator's named gestures call ui_action. */
enum { UB_FSUP, UB_FSDN, UB_PUSH, UB_HOME, UB_FX, UB_MOD, UB_AMP, UB_CAB, UB_DLY, UB_REV, UB_N };   /* a button: bit 1 << UB_x */
enum { UA_SAVE = UB_N, UA_MOVE, UA_TUNER, UA_MIDI, UA_FEET, UA_STOMP };   /* the gestures (a button's plain press is its UB_x) */
#define UI_HOLD_PUSH 800u              /* hold PUSH: SAVE */
#define UI_HOLD_HOME 700u              /* hold HOME: the tuner; release and hold again for GLOBAL */
#define UI_HOLD_FX   800u              /* hold FX: MIDI */
#define UI_CLICK2    350u              /* PUSH again within this, after a click opened a block from PLAY: MOVE that block */
#define UI_FEET      150u              /* the other footswitch within this: both, the tuner */
#define UI_HOLD_FS   700u              /* v75: a footswitch held this long: its hold gesture */
#define UI_DTAP      320u              /* v75: a footswitch pressed again within this: its double tap */
static struct {
    uint32_t held, t[UB_N], clk_t, fs_t;
    uint8_t fired[UB_N], clk, clk_blk;
    int8_t fs, fs_dir;                 /* the last footswitch pressed (-1: none) and the step it made */
    uint8_t fs_set;                    /* v48: a button assigned the held footswitch (its toggle taken back once) */
    int8_t fs_b;                       /* v48: that footswitch */
    uint32_t gt[2];                    /* v75: the last plain press of each footswitch (the double tap's first), 0: none */
    uint8_t gt_slot[2], gt_mode[2];    /* a double tap belongs to one patch and mode */
    uint8_t gs[4];                     /* v75: the gestures of the preset that was playing at the press (a PATCH-mode press changes the preset) */
    uint8_t sc_tap, sc_press;          /* v100: SCENE mode: the scene before a double tap's first press, and before this press */
} ug = {.fs = -1, .fs_b = -1};
/* ---- v48: STOMP mode. ui_fs (the edit buffer's assignment, beside PRESET): low 4 bits the left footswitch (UB_FSDN),
 * high 4 the right one (UB_FSUP); 0..9 a block (v75; 0..8 before), UI_FS_BYP BYPASS, anything else nothing (px_store.h keeps it per slot) */
static int ui_fs_idx(int b) { return b == UB_FSUP ? 1 : 0; }
static void ui_fs_put(int i, uint32_t t)
{
    if (ui_fs_get(i) != t) ui_whammy_down &= (uint8_t)~(1u << i);
    ui_fs = (uint8_t)((ui_fs & ~(15u << (4 * i))) | ((t & 15u) << (4 * i)));
}
static void ui_fs_toggle(int i)        /* a footswitch in STOMP mode: what it is assigned, on / off */
{
    uint32_t t = ui_fs_get(i);
    if (t < PX_NBLK) PRESET.on[t] ^= 1u;
    else if (t == PX_VALVE_ACTION) PRESET.valve_on ^= 1u;
    else if (t == UI_FS_BYP) ui_byp ^= 1u;
    else if (t == UI_FS_WHAMMY && ui_whammy_enabled() && !ui_byp
             && (ug.held & (1u << (i ? UB_FSUP : UB_FSDN)))) ui_whammy_down |= 1u << i;
    ui_stepped = t != UI_FS_NONE && t != UI_FS_WHAMMY;           /* (both footswitches take a toggle back, as they take a step back) */
}
static void ui_stomp_toggle(void)
{
    if (ui_scene_mode) ui_scene_mode = 0;
    else if (ui_stomp && ui_scene_start) { ui_stomp = 0; ui_scene_mode = 1; }
    else ui_stomp ^= 1u;
    if (!ui_stomp) ui_byp = ui_whammy_down = 0;     /* PATCH mode never leaves the sound bypassed */
}
/* holding footswitch i, a block button or FX assigns it (FX steps through every block, BYPASS, WHAMMY and nothing) */
static void ui_fs_assign(int i, int b)
{
    static const uint8_t BLK_OF[5] = {PX_B_MOD, PX_B_SYN, PX_B_PITCH, PX_B_DRIVE, PX_B_FILTER};   /* MOD AMP CAB DLY REV (v99: DLY is DRIVE, REV FILTER) */
    uint32_t t;
    if (b == UB_FX) {
        /* v70: every block; special assignments are after the block list. */
        static const uint8_t STEP[] = {PX_VALVE_ACTION, PX_B_GATE, PX_B_BST, PX_B_COMP, PX_B_PITCH, PX_B_SYN, PX_B_FILTER, PX_B_DRIVE, PX_B_SFX,
                                       PX_B_EQ, PX_B_MOD, UI_FS_BYP, UI_FS_WHAMMY, UI_FS_NONE};
        uint32_t cur = ui_fs_get(i); int k = 0;
        for (unsigned q = 0; q < sizeof STEP; q++) if (STEP[q] == cur) { k = (int)q + 1; break; }
        t = STEP[(unsigned)k % sizeof STEP];
    } else t = BLK_OF[b - UB_MOD];
    ui_fs_put(i, t);
}
static void ui_action(int a)
{
    static const uint8_t BLK_OF[5] = {PX_B_MOD, PX_B_SYN, PX_B_PITCH, PX_B_DRIVE, PX_B_FILTER};
    switch (ui_mode) {
    case M_SAVE: if (a == UB_PUSH) save_confirm(); else if (a == UB_HOME) save_close(); return;
    case M_MIDI: if (a == UB_PUSH) midi_push(); else if (a == UB_HOME) midi_close(); return;
    case M_TUNER: if (a == UA_TUNER) global_open(); else tuner_close(); return;
    case M_SCENES:
        if (a == UB_PUSH) ui_scenes_push();
        else if (a == UB_HOME) {
            if (sc.editing) sc.editing = 0;
            else { ui_mode = M_PATCH; ui_item = 0; }
        } else if (a == UB_FX && sc.editing && sc.row == SC_NAME) ui_scenes_name_done();
        else if (a == UA_SAVE && !sc.editing) save_open();
        return;
    case M_FOOTSWITCH:
        if (a == UB_PUSH) {
            if (uf.editing) ui_gs[uf.row] = uf.action;
            else {
                uf.action = ui_gs[uf.row];
                if (!ui_ga_valid(uf.action) && !(uf.action == UI_GA_DEFAULT && !(uf.row & 1u))) uf.action = UI_GA_NONE;
            }
            uf.editing ^= 1u;
        } else if (a == UB_HOME) {
            if (uf.editing) uf.editing = 0;
            else ui_mode = M_PATCH;
        } else if (a == UB_FX && !uf.editing) {
            ui_mode = M_PATCH;
            ui_fx_cycle();
        } else if (a == UA_SAVE && !uf.editing) save_open();
        return;
    case M_GLOBAL: if (a == UB_PUSH) global_push(); else if (a == UB_HOME) global_back(); return;
    case M_DIAG:
        if (a == UB_PUSH && ui_shed) ui_restore_shed();
        else if (a != UA_TUNER) diag_close();
        return;
    case M_MOVE: if (a == UB_PUSH) ui_move_drop(); else if (a == UB_HOME) ui_move_cancel(); return;
    }
    switch (a) {
    case UB_FSUP: if (ui_scene_mode) ui_scene_select((ui_scene + 1u) % ui_scene_count); else if (ui_stomp) ui_fs_toggle(1); else ui_preset_step(+1); break;
    case UB_FSDN: if (ui_scene_mode) ui_scene_select((ui_scene + ui_scene_count - 1u) % ui_scene_count); else if (ui_stomp) ui_fs_toggle(0); else ui_preset_step(-1); break;
    case UA_STOMP: ui_stomp_toggle(); break;
    case UB_PUSH: if (ui_mode == M_LIST) list_load(); else ui_push(); break;
    case UB_HOME: if (ui_mode == M_CHAIN) list_open(); else if (ui_mode == M_LIST) list_close(); else ui_home(); break;
    case UB_FX:
        if (ui_mode == M_LIST) { list_load(); ui_mode = M_PATCH; ui_item = 0; }
        else if (ui_mode == M_PATCH) ui_foot_open();
        else ui_fx_cycle();
        break;
    case UA_SAVE: save_open(); break;
    case UA_MOVE: if (ui_mode == M_CHAIN) ui_move_start(); break;
    case UA_TUNER: case UA_FEET: tuner_open(); break;
    case UA_MIDI: midi_open(); break;
    default: ui_enter_block(BLK_OF[a - UB_MOD]);
    }
}
/* v75: a footswitch gesture's action */
static void ui_gesture(uint8_t a)
{
    if (!ui_ga_valid(a)) return;
    if (a < PX_NBLK) PRESET.on[a] ^= 1u;
    else if (a == PX_VALVE_ACTION) PRESET.valve_on ^= 1u;
    else if (a == 12u) ui_byp ^= 1u;
    else if (a == UI_GA_TUNER) ui_action(UA_TUNER);
    else if (a == UI_GA_NEXT) ui_preset_step(+1);
    else if (a == UI_GA_PREV) ui_preset_step(-1);
    else ui_stomp_toggle();
}
static void ui_turn(int dd, int fast)  /* the PARA knob, one detent (fast: turned quickly) */
{
    ug.clk = 0;
    if (ui_mode == M_SAVE) save_knob(dd);
    else if (ui_mode == M_MIDI) midi_knob(dd);
    else if (ui_mode == M_LIST) list_knob(dd);
    else if (ui_mode == M_DIAG) diag_turn();
    else if (ui_mode == M_TUNER) tuner_ref_turn(dd);              /* v75: the reference A */
    else if (ui_mode == M_GLOBAL) global_turn(dd, fast);
    else if (ui_mode == M_SCENES) ui_scenes_turn(dd, fast);
    else if (ui_mode == M_FOOTSWITCH) ui_foot_turn(dd);
    else if (ui_mode == M_PATCH) {
        int v = (int)PRESET.patch_volume + dd * (fast ? 5 : 1);
        PRESET.patch_volume = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
    }
    else if (ui_mode == M_VALVE) {
        uint8_t *knob = ui_item ? &PRESET.valve_level : &PRESET.valve_drive;
        const int max = ui_item ? (int)PX_VALVE_LEVEL_MAX : 100;
        const int value = (int)*knob + dd * (fast ? 5 : 1);
        *knob = (uint8_t)(value < 0 ? 0 : value > max ? max : value);
    }
    else ui_knob(dd, fast);
}
static void ui_press(int b, uint32_t now)   /* a button's plain press: at its press, PUSH HOME FX at a short release */
{
    if (ui_mode == M_GLOBAL || ui_mode == M_SCENES || ui_mode == M_FOOTSWITCH) { ui_action(b); return; }
    if (b == UB_FSUP || b == UB_FSDN) {        /* v42: both footswitches = the tuner. The first acts at once, as always; the
                                                * other one soon after, while the first is still down, takes its step back
                                                * and opens the tuner */
        ug.clk = 0;
        if (ui_scene_mode) {                   /* v100: the scene changes at once; a hold or a double tap takes it back (ui_buttons) */
            const int i = ui_fs_idx(b);
            if (!(ug.fs == b && ug.gt[i] && now - ug.gt[i] < UI_DTAP &&
                  ug.gt_slot[i] == cur_preset && ug.gt_mode[i] == ui_fs_mode())) ug.sc_tap = (uint8_t)ui_scene;
            ug.sc_press = (uint8_t)ui_scene;
            ug.fs = ug.fs_b = (int8_t)b; ug.fs_t = now; ug.fs_set = 0; ug.fs_dir = 0;
            ui_action(b);
            return;
        }
        if (ug.fs >= 0 && ug.fs != b && (ug.held >> ug.fs & 1u) && now - ug.fs_t < UI_FEET) {
            int d = ug.fs_dir;
            ui_whammy_down = 0;
            ug.fs = -1;
            if (ui_stomp) { if (d) ui_fs_toggle(ui_fs_idx(ug.fs_b)); ui_action(UA_FEET); }   /* v48: the toggle back */
            else if (d) { ui_preset_step(-d); ui_action(UA_FEET); }
            return;
        }
        ug.fs = (int8_t)b; ug.fs_b = (int8_t)b; ug.fs_t = now; ui_stepped = 0; ug.fs_set = 0;
        ui_action(b);
        ug.fs_dir = (int8_t)ui_stepped;
        return;
    }
    if (ui_stomp && (b == UB_FX || (b >= UB_MOD && b <= UB_REV)) && ug.fs_b >= 0 && (ug.held >> ug.fs_b & 1u)) {
        /* v48: a footswitch held in STOMP mode, a block button: assign it (its own toggle at the press taken back) */
        int i = ui_fs_idx(ug.fs_b);
        if (!ug.fs_set) {
            if (ug.fs_dir) ui_fs_toggle(i);
            ug.fs_set = 1;
            ug.fs = -1;
            ug.gt[i] = 0;
        }
        ui_fs_assign(i, b);
        return;
    }
    if (b == UB_PUSH) {                        /* v42: a click on PLAY opens the block at once; a 2nd one soon after: MOVE it */
        if (ug.clk && ui_mode == M_BLOCK && ui_item == 0u && ui_blk == ug.clk_blk) {
            ug.clk = 0;
            ui_mode = M_CHAIN;
            ui_action(UA_MOVE);
            return;
        }
        int chain = ui_mode == M_CHAIN;
        ui_action(UB_PUSH);
        ug.clk = (uint8_t)(chain && ui_mode == M_BLOCK); ug.clk_t = now; ug.clk_blk = (uint8_t)ui_blk;
        return;
    }
    ug.clk = 0;
    ui_action(b);
}
static void ui_buttons(uint32_t now, uint32_t held)   /* every pass: which buttons are down (debounced), bit 1 << UB_x */
{
    uint32_t dn = held & ~ug.held, up = ug.held & ~held;
    ug.held = held;
    if (ug.clk && now - ug.clk_t >= UI_CLICK2) ug.clk = 0;
    const uint32_t restore = (1u << UB_FX) | (1u << UB_PUSH);
    if (ui_mode == M_CHAIN && ui_shed && (held & restore) == restore && (dn & restore) &&
        ((dn & (1u << UB_FX)) || !ug.fired[UB_FX]) && ((dn & (1u << UB_PUSH)) || !ug.fired[UB_PUSH])) {
        ui_restore_shed();
        ug.fired[UB_FX] = ug.fired[UB_PUSH] = 1;
        ug.clk = 0;
        dn &= ~restore;
    }
    for (int b = 0; b < UB_N; b++) {
        int timed = b == UB_PUSH || b == UB_HOME || b == UB_FX || b == UB_CAB;   /* (these have a hold: they act at the release) */
        uint32_t hold = b == UB_PUSH ? UI_HOLD_PUSH : b == UB_HOME ? UI_HOLD_HOME : b == UB_CAB ? UI_HOLD_CAB : UI_HOLD_FX;
        const int fsw = b == UB_FSUP || b == UB_FSDN;
        const int momentary = fsw && ui_stomp && ui_fs_get(ui_fs_idx(b)) == UI_FS_WHAMMY;
        if (fsw && (up >> b & 1u)) ui_whammy_down &= (uint8_t)~(1u << ui_fs_idx(b));
        if (dn >> b & 1u) {
            const uint8_t tap_slot = (uint8_t)cur_preset, tap_mode = ui_fs_mode();
            if (momentary) ug.gt[ui_fs_idx(b)] = 0;
            ug.t[b] = now; ug.fired[b] = (uint8_t)momentary;
            if (fsw) memcpy(ug.gs, ui_gs, 4);
            if (!timed) ui_press(b, now);
            if (fsw && !momentary && ui_mode != M_TUNER && ui_mode != M_DIAG && ui_mode != M_GLOBAL && ui_mode != M_SCENES && ui_mode != M_FOOTSWITCH) {
                const int i = ui_fs_idx(b);
                if (ug.fs != b) { ug.gt[0] = ug.gt[1] = 0; }             /* (both footswitches: the tuner; no tap of either counts) */
                else if (tap_mode && ug.gt_mode[i] == tap_mode && ug.gt_slot[i] == tap_slot &&
                         ug.gt[i] && now - ug.gt[i] < UI_DTAP && ui_ga_valid(ui_ga_resolve(2u * i, ug.gs[2 * i]))) {
                    ug.gt[i] = 0;
                    ug.fired[b] = 1;
                    ug.fs = -1;
                    if (ui_scene_mode) ui_scene_select(ug.sc_tap);   /* v100: back to the scene before the first tap */
                    ui_gesture(ui_ga_resolve(2u * i, ug.gs[2 * i]));
                }
                else {
                    ug.gt[i] = tap_mode ? now : 0;
                    ug.gt_slot[i] = tap_slot;
                    ug.gt_mode[i] = tap_mode;
                }
            }
        }
        else if (timed && (held >> b & 1u) && !ug.fired[b] && now - ug.t[b] >= hold) {
            ug.fired[b] = 1; ug.clk = 0;
            ui_action(b == UB_PUSH ? UA_SAVE : b == UB_HOME ? UA_TUNER : b == UB_CAB ? UA_STOMP : UA_MIDI);
        }
        else if (fsw && !momentary && (held >> b & 1u) && !ug.fired[b] && ug.fs == b && !ug.fs_set && ui_mode != M_TUNER && ui_mode != M_DIAG && ui_mode != M_GLOBAL && ui_mode != M_SCENES && ui_mode != M_FOOTSWITCH &&
                 ui_ga_valid(ug.gs[2 * ui_fs_idx(b) + 1]) && now - ug.t[b] >= UI_HOLD_FS) {   /* v75: a hold: the press's own step is taken back, then the action */
            const int i = ui_fs_idx(b);
            ug.fired[b] = 1; ug.gt[i] = 0;
            if (ui_scene_mode) ui_scene_select(ug.sc_press);   /* v100: the press's scene step taken back */
            else if (ug.fs_dir) { if (ui_stomp) ui_fs_toggle(i); else ui_preset_step(-ug.fs_dir); }
            ug.fs = -1;
            ui_gesture(ug.gs[2 * i + 1]);
        }
        if ((up >> b & 1u) && timed && !ug.fired[b]) ui_press(b, now);
    }
    if (ui_byp || ui_mode == M_TUNER || !ui_whammy_enabled()) ui_whammy_down = 0;
}
