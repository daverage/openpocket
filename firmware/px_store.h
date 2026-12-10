/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket — the user's presets in flash.
 *
 * 52 slots of 112 bytes (px_preset_t, 94 B, + a "saved" mark), kept in RAM (st_slot) and written as one whole copy
 * on each save, alternately to copy A [0xF0000, 0xF2000) and copy B [0xF2000, 0xF4000), each two 4 KiB sectors:
 *   sector 0: header (16 B) + slots 0..33        sector 1: slots 34..51
 * Format 8 stores patch volume at slot byte 102, outside the gate controls.
 * Format 9 also covers the scene extension in the CRC. Each extension has two
 * sectors and is verified before the main header is published.
 * This transition build rewrites current format-7 presets once using the same
 * atomic save protocol. Older/unknown stores are retained and made read-only.
 * The header goes last, with a sequence number and a CRC16 of every slot: at boot the valid copy with the highest
 * sequence wins, so a power cut during a save leaves the previous copy. Bytes 0xF00..0xF7F of each sector stay
 * erased: the update loader treats a valid record there as an update record (loader/ldr_core.c).
 * The update loader writes only the app area [0x4000, 0xA3000): presets survive firmware updates.
 * During a write the audio is muted (the output buffers are zeros), the audio IRQ held and the second core idle
 * (its loop runs from RAM): the flash cannot be read through XIP while it is being written.
 */
#pragma once

#define ST_A       0xF0000u
#define ST_B       0xF2000u
#define ST_NSLOT   52u
#define ST_SLOT    112u
#define ST_S0N     34u                          /* slots in sector 0: 16 + 34 * 112 = 0xEF0 < 0xF00 */
#define ST_VER     11u                       /* v99: the DRIVE / FILTER layout, with scenes */
#define ST_BASE_VER 10u                      /* v99: the DRIVE / FILTER layout, no scenes */
typedef char st_size_check[(sizeof(px_preset_t) < ST_SLOT && ST_NSLOT == 52u) ? 1 : -1];
#define ST_MAGIC   0x5350504Fu                  /* "OPPS" */
#define ST_MARK    0x5Au                        /* slot holds a saved preset (else: the factory one) */
#ifndef ST_IRQ_OFF
#define ST_IRQ_OFF() __asm__ volatile("cli" ::: "memory")
#endif

/* pad[0]: the MIDI settings (px_midi.h, px_midi_cfg_pack); 0 = the defaults, which is what every earlier save wrote.
 * pad[1] (v42): bit 0 = USB AUDIO on (px_midi.h, px_ua_on); the other bits 0. 0 = off, as every earlier save wrote.
 * pad[2] (v48): bit 0 = STOMP mode (firmware/ui.h); 0 = PATCH mode, as every earlier save wrote.
 * v48: each slot's last byte (ST_SLOT - 1, after the preset and its mark) holds the footswitches' assignment in
 * STOMP mode (firmware/ui.h, ui_fs): low 4 bits the left footswitch, high 4 the right; 0..9 a block (v75; 0..8 before), 12 BYPASS,
 * 13 momentary Whammy, 15 nothing. Earlier saves left it 0xFF (erased): nothing assigned. The format is unchanged.
 * v100: slot byte ST_MODE_OFF holds the footswitch mode the preset was saved in (0 PATCH, 1 STOMP, 2 SCENE); earlier
 * saves, and presets put by the editor, left it 0xFF: loading them keeps the mode the pedal is in. The format is unchanged. */
typedef struct { uint32_t magic, seq; uint16_t crc; uint8_t ver, nslot, last, pad[3]; } st_hdr_t;   /* 16 B */
static uint8_t st_slot[ST_NSLOT][ST_SLOT] __attribute__((aligned(4)));
/* Two extension sectors per preset copy, above autosave and below the old preset store. */
#include "px_scene.h"
#define ST_SCENE_A 0xE8000u
#define ST_SCENE_B 0xEA000u
#define ST_SCENE_HALF (ST_NSLOT / 2u)
typedef char st_scene_fit[ST_SCENE_HALF * sizeof(px_scene_record) <= 0xF00u ? 1 : -1];
static px_scene_record st_scene[ST_NSLOT];

static void st_scene_of(uint32_t k, px_scene_record *scene)
{
    memset(scene, 0, sizeof *scene);
    if (k < ST_NSLOT && px_scene_start_valid(st_scene[k].start)) {
        *scene = st_scene[k];
    }
}

static uint32_t st_scene_off(uint32_t base, uint32_t slot)
{
    return (base == ST_A ? ST_SCENE_A : ST_SCENE_B) +
           (slot / ST_SCENE_HALF) * 0x1000u + (slot % ST_SCENE_HALF) * sizeof(px_scene_record);
}

static uint32_t st_seq, st_cur;                 /* sequence of the copy in use, its base (0: none yet) */
static uint8_t st_booting;
static uint8_t st_ok;                           /* the store can be written (the flash is the expected part) */
static uint8_t st_last;                         /* the slot to start on (the last one saved) */
static uint8_t st_midi;                         /* the MIDI settings byte (header pad[0]) */
static uint8_t st_usb;                          /* the USB settings byte (header pad[1]) */
static uint8_t st_ui;                           /* v48: the pedal settings byte (header pad[2]): bit 0 STOMP */

/* v75: the global settings (px_global_t, and the tuner's reference A): 16 bytes in sector 0's spare gap after its slots (0xEF0 .. 0xEFF, which no format
 * has used: erased, so an older store reads as "the defaults"), written with every copy, so they travel with the presets and a power cut keeps
 * the old or the new. Not in the header's CRC (which covers the slots); the block has its own check byte.
 *   [0] 'G'  [1] 1 (version)  [2] tuner A: 0 = 440, else 414 + n Hz  [3] input high-pass Hz / 5  [4..8] output EQ, half-dB steps, 24 flat  [9] limiter  [10] tails
 *   [11] v107 the leveller (px_global_t.lvl: 0 off, 1..13; was reserved, zero: off)  [12] lights (0xFF: 0)  [13] v110 reamp in, [14] reamp out (1 dB steps from -24 dB, 24 = 0 dB; 0xFF: 0 dB)  [15] check: the XOR of [0..14] and 0xA5 */
#define ST_CFG_OFF 0xEF0u
typedef struct { px_global_t g; uint8_t tn, lights, ra_in, ra_out; } st_cfg_t;   /* lights: bits 0..1 the tuner's lights (0 blink, 1 needle, 2 strobe), bit 2 lights off (px_lights.h) */
static st_cfg_t st_cfg;
typedef char st_cfg_gap_check[(16u + ST_S0N * ST_SLOT == ST_CFG_OFF && ST_CFG_OFF + 16u <= 0xF00u) ? 1 : -1];
#define ST_LIGHTS_DEFAULT 1u                    /* the tuner's lights: the needle, so they move (v76) */
static void st_cfg_defaults(void) { px_global_default(&st_cfg.g); st_cfg.tn = 0; st_cfg.lights = ST_LIGHTS_DEFAULT; st_cfg.ra_in = st_cfg.ra_out = PX_RA_ZERO; }   /* (the tuner's lights: the needle, so they move: v76) */
static void st_cfg_pack(uint8_t *r)
{
    memset(r, 0xFF, 16);
    r[0] = 'G'; r[1] = 1; r[2] = st_cfg.tn; r[3] = (uint8_t)(st_cfg.g.hpf / 5u);
    for (uint32_t i = 0; i < 5u; i++) r[4 + i] = st_cfg.g.eq[i];
    r[9] = st_cfg.g.lim; r[10] = 0; r[11] = st_cfg.g.lvl;   /* ([10]: TAILS until v98) */ r[12] = st_cfg.lights;
    r[13] = st_cfg.ra_in; r[14] = st_cfg.ra_out;   /* v110 */
    uint8_t c = 0xA5u; for (uint32_t i = 0; i < 15u; i++) c ^= r[i];
    r[15] = c;
}
/* the global settings from their 11 values, the same rules for the store and the editor (ED_GLOBAL):
 *   v[0] tuner A  v[1] high-pass Hz / 5  v[2..6] EQ  v[7] limiter  v[8] (TAILS until v98, ignored)  v[9] leveller  v[10] lights
 * Out of range: tuner 440, EQ flat, limiter 24, leveller off, lights the default; high-pass past 140 Hz: hpf_max
 * set (the editor) keeps 140 Hz, else (the store: a byte this firmware never wrote) off. */
static void st_cfg_sanitize(const uint8_t *v, int hpf_max)
{
    st_cfg.tn = v[0] > 52u ? 0u : v[0];
    st_cfg.g.hpf = (uint8_t)(v[1] <= 28u ? v[1] * 5u : hpf_max ? 140u : 0u);
    for (uint32_t i = 0; i < 5u; i++) st_cfg.g.eq[i] = v[2 + i] > 48u ? 24u : v[2 + i];
    st_cfg.g.lim = v[7] > 24u ? 24u : v[7];
    st_cfg.g.lvl = v[9] > 13u ? 0u : v[9];   /* v107 */
    st_cfg.lights = (v[10] > 7u || (v[10] & 3u) == 3u) ? ST_LIGHTS_DEFAULT : v[10];   /* (0xFF, erased: > 7) */
}
static void st_cfg_unpack(const uint8_t *r)     /* a block that is not ours, or damaged: the defaults */
{
    uint8_t c = 0xA5u; for (uint32_t i = 0; i < 15u; i++) c ^= r[i];
    st_cfg_defaults();
    if (r[0] != 'G' || r[1] != 1u || r[15] != c) return;
    st_cfg_sanitize(r + 2, 0);
    st_cfg.ra_in = r[13] > PX_RA_MAX ? PX_RA_ZERO : r[13]; st_cfg.ra_out = r[14] > PX_RA_MAX ? PX_RA_ZERO : r[14];   /* v110 (0xFF: 0 dB) */
}
static float st_tn_hz(void) { return st_cfg.tn ? 414.0f + (float)st_cfg.tn : 440.0f; }

static uint32_t st_slot_off(uint32_t base, uint32_t k)
{
    return k < ST_S0N ? base + 16u + k * ST_SLOT : base + 0x1000u + (k - ST_S0N) * ST_SLOT;
}
static uint32_t st_crc(void)
{
    uint32_t k, c = 0;
    for (k = 0; k < ST_NSLOT; k++)
        c = ota_crc16(st_slot[k], ST_SLOT, c);
    return c;
}
/* reads copy `base` (format h->ver) into st_slot; returns its CRC as stored on flash */
static uint32_t st_read_copy(uint32_t base, const st_hdr_t *h)
{
    uint32_t k;
    memset(st_scene, 0, sizeof st_scene);
    for (k = 0; k < ST_NSLOT; k++)
        if (ota_fread(st_slot_off(base, k), st_slot[k], ST_SLOT)) return ~0u;
    uint32_t c = st_crc();
    if (h->ver == ST_VER) {
        for (k = 0; k < ST_NSLOT; k += ST_SCENE_HALF)
            if (ota_fread(st_scene_off(base, k), (uint8_t *)&st_scene[k], sizeof st_scene / 2u)) return ~0u;
        c = ota_crc16((const uint8_t *)st_scene, sizeof st_scene, c);
    }
    return c;
}

/* boot: the newest valid copy into st_slot (call with the flash readable; it may turn interrupts on) */
static void st_load(void)
{
    static const uint32_t BASE[2] = {ST_A, ST_B};
    uint32_t i, best = 0, bseq = 0;
    st_hdr_t h;
    memset(st_slot, 0xFF, sizeof st_slot);
    st_hdr_t bh;
    uint32_t foreign = 0, fseq = 0;               /* a copy of another format: never overwritten */
    memset(&bh, 0, sizeof bh);
    for (i = 0; i < 2u; i++) {
        if (ota_fread(BASE[i], &h, sizeof h) || h.magic != ST_MAGIC) continue;
        if ((h.ver != ST_VER && h.ver != ST_BASE_VER) || h.nslot != ST_NSLOT) { if (!foreign || (int32_t)(h.seq - fseq) > 0) fseq = h.seq; foreign = 1; continue; }
        if (st_read_copy(BASE[i], &h) == h.crc && (!best || (int32_t)(h.seq - bseq) > 0)) {
            best = BASE[i];
            bseq = h.seq;
            st_last = h.last;
            st_midi = h.pad[0];
            st_usb = h.pad[1]; st_ui = h.pad[2];
            bh = h;
        }
    }
    uint8_t cfgraw[16];                           /* v75: the global settings of the winning copy */
    memset(cfgraw, 0xFF, sizeof cfgraw);
    if (best) ota_fread(best + ST_CFG_OFF, cfgraw, sizeof cfgraw);
    st_cfg_unpack(cfgraw);
    if (best) {                                   /* read the winner again (the loop left the other in st_slot) */
        if (st_read_copy(best, &bh) != bh.crc) best = 0;   /* the re-read failed: never keep a mix of both copies */
    }
    if (best) {
        st_cur = best;
        st_seq = bseq;
    } else {
        memset(st_scene, 0, sizeof st_scene);
        memset(st_slot, 0xFF, sizeof st_slot);
        st_last = 0;
        st_midi = 0;
        st_usb = 0; st_ui = 0;
    }
    if (st_last >= ST_NSLOT) st_last = 0;
    if (foreign && (!best || (int32_t)(fseq - bseq) > 0)) st_ok = 0;              /* preserve unknown stores, never overwrite them */
}

/* a slot's bytes after the preset: the saved mark, the gestures (v75), the valve (on, drive, level), the patch volume (format 8),
 * the footswitch mode (v100); the footswitches (v48) in the last byte */
enum {
    ST_MARK_OFF = PX_PRESET_BASE_SIZE, ST_GS_OFF, ST_VALVE_OFF = ST_GS_OFF + 4, ST_VDRIVE_OFF, ST_VLEVEL_OFF,
    ST_VOL_OFF, ST_MODE_OFF, ST_FS_OFF = ST_SLOT - 1u
};
typedef char st_tail_check[(ST_MODE_OFF < ST_FS_OFF) ? 1 : -1];
static int st_saved(uint32_t k) { return k < ST_NSLOT && st_slot[k][ST_MARK_OFF] == ST_MARK; }

/* the preset in slot k: the saved one, else the factory one */
static void st_get(uint32_t k, px_preset_t *p)
{
    if (st_saved(k)) {
        memcpy(p, st_slot[k], PX_PRESET_BASE_SIZE);
        p->patch_volume = st_slot[k][ST_VOL_OFF] <= 100u ? st_slot[k][ST_VOL_OFF] : 50u;
        p->valve_on = st_slot[k][ST_VALVE_OFF] == 1u;
        p->valve_drive = st_slot[k][ST_VDRIVE_OFF] <= 100u ? st_slot[k][ST_VDRIVE_OFF] : PX_VALVE_DEFAULT;
        uint8_t level = st_slot[k][ST_VLEVEL_OFF];
        p->valve_level = level <= PX_VALVE_LEVEL_MAX ? level : PX_VALVE_LEVEL_UNITY;
        if (!px_order_valid(p->order)) px_order_default(p->order);
    }
    else px_preset_factory(p, (int)k);
    px_preset_canonical(p);                            /* v64: every block's retired types; v75: the pedals that moved to BST */
}

/* audio off the flash: muted output, IRQ held, the second core between jobs */
static void st_audio_hold(int on)
{
    if (st_booting) return;
    if (on) {
        a_mute = 1;
        for (int i = 0; i < 12; i++) { fm1_wdt_feed(); fm1_delay_ms(1); }   /* > 2 blocks: the DMA plays zeros */
        fm1_irq_mask(FM1_IRQ_ALNK0);
        a_collect();
    } else {
        fm1_irq_unmask(FM1_IRQ_ALNK0);
        a_mute = 0;
    }
}

/* write the whole store as a new copy (the one not in use); 0 = ok */
static int st_commit(void)
{
    uint32_t base = st_cur == ST_A ? ST_B : ST_A, k, erased;
    st_hdr_t h;
    int rc = 0;
    if (!st_ok) return -1;
    memset(&h, 0, sizeof h);
    uint32_t version = ST_BASE_VER;
    uint32_t crc = st_crc();
    for (k = 0; k < ST_NSLOT; k++) {
        if (!st_scene[k].start) continue;
        version = ST_VER;
        crc = ota_crc16((const uint8_t *)st_scene, sizeof st_scene, crc);
        break;
    }
    h.magic = ST_MAGIC; h.seq = st_seq + 1u; h.crc = (uint16_t)crc; h.ver = (uint8_t)version; h.nslot = ST_NSLOT; h.last = st_last; h.pad[0] = st_midi; h.pad[1] = st_usb; h.pad[2] = st_ui;
    st_audio_hold(1);
    if (fl_erase4k(base, &erased) || fl_erase4k(base + 0x1000u, &erased)) rc = -2;
    for (k = ST_S0N; !rc && k < ST_NSLOT; k++)
        if (fl_write(st_slot_off(base, k), st_slot[k], ST_SLOT)) rc = -3;
    if (!rc && fl_write(base + 16u, st_slot[0], ST_S0N * ST_SLOT)) rc = -3;   /* sector 0's slots: st_slot's rows are contiguous */
    uint8_t cfgraw[16];
    st_cfg_pack(cfgraw);
    if (!rc && fl_write(base + ST_CFG_OFF, cfgraw, sizeof cfgraw)) rc = -3;  /* v75: the global settings, before the header */
    if (version == ST_VER) {
        for (k = 0; !rc && k < ST_NSLOT; k += ST_SCENE_HALF) {
            const uint32_t off = st_scene_off(base, k);
            if (fl_erase4k(off, &erased) ||
                fl_write(off, (const uint8_t *)&st_scene[k], sizeof st_scene / 2u)) rc = -3;
        }
        px_scene_record check;
        for (k = 0; !rc && k < ST_NSLOT; k++)
            if (ota_fread(st_scene_off(base, k), &check, sizeof check) ||
                memcmp(&check, &st_scene[k], sizeof check)) rc = -5;
    }
    if (!rc && fl_write(base, (const uint8_t *)&h, sizeof h)) rc = -4;      /* header last */
    if (!rc) {                                    /* read back */
        st_hdr_t r;
        static uint8_t chk[ST_SLOT];
        if (ota_fread(base, &r, sizeof r) || memcmp(&r, &h, sizeof h)) rc = -5;
        uint8_t cr[16]; if (!rc && (ota_fread(base + ST_CFG_OFF, cr, sizeof cr) || memcmp(cr, cfgraw, sizeof cr))) rc = -5;
        for (k = 0; !rc && k < ST_NSLOT; k++)
            if (ota_fread(st_slot_off(base, k), chk, ST_SLOT) || memcmp(chk, st_slot[k], ST_SLOT)) rc = -5;
    }
    st_audio_hold(0);
    if (!rc) { st_cur = base; st_seq = h.seq; }
    return rc;
}

/* v48: slot k's footswitch assignment (0xFF: nothing, also for a slot never saved) */
static uint8_t st_fs_of(uint32_t k)
{
    if (!st_saved(k)) return 0xFFu;
    return st_slot[k][ST_FS_OFF];
}

/* v75: slot k's footswitch gestures: bytes 95..98 of the slot (left double tap, left hold, right double tap, right hold: an action code, 15 off, 0xFF default), in
 * the 15 bytes the slot kept free between the preset's mark and the footswitch byte */
static void st_gs_of(uint32_t k, uint8_t *out)
{
    for (uint32_t i = 0; i < 4u; i++)
        out[i] = st_saved(k) ? st_slot[k][ST_GS_OFF + i] : 0xFFu;
}
/* v100: slot k's saved footswitch mode (0 PATCH, 1 STOMP, 2 SCENE; 0xFF none: keep the current mode) */
static uint8_t st_mode_of(uint32_t k)
{
    uint8_t m = st_saved(k) ? st_slot[k][ST_MODE_OFF] : 0xFFu;
    return m <= 2u ? m : 0xFFu;
}
static void st_pack_preset(uint32_t k, const px_preset_t *p)
{
    memset(&st_scene[k], 0, sizeof st_scene[k]);
    memset(st_slot[k], 0xFF, ST_SLOT);
    memcpy(st_slot[k], p, PX_PRESET_BASE_SIZE);
    st_slot[k][ST_MARK_OFF] = ST_MARK;
    st_slot[k][ST_VALVE_OFF] = p->valve_on;
    st_slot[k][ST_VDRIVE_OFF] = p->valve_drive;
    st_slot[k][ST_VLEVEL_OFF] = p->valve_level;
    st_slot[k][ST_VOL_OFF] = p->patch_volume;
}
/* save p, with its footswitch assignment fs and gestures gs (4 bytes, or 0: none), to slot k (becomes the start slot);
 * v100: and its footswitch mode (0 PATCH, 1 STOMP, 2 SCENE, 0xFF none) */
static int st_save_scene(uint32_t k, const px_preset_t *p, uint8_t fs, const uint8_t *gs,
                         const px_scene_record *scene, uint8_t mode)
{
    if (k >= ST_NSLOT || !st_ok) return -1;
    uint8_t old_slot[ST_SLOT], old_last = st_last;
    px_scene_record old_scene = st_scene[k];
    memcpy(old_slot, st_slot[k], sizeof old_slot);
    st_pack_preset(k, p);
    if (scene) st_scene[k] = *scene;
    if (gs) memcpy(&st_slot[k][ST_GS_OFF], gs, 4);
    st_slot[k][ST_FS_OFF] = fs;
    st_slot[k][ST_MODE_OFF] = mode <= 2u ? mode : 0xFFu;
    st_last = (uint8_t)k;
    const int rc = st_commit();
    if (rc) {
        memcpy(st_slot[k], old_slot, sizeof old_slot);
        st_scene[k] = old_scene;
        st_last = old_last;
    }
    return rc;
}
static int st_save_fs(uint32_t k, const px_preset_t *p, uint8_t fs) { return st_save_scene(k, p, fs, 0, 0, 0xFFu); }
static int st_save(uint32_t k, const px_preset_t *p) { return st_save_fs(k, p, 0xFFu); }

/* slot k back to its factory preset */
static int st_reset(uint32_t k)
{
    if (k >= ST_NSLOT) return -1;
    uint8_t old_slot[ST_SLOT];
    px_scene_record old_scene = st_scene[k];
    memcpy(old_slot, st_slot[k], sizeof old_slot);
    memset(&st_scene[k], 0, sizeof st_scene[k]);
    memset(st_slot[k], 0xFF, ST_SLOT);
    const int rc = st_commit();
    if (rc) {
        memcpy(st_slot[k], old_slot, sizeof old_slot);
        st_scene[k] = old_scene;
    }
    return rc;
}

/* boot, after px_flash_boot and before px_usb_start, which presents the USB device as the settings say (interrupts off
 * until audio_start) */
static void px_store_boot(void)
{
    st_booting = 1;
    st_ok = px_flash_ok;
    if (st_ok) st_load();
    st_booting = 0;
    ST_IRQ_OFF();                                 /* (ota_fread turned them on) */
    cur_preset = st_last;
    load_preset(cur_preset);
    px_midi_cfg_unpack(&mid_cfg, st_midi);
    px_ua_on = st_usb & 1u;
    px_ra_in = st_cfg.ra_in; px_ra_out = st_cfg.ra_out;   /* v110: the reamp levels */
    a_gl = st_cfg.g; ui_tn_ref = st_tn_hz();        /* v75: the global settings: the engine takes them at audio_start, the tuner its A */
}
