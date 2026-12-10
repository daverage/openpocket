/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket — musical MIDI over USB: what a message means for the pedal, and what the pedal says back.
 * The map is documented in docs/MIDI.md. No hardware here (tests/midisim.c runs this file on a PC); the rings and
 * the pedal's state are in px_midi_io.h.
 *
 *   px_midi_decode   one 4-byte USB-MIDI event packet (from usb.c's input ring) -> a message, or "ignore"
 *   px_midi_cc_apply a Control Change -> the preset (and the MASTER volume)
 *   px_midi_tx_next  the next message the pedal sends so the host follows the pedal (Program Change, then CCs)
 *
 * Needs px_dsp.h (px_preset_t, px_ntypes). SysEx never comes here: usb.c routes it to the update / editor code.
 * v99: MIDI clock is ignored (it set the delay TIME; the delay is gone).
 */
#pragma once

/* A block's TYPE changes to t (already in range): shared by MIDI (PXM_TYPE) and the editor (ED_SET), so both refuse
 * the COMP valve type and keep the canonical type. defaults: a new type starts at its own settings (v76, the editor);
 * MIDI keeps the settings, because a host mirroring a pedal sends TYPE and then only the settings that changed.
 * Returns the type set. */
static uint8_t pxm_set_type(px_preset_t *p, uint32_t b, uint32_t t, int defaults)
{
    const uint8_t was = p->type[b];
    p->type[b] = (uint8_t)t;
    if (b == PX_B_COMP && p->type[b] == PX_CMP_VALVE) p->type[b] = was;
    px_block_canonical((int)b, &p->type[b], p->p[b]);
    if (defaults && p->type[b] != was) px_type_defaults((int)b, p->type[b], p->p[b]);
    return p->type[b];
}

/* ---- settings (one byte in the preset store's header, px_store.h): all-zero = the defaults ---- */
typedef struct {
    uint8_t chan;          /* 0 = omni (receive any channel; send on 1), 1..16 = that channel */
    uint8_t send;          /* 1 = the pedal sends Program Change / Control Change when its sound changes */
} px_midi_cfg_t;
#define PXM_CFG_NOSEND 0x20u
#define PXM_CFG_CLOCK  0x40u                    /* v99: reserved (was clock sync to the delay); never written, ignored when read */
static uint8_t px_midi_cfg_pack(const px_midi_cfg_t *c)
{
    return (uint8_t)((c->chan & 31u) | (c->send ? 0u : PXM_CFG_NOSEND));
}
static void px_midi_cfg_unpack(px_midi_cfg_t *c, uint8_t b)
{
    c->chan = (uint8_t)(b & 31u);
    if (c->chan > 16u) c->chan = 0;                    /* a byte this firmware never wrote: omni */
    c->send = (b & PXM_CFG_NOSEND) ? 0u : 1u;
}
/* v42: USB AUDIO (docs/USB-AUDIO.md): 1 = the pedal is a USB sound card too. The MIDI page's fourth row and the editor
 * (USB_AUDIO) set it, the store keeps it (px_store.h, st_usb), px_usb.h presents the USB device with or without the
 * audio streams. Not in the Bluetooth test image, whose RAM is full: OP_UAUDIO 0 leaves the row and the streams out. */
#define OP_UAUDIO 1
static uint8_t px_ua_on;
#include "px_reamp.h"                    /* v110: the reamp levels (px_ra_in, px_ra_out) */
/* the pedal's MIDI state, shared by the screen (ui.h) and the glue (px_midi_io.h) */
static px_midi_cfg_t mid_cfg;           /* all-zero until the store is read: omni, send on */
static uint8_t mid_usb_up;              /* a USB host is connected */
static uint8_t mid_last[3];             /* the last message received: type (PXM_*), data 1, data 2 */
static uint8_t mid_c1_off;              /* v41: the second core stopped: 1 misread, 2 late, 3 barred, 4 fault, 5 silent, 0xFF other; 0 runs */
static uint32_t px_midi_tx_chan(const px_midi_cfg_t *c) { return c->chan ? (uint32_t)c->chan - 1u : 0u; }

/* ---- the Control Change map (docs/MIDI.md) ---- */
enum { PXM_NONE, PXM_ON, PXM_TOGGLE, PXM_TYPE, PXM_PARAM, PXM_MASTER };
typedef struct { uint8_t kind, blk, k; } px_cc_t;
#define PXM_CC_PATCH_VOL 3u                            /* the preset's patch volume */
#define PXM_CC_MASTER 7u
#define PXM_CC_TOGGLE0 8u                              /* 8..19: block b flips on value 0, in the block order of 20..31 */
#define PXM_CC_ON0    20u                              /* 20..31: block b on/off */
#define PXM_CC_TYPE0  52u                              /* 52..63: block b model */
static uint32_t px_cc_param(uint32_t b, uint32_t k)    /* 60 settings over three runs of free numbers (38, Data Entry LSB, skipped) */
{
    uint32_t i = b * PX_NPAR + k;
    return i < 5u ? 33u + i : i < 18u ? 34u + i : i < 46u ? 70u + (i - 18u) : 102u + (i - 46u);
}
static uint32_t px_cc_of(const px_cc_t *t)
{
    switch (t->kind) {
    case PXM_ON:     return PXM_CC_ON0 + t->blk;
    case PXM_TOGGLE: return PXM_CC_TOGGLE0 + t->blk;
    case PXM_TYPE:   return PXM_CC_TYPE0 + t->blk;
    case PXM_PARAM:  return px_cc_param(t->blk, t->k);
    case PXM_MASTER: return PXM_CC_MASTER;
    }
    return 0;
}
static px_cc_t px_cc_tab[128];                         /* the inverse of px_cc_of, built once */
static uint8_t px_cc_tab_ok;
static void px_cc_build(void)
{
    px_cc_t t;
    uint32_t b, k;
    if (px_cc_tab_ok) return;
    for (b = 0; b < PX_NBLK; b++) {
        t.blk = (uint8_t)b; t.k = 0;
        t.kind = PXM_ON;   px_cc_tab[px_cc_of(&t)] = t;
        t.kind = PXM_TOGGLE; px_cc_tab[px_cc_of(&t)] = t;
        t.kind = PXM_TYPE; px_cc_tab[px_cc_of(&t)] = t;
        for (k = 0; k < PX_NPAR; k++) { t.kind = PXM_PARAM; t.k = (uint8_t)k; px_cc_tab[px_cc_of(&t)] = t; }
    }
    t.kind = PXM_MASTER; t.blk = t.k = 0;
    px_cc_tab[px_cc_of(&t)] = t;
    px_cc_tab_ok = 1;
}

/* 0..100 <-> 0..127; a model number <-> the middle of its slice of 0..127 */
static uint32_t pxm_to_cc(uint32_t v) { return (v * 127u + 50u) / 100u; }
static uint32_t pxm_from_cc(uint32_t c) { return (c * 100u + 63u) / 127u; }
static uint32_t pxm_type_to_cc(uint32_t t, uint32_t n) { return (t * 128u + 64u) / n; }
static uint32_t pxm_type_from_cc(uint32_t c, uint32_t n) { return c * n / 128u; }

/* ---- a received message ---- */
enum { PXM_IGNORE, PXM_PC, PXM_CC };
typedef struct { uint8_t type, d1, d2; } px_midi_msg_t;

/* One USB-MIDI event packet: byte 0 = cable number << 4 | code index, bytes 1..3 = the MIDI message. Only the
 * channel voice messages the map uses pass; everything else (v99: the clock and transport bytes too) is ignored.
 * A message on another channel than the setting is ignored (omni: any). */
static px_midi_msg_t px_midi_decode(const px_midi_cfg_t *cfg, uint32_t pkt)
{
    px_midi_msg_t m = {PXM_IGNORE, 0, 0};
    uint32_t cin = pkt & 15u, st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0xFFu, d2 = (pkt >> 24) & 0xFFu;
    if (cin != 0xBu && cin != 0xCu) return m;          /* not a Control Change or a Program Change */
    if ((st >> 4) != cin || (d1 & 0x80u)) return m;    /* the status does not match the code index, or bad data */
    if (cin == 0xBu && (d2 & 0x80u)) return m;
    if (cfg->chan && (st & 15u) != (uint32_t)cfg->chan - 1u) return m;
    m.type = cin == 0xCu ? PXM_PC : PXM_CC;
    m.d1 = (uint8_t)d1;
    m.d2 = (uint8_t)(cin == 0xBu ? d2 : 0);
    return m;
}

/* A Control Change on the preset. Returns 1 when the sound changed. `master` (0..100) is set for CC 7 (a change
 * is reported through *master_set). Numbers outside the map change nothing (modulation wheel, sustain, "all notes
 * off"...). */
static int px_midi_cc_apply(px_preset_t *p, uint32_t cc, uint32_t val, uint32_t *master, int *master_set)
{
    px_cc_t t;
    uint32_t v;
    px_cc_build();
    if (cc > 127u || val > 127u) return 0;
    if (cc == PXM_CC_PATCH_VOL) { uint8_t volume = (uint8_t)pxm_from_cc(val);
        int changed = p->patch_volume != volume; p->patch_volume = volume; return changed; }
    t = px_cc_tab[cc];
    switch (t.kind) {
    case PXM_ON:
        v = val >= 64u;
        if (p->on[t.blk] == v) return 0;
        p->on[t.blk] = (uint8_t)v;
        return 1;
    case PXM_TOGGLE:                                   /* the pedal holds the state, so a preset change cannot put a footswitch out of step */
        if (val) return 0;
        p->on[t.blk] = !p->on[t.blk];
        return 1;
    case PXM_TYPE:
        v = (uint32_t)px_live_type(t.blk, (int)pxm_type_from_cc(val, (uint32_t)px_nlive(t.blk)));   /* Synth2: the slices count the live types */
        if (p->type[t.blk] == v) return 0;
        { const uint8_t old = p->type[t.blk]; if (pxm_set_type(p, t.blk, v, 0) == old) return 0; }
        return 1;
    case PXM_PARAM:
        v = pxm_from_cc(val);
        if (p->p[t.blk][t.k] == v) return 0;
        p->p[t.blk][t.k] = (uint8_t)v;
        return 1;
    case PXM_MASTER:
        *master = pxm_from_cc(val);
        *master_set = 1;
        return 0;
    }
    return 0;
}

/* ---- what the pedal sends: it follows the preset it plays ---- */
typedef struct {
    px_preset_t seen;          /* the sound the host was last told about */
    uint8_t slot;              /* the slot it was last told about (Program Change) */
    uint8_t valid;             /* 0 until the first sync after boot: nothing is sent for the sound we start with */
} px_midi_tx_t;

/* Take the pedal's present state as already known to the host (after a message received from it, at boot). */
static void px_midi_tx_sync(px_midi_tx_t *t, const px_preset_t *cur, uint32_t slot)
{
    t->seen = *cur;
    t->slot = (uint8_t)slot;
    t->valid = 1;
}

/* The next message to send as a USB-MIDI event packet (cable 0), 0 = nothing to say. A slot change is a Program
 * Change and tells the host the whole new sound at once (no CC burst); after that, each changed setting is one
 * Control Change, in the order on / model / settings of the blocks. Call again while the ring has room. */
static uint32_t pxm_cc_pkt(uint32_t ch, uint32_t cc, uint32_t v) { return 0xBu | ((0xB0u | ch) << 8) | (cc << 16) | (v << 24); }
static uint32_t px_midi_tx_next(px_midi_tx_t *t, const px_midi_cfg_t *cfg, const px_preset_t *cur, uint32_t slot)
{
    uint32_t ch = px_midi_tx_chan(cfg), b, k;
    px_cc_t c;
    if (!t->valid) { px_midi_tx_sync(t, cur, slot); return 0; }
    if (!cfg->send) { px_midi_tx_sync(t, cur, slot); return 0; }
    if (t->slot != slot) {
        px_midi_tx_sync(t, cur, slot);
        return 0xCu | ((0xC0u | ch) << 8) | (slot << 16);
    }
    if (cur->patch_volume != t->seen.patch_volume) {
        t->seen.patch_volume = cur->patch_volume;
        return pxm_cc_pkt(ch, PXM_CC_PATCH_VOL, pxm_to_cc(cur->patch_volume));
    }
    px_cc_build();
    for (b = 0; b < PX_NBLK; b++) {
        if (cur->on[b] != t->seen.on[b]) {
            t->seen.on[b] = cur->on[b];
            c.kind = PXM_ON; c.blk = (uint8_t)b; c.k = 0;
            return pxm_cc_pkt(ch, px_cc_of(&c), cur->on[b] ? 127u : 0u);
        }
        if (cur->type[b] != t->seen.type[b]) {
            t->seen.type[b] = cur->type[b];
            c.kind = PXM_TYPE; c.blk = (uint8_t)b; c.k = 0;
            return pxm_cc_pkt(ch, px_cc_of(&c), pxm_type_to_cc((uint32_t)px_live_index((int)b, cur->type[b]), (uint32_t)px_nlive((int)b)));
        }
        for (k = 0; k < PX_NPAR; k++) {
            if (cur->p[b][k] != t->seen.p[b][k]) {
                t->seen.p[b][k] = cur->p[b][k];
                c.kind = PXM_PARAM; c.blk = (uint8_t)b; c.k = (uint8_t)k;
                return pxm_cc_pkt(ch, px_cc_of(&c), pxm_to_cc(cur->p[b][k]));
            }
        }
    }
    return 0;
}

