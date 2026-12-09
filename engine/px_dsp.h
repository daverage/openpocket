/* OpenPocket — guitar sound engine for the Donner Pocket X / M-Vave (JieLi AC791N)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * px_dsp.h — a preset = 10 blocks; each block has a TYPE, an ON/OFF state and 5 settings 0..100.
 * The UI and the engine share exactly this structure.
 *
 *   default order: IN -> GATE -> BOOST -> DYNAMICS -> PITCH -> SYNTH -> FILTER -> DRIVE -> SPECIAL FX -> EQ -> MOD -> OUT
 *   v29: each preset carries its own block order (order[]). v70: no amp, cabinet, drive or NAM. v75: 10 blocks (BST, the pre / boost block, after the gate by default).
 *   v99: DELAY and REVERB removed; their two places are DRIVE / FUZZ and FILTER (px_preset_from_v98 converts a preset of the old layout).
 *
 * Models are voiced from published circuit analyses (ElectroSmash, Electric Druid, Rob Robinette,
 * Duncan Amps, Celestion/Jensen datasheets, Boss/Roland/Ampeg manuals...) — see docs/SOUNDS-AND-CONTROLS.md.
 * Names evoke the models they are inspired by, without using any brand.
 * Single-precision float (AC791N FPU); minimal libm: sinf/cosf/expf/logf/powf/sqrtf (firmware/px_math.c).
 */
#ifndef PX_DSP_H
#define PX_DSP_H

#include <stdint.h>
#include "px_enhance.h"
#include "wp10/px_tdshift.h"                         /* WP10 DOWN TUNE (host and firmware: built only with -DPX_DROPTUNE) */
#include "px_pedals.h"                                /* the analogue pedal circuit models (RANGEMASTER, ...) */                                /* SFX ENHANCE's state (the engine holds one) */
#include "px_range_master.h"
#include "px_sixpence.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef PX_SR
#define PX_SR 44100.0f
#endif
#ifndef PX_OVERSAMPLE
#define PX_OVERSAMPLE 4
#endif
#define PX_MAX_BLOCK 64

/* --------------------------------------------------------------- blocks --- */
/* the blocks, listed by id (the preset's order[] gives the signal order). v75 appended BST; v99 gave DELAY's and REVERB's ids (7, 8) to
 * DRIVE / FUZZ and FILTER, so a preset is still 10 blocks. */
enum { PX_B_GATE, PX_B_COMP, PX_B_PITCH, PX_B_SYN, PX_B_SFX, PX_B_EQ, PX_B_MOD, PX_B_DRIVE, PX_B_FILTER,
       PX_B_BST, PX_NBLK };   /* v75: BST (PRE / BOOST) is appended last, so older presets keep their indices; it is processed where the preset's order puts it (by default after the gate) */
enum { PX_BST_RANGEMASTER_LEGACY, PX_BST_EPBOOST, PX_BST_MAXIMIZER, PX_BST_VOXWAH, PX_BST_ENHANCE, PX_BST_FUZZFACE,
       PX_BST_ACOUSTIC, PX_BST_SIGNATURE, PX_BST_RANGEMASTER, PX_BST_SIXPENCE, PX_BST_COUNT };   /* stored BOOST / PREAMP type IDs (v99: VOXWAH and FUZZFACE reserved) */
enum { PX_DRV_FUZZFACE, PX_DRV_OCTFUZZ, PX_DRV_ACOUSTIC, PX_DRV_COUNT };   /* v99 DRIVE / FUZZ: FUZZ FACE (was BST), POLY OCT FUZZ (was SYN), ACOUSTIC DRIVE (was SFX) */
enum { PX_FLT_VOXWAH, PX_FLT_ENVWAH, PX_FLT_AUTOWAH, PX_FLT_COUNT };      /* v99 FILTER: FIXED WAH (was BST), ENVELOPE WAH, AUTO WAH (were SFX) */
#define PX_NPAR 5

enum { PX_GATE_NORMAL, PX_GATE_SUPPRESSOR, PX_GATE_COUNT };
enum { PX_CMP_SQUASH, PX_CMP_STUDIO, PX_CMP_OPTO, PX_CMP_SWELL, PX_CMP_VALVE, PX_CMP_COUNT };
enum { PX_PIT_OCTAVER, PX_PIT_WHAMMY, PX_PIT_HARMONY, PX_PIT_DETUNE, PX_PIT_POLYOCT_HQ,
       PX_PIT_LOWEST_HQ,
       PX_PIT_POLYSHIFT,                                /* retired v106: POLY SHIFTER (px_block_canonical makes it PITCH SHIFT) */
       PX_PIT_DROP,                                     /* retired Drop Tune ID, kept for saved presets */
       PX_PIT_POG_HQ,                                   /* v98: POG OCTAVE HQ, POLY OCTAVE HQ's bank with a POG-inspired CHARACTER (docs/research/POG-OCTAVE.md) */
       PX_PIT_POLY2_HQ,                                 /* v104: POLY OCTAVE 2: POG's +1 and -1 voicing at CHARACTER 0, with RANGE and OCT -2 (no OCT +2) */
       PX_PIT_DROPTUNE,                                 /* retired v106: WP10 DOWN TUNE (px_block_canonical makes it PITCH SHIFT) */
       PX_PIT_PROPITCH,                                 /* v106 PITCH SHIFT: the whole signal -12..+12 semitones (FINE cents) on the low-latency time-domain engine (engine/wp10/px_tdshift.h) */
       PX_PIT_COUNT };
/* Type ids are stored in presets, so they are never renumbered or reused. A RESERVED id belongs to a removed effect (v99: its code is
 * gone): its name is "" (px_type_retired), the engine bypasses it, the UI and MIDI skip it, and a saved preset keeps its stored
 * settings until the user picks a new type. New types are appended before the _COUNT. */
enum { PX_SFX_AUTOWAH, PX_SFX_LFOWAH,                /* reserved (v99: FILTER) */
       PX_SFX_RING, PX_SFX_CRUSH, PX_SFX_SLICER, PX_SFX_LOFI,
       PX_SFX_SYNTH,                                   /* reserved (v99: SYNTH SQUARE SYNTH) */
       PX_SFX_SYNTH_HQ,                                /* reserved (SQUARE SYNTH HQ) */
       PX_SFX_APPLAUSE,                                /* reserved */
       PX_SFX_ENHANCE, PX_SFX_RANGEMASTER, PX_SFX_EPBOOST, PX_SFX_MAXIMIZER,   /* reserved: v75 moved them to the BST block (px_preset_canonical) */
       PX_SFX_ACOUSTIC,                                /* reserved (v99: DRIVE) */
       PX_SFX_PULSE, PX_SFX_CHIP, PX_SFX_CROSS, PX_SFX_FORMANT, PX_SFX_CROSS_SAW, PX_SFX_CROSS_TRI, PX_SFX_CROSS_OSC,   /* reserved */
       PX_SFX_ACSIM,                                   /* v101: ACOUSTIC SIM, an electric guitar as a miked steel-string acoustic (engine/px_acsim.h, docs/ACOUSTIC_SIM.md) */
       PX_SFX_COUNT };
/* SYNTH block type ids: 0..15 and 17..33 are the reserved catalogue of the removed tracker synths (v29..v97); 16 (POLY OCT FUZZ) is reserved since v99 (DRIVE) */
enum { PX_SYN_X_ORGAN, PX_SYN_X_CHURCH, PX_SYN_X_STRINGS, PX_SYN_X_CHOIR, PX_SYN_X_MONO, PX_SYN_X_PWM,
       PX_SYN_X_12STR, PX_SYN_X_ACOUSTIC, PX_SYN_X_SITAR, PX_SYN_X_BARI, PX_SYN_X_BRASS, PX_SYN_X_STRINGS_HQ,
       PX_SYN_X_CHOIR_HQ, PX_SYN_X_ORGAN_HQ, PX_SYN_X_CHURCH_HQ, PX_SYN_X_BASS_HQ,
       PX_SYN_OCT_FUZZ,
       PX_SYN_X_TRUMPET, PX_SYN_X_CELLO, PX_SYN_X_CELLO_SECTION, PX_SYN_X_STRING_MACHINE,
       PX_SYN_X_PULSE_POLY, PX_SYN_X_SAW_POLY, PX_SYN_X_ARCADE_POLY, PX_SYN_X_FM_POLY,
       PX_SYN_X_STRING_ENS, PX_SYN_X_BRASS_ENS, PX_SYN_X_STRING_DUO,
       PX_SYN_X_ANALOG, PX_SYN_X_ARCADE, PX_SYN_X_ARCADE_SPLIT, PX_SYN_X_INSTRUMENT, PX_SYN_X_ENSEMBLE, PX_SYN_X_CHOIR2,
       PX_SYN_ORGAN,                                   /* BANK ORGAN: drawbars on POLY OCTAVE HQ's filter bank, polyphonic */
       /* waveform-following synths, nothing estimates a note (engine/px_banksyn.h) */
       PX_SYN_BS_STRINGS, PX_SYN_BS_CHOIR, PX_SYN_BS_BRASS, PX_SYN_BS_PIPE,
       PX_SYN_X_BS_TWELVE, PX_SYN_X_BS_BELL, PX_SYN_X_BS_SAW, PX_SYN_X_BS_PULSE, PX_SYN_X_BS_SUBBASS, PX_SYN_X_BS_ANALOG,   /* reserved */
       PX_SYN_SQ_BRASS, PX_SYN_SQ_BASS, PX_SYN_SQ_FLUTE,
       PX_SYN_BS_STRINGS_OCT, PX_SYN_BS_CHOIR_OCT,
       PX_SYN_BS_ARCADE,                               /* v98 ARCADE: a polyphonic chip voice on the bank */
       PX_SYN_HAMMOND,                                 /* v98: BANK ORGAN's drawbars as a tonewheel organ: percussion, valve drive, its own Leslie */
       PX_SYN_SQUARE,                                  /* v99: SQUARE SYNTH, moved from SPECIAL FX (the same sound) */
       PX_SYN_COUNT };
/* does this SYNTH type run? (1: a live type; 0: reserved, or an id beyond the catalogue: both are bypassed) */
static inline int px_syn_runs(int t)
{
    return (t >= PX_SYN_ORGAN && t < PX_SYN_COUNT && !(t >= PX_SYN_X_BS_TWELVE && t <= PX_SYN_X_BS_ANALOG));
}
int         px_type_retired(int blk, int type);        /* 1: a tombstone (the UI skips it, the engine bypasses it) */
int         px_nlive(int blk);                         /* the types that are not tombstones (MIDI's model slices count only these) */
int         px_live_type(int blk, int i);              /* the i-th live type's id (0..px_nlive-1) */
int         px_live_index(int blk, int type);          /* a live type's place among the live types; 0 for a tombstone */
enum { PX_EQ_5BAND, PX_EQ_GEQ, PX_EQ_PARAM, PX_EQ_COUNT };
enum { PX_MOD_CHORUS, PX_MOD_DIMENSION, PX_MOD_FLANGER, PX_MOD_PHASE90, PX_MOD_STONE, PX_MOD_UNIVIBE,
       PX_MOD_OPTOTREM, PX_MOD_BIASTREM, PX_MOD_HARMTREM, PX_MOD_ROTARY, PX_MOD_VIBRATO, PX_MOD_COUNT };

/* ---------------------------------------------------------------- preset --- */
typedef struct {
    char    name[14];
    uint8_t on[PX_NBLK];
    uint8_t type[PX_NBLK];
    uint8_t p[PX_NBLK][PX_NPAR];   /* 0..100 */
    uint8_t order[PX_NBLK];        /* processing (and display) order: a permutation of the block indices */
    uint8_t valve_on, valve_drive, valve_level, patch_volume;
} px_preset_t;
#define PX_PRESET_BASE_SIZE (14u + (3u + PX_NPAR) * PX_NBLK)
#define PX_VALVE_DEFAULT 71u       /* about +12 dB */
#define PX_VALVE_LEVEL_UNITY 24u   /* half-dB steps, -12 to +12 dB */
#define PX_VALVE_LEVEL_MAX 48u
#define PX_VALVE_ACTION 10u        /* footswitch action, outside the reorderable blocks */
int px_valve_drive_db(int control);

void px_preset_base(px_preset_t *p);        /* v75: the blank sound every factory preset starts from (the gate on, the rest off, LEVEL 0 dB), for tests and tools that need a plain starting point */
void px_preset_canonical(px_preset_t *p);   /* v75: the three pedals that were SFX types move to the BST block (an SFX type that is a tombstone now), then px_block_canonical for every block */
void px_preset_from_v98(px_preset_t *p);    /* v99: a preset of the old layout (blocks 7, 8 DELAY and REVERB): those dropped, the moved types to DRIVE / FUZZ, FILTER and SYNTH, then canonical */
void px_order_default(uint8_t *order);
int  px_order_valid(const uint8_t *order);   /* 1 = a permutation of 0..PX_NBLK-1 */

/* ------------------------------------------------------------ UI catalog --- */
const char *px_block_label(int blk);
const char *px_block_name(int blk);
int         px_ntypes(int blk);
int         px_type_canonical(int blk, int type);
void px_type_defaults(int blk, int type, uint8_t *p);   /* v76: the settings a type starts with when it is picked: every one at 50 (a mix and a level at the middle), except the types listed in px_dsp.c; not the gate block */
void px_block_canonical(int blk, uint8_t *type, uint8_t *p);   /* v64: px_type_canonical, and the retired type's controls */
const char *px_type_name(int blk, int type);
int         px_nparams(int blk, int type);
const char *px_param_name(int blk, int type, int k);
/* text for a knob value when a bare 0..100 says little ("+5TH", "440" ms...); returns 0 = show the number */
#define PX_PATCH_ACTION 11u             /* editor setting, independent of blocks; 0..100, 50 = unity */
int         px_param_text(int blk, int type, int k, int v, char *buf8);
int         px_preset_count(void);
void        px_preset_factory(px_preset_t *p, int idx);

/* ---------------------------------------------------------------- state --- */
typedef struct { float b0, b1, b2, a1, a2, z1, z2; } px_bq;
/* v76: ACOUSTIC PREAMP (BST): low cut, de-quack (a static dip and shelf, and a dip that follows the pick attack), body, a feedback notch, level */
typedef struct { px_bq hp, dq1, dq2, dyn, b1, b2, nt; float ef, es, tr, kef, kes, kta, ktr, amt, lvl, lvl_t, kl; uint8_t notch; } px_ap;
#define PX_SIG_EP_N 65
typedef struct {
    px_bq low, mid, body, definition;                  /* v99: mid, FOCUS's Rangemaster-style hump */
    float color_lp[2], color_dc, color_k, dc_k, post, post_k;   /* v99: post = the EP Booster V2's 3 kHz output RC on the added harmonics */
    float ep[PX_SIG_EP_N];                             /* v99: the traced EP Booster V2's JFET stage, normalised drain AC per gate volt (-2..+2 V), solved for RICHNESS's GAIN */
    float ep_gain;                                     /* v99: 1 below RICHNESS 10, fading the core in from clean */
    int ep_q;                                          /* the RICHNESS the table was solved for (-1: none) */
    float fast, slow, fast_k, slow_k;
    float richness, punch, level, richness_target, punch_target, level_target, glide_k;
    float env, env_k;                                  /* v98: RICHNESS follows the playing level */
} px_signature;
/* v76: ACOUSTIC DRIVE (SFX): a drive shaped for a piezo (high-pass, low-pass and a dip before a soft asymmetric clipper, 2x oversampled), blended with the dry guitar */
typedef struct { px_bq hp, lp, dip, tone; float g, bias, off, blend, blend_t, blend_step, wet_n, lvl, lvl_t, kl, dc, kdc, dl[20]; unsigned di; pxp_os os; } px_ad;
/* v101: ACOUSTIC SIM (SFX, engine/px_acsim.h): pickup compensation, conditioning, four bands (attack and acoustic decay), a modal
 * body with its short wooden tail, and the radiation EQ. 18 biquads and a 4-line feedback network, about 4.8 KB. */
#define PX_AS_NB 4                                    /* bands: < 250 Hz, 250..1200, 1.2k..3.5k, > 3.5k */
#define PX_AS_NM 4                                    /* body modes */
#define PX_AS_CR 4                                    /* the bands' gains are worked out every 4 samples (11 kHz) */
#define PX_AS_TN 4                                    /* the body tail's delay lines */
#define PX_AS_TL 280                                  /* each line's room (samples; the longest, JUMBO's, is 277) */
typedef struct {
    px_bq hp, md[PX_AS_NM], rs[3];                    /* body high-pass, modes and radiation EQ */
    float tmax[PX_AS_NB], dc[PX_AS_NB], dk[PX_AS_NB], mg[PX_AS_NM];
    float tg[PX_AS_TN], tmix, pzg;
    int tlen[PX_AS_TN];
} px_as_voicing;
typedef struct {
    px_bq pu[3], lp, xo[3];                           /* pickup compensation, low-pass, band split */
    px_as_voicing voice, target;
    float ef[PX_AS_NB], lt[PX_AS_NB], tr[PX_AS_NB], dl[PX_AS_NB], dg[PX_AS_NB];
    float pk[PX_AS_NB], pd[PX_AS_NB], gb[PX_AS_NB];
    float kef, klt, ktu, ktd, kdg, pg;
    int cr;
    float body, body_t, lvl, lvl_t, kl, bl, bl_t;
    float tb[PX_AS_TN][PX_AS_TL], tlp[PX_AS_TN], tk, thp, thk;
    int ti[PX_AS_TN];
    int model, model_t, top_t, top_left;
    float model_gain, model_step;
} px_as;
typedef struct { float x[6], y[6]; } px_hb;           /* v38: a half-band filter's all-pass sections (x2 up or down) */

typedef struct {
    px_bq hp, shelf, lp, mid, t1, t2, t3;
    float gain, level, blend, bias, off, gate, dcs, dck, shelf_lo, mix;
    int   clip, tm, np, pre, dcb;
} px_drive_state;

/* v49: the HQ octave's analysis: 29 complex band-pass filters from 60 Hz to 2.05 kHz, each 37.5 Hz + 4 % of its
 * frequency from the next and 0.8 of that wide (32 Hz at the bottom, 95 Hz at the top), at a quarter of the rate
 * (11.025 kHz). Narrower than a guitar note's harmonic spacing up to where its partials matter, so a partial gets a
 * band of its own; v42 .. v48's 43 ERB-wide bands (up to 360 Hz) mixed several in one, and their doubled phases then
 * made the octave's gargle, warble and drop-outs (docs/archive/NOTE-TRACKING.md). */
#define PX_ERB_BANDS 29
#define PX_ERB_OBANDS 46                   /* v98: the octave banks' state (POLY OCTAVE HQ 26 bands, POG OCTAVE HQ 46) */
typedef struct { float r, i; } px_erb_complex;
#define BS_CHORUS_N 1024
typedef struct {                                      /* the waveform-following synths' state (engine/px_banksyn.h) */
    uint8_t family, wave, formant;
    float w[8], lvl, tone_hz, att, rel, chorus, cut, damp, envamt, sub;
    float fast, slow, peak, hit, agc, env, lp, lo, bp;
    int since;
    float subff, lfo;
    float sqprev, sqff, tri, tagc, nlp; uint32_t noise;
    px_bq cf[9]; float cfg[9];                         /* v98 CHOIR: three sections x three formants, at the bank's rate */
    float wa[8], wb[8], arp, crush_hz, crush_q, hph, hold;   /* v98 ARCADE */
    px_bq sqlp;
    float cbuf[BS_CHORUS_N], cph[3]; unsigned cw;
} px_bsyn;
typedef struct {                                      /* POLY SHIFTER (v104 virtual capo): its MIX (the rest is in px_engine: ps_* for the delay-line voice) */
    float mix;
} px_pshift;
typedef struct { float b0; px_erb_complex b1, b2, a1, a2; } px_erb_band;
typedef struct {
    px_erb_complex z1[PX_ERB_OBANDS], z2[PX_ERB_OBANDS];
    float input[32], up[32];                           /* 44.1 kHz in; 22.05 kHz out (its odd slots stay zero) */
    float in2[32], up2[32];                            /* v49: 22.05 kHz in; 11.025 kHz out (the voices, mixed) */
    uint8_t half_phase[PX_ERB_OBANDS];
    uint8_t quarter[PX_ERB_OBANDS];                     /* v64: each band's wraps modulo 4 (two octaves down) */
    float down2;                                       /* v64: the -24 voice's level (POLY OCTAVE HQ's OCT -2) */
    float low_env[PX_ERB_OBANDS];                       /* v73: each band's level, for the lowest-note selection */
    float low_sel;                                     /* v73: 0 off; > 0 the lowest-note selection's threshold */
    float pog_dsq;                                     /* v98 POG OCTAVE HQ: the -1's per-band shaping (set by erb_bank at each call) */
    float pog_o2;                                      /* v98 POG OCTAVE HQ: its OCT +2 level (set before each run: the bank stays awake for it) */
    float pog_z[5][2];                                 /* v98 POG OCTAVE HQ: its voicing filters' state, at the bank's rate ([0..2] the +1, [3..4] the -1) */
    float up_env[PX_ERB_OBANDS];                        /* v98: each band's smoothed level, for the steadied +1 (px_engine up_stab) */
    float pg1[PX_ERB_OBANDS], pg2[PX_ERB_OBANDS];       /* v98 round 3 POG: each band's +1 and +2 weight (peak rule x lift), refreshed in turn */
    uint8_t pk_i;                                      /* (the next band to refresh) */
    float gate_on, gate_top; int gate_low;             /* v104 POLY OCTAVE 2 RANGE gate: how far the bands above the cut are restored (0..1), the loudest band seen, the lowest sounding band */
    float up3, mid8;                                   /* ORGAN: the 2 2/3' (Re z^3/|z|^2) and the bank's own 8' (Re z) levels; 0 elsewhere */
    unsigned pos, pos2;
    unsigned idle;                                     /* v49: samples with every voice at zero (the bank rests) */
} px_erb_octave;

#define PX_PS_N 2048                   /* pitch shifter buffer (46 ms) */
#define PX_GL_MAX 64                   /* v38: the most settings that glide (px_dsp.c: GL_F) */

/* v75: the global settings (outside the presets; docs/SOUNDS-AND-CONTROLS.md, "Global settings"): what the player sets once for the pedal and the room.
 *   hpf     input high-pass: 0 off, else 20 .. 140 Hz (a steady low rumble out of everything after it; 25 Hz and below for bass)
 *   eq[5]   output EQ, the gain of each band in half-dB steps from -12 to +12 dB, 24 = flat (80 Hz shelf, 250 Hz, 1 kHz, 3.5 kHz, 9 kHz shelf)
 *   lim     output limiter: 0 off, else its ceiling is -lim / 2 dB (so 1 .. 24: -0.5 .. -12 dB)
 *   lvl     v107 LEVELLER: 0 off, else the output's loudness is (lvl - 1) dB over the guitar's (1 .. 13: 0 .. +12 dB). A few seconds after a preset,
 *           a scene or a change, it measures what the chain does to the loudness and corrects it, then holds; the level controls (LEVEL, VOLUME,
 *           the boosts' GAIN, Valve Level: engine/px_level_law.h) and the patch volume stay the player's own
 * All zero (eq 24) is the engine as it was: nothing runs. */
/* the SPECIAL FX family's state (v99: one per block that plays those sounds: SPECIAL FX, FILTER's wahs, SYNTH's SQUARE SYNTH) */
typedef struct {
    float lo, bp, env, ph, ph2, inc, ff, prev, g, a, b, c, d, mix, qd;
    int pat;
    px_bq f1, f2;
} px_fxs;
struct px_engine_s;
typedef struct { uint8_t hpf, eq[5], lim, lvl; } px_global_t;   /* (v99: tails, for the delay and reverb, removed) */
void px_global_default(px_global_t *g);
void px_engine_globals(struct px_engine_s *e, const px_global_t *g);

typedef struct px_engine_s {
    float sr;
    px_preset_t cur;

    float dc_x1, dc_y1, odc_x1, odc_y1, dn;          /* dn: alternating 1e-15 anti-denormal offset */

    /* gate */
    float gate_env, gate_g, gate_thr, gate_rel, gate_close, gate_open_step;
    int gate_open;
    struct {
        float peak, mean, sustain, floor, gain, hf_split, hf_env, hf_floor, hf_gain, output_lp;
        float peak_rel, sustain_rel, learn, fall, attack, release, sensitivity, split_k, hush;
        unsigned hold, remaining;
        int open, active, disabled;
    } suppressor;
    px_bq hum[3], hum_old[3];
    float hum_fade;
    int hum_mode, hum_pending, hum_current;
    /* comp */
    float cmp_env, cmp_slow, cmp_att, cmp_rel, cmp_k, cmp_make, cmp_mix, cmp_sw, cmp_thr, cmp_rise, cmp_slowk;
    /* pitch: delay-line shifters (2 voices) + analog octaver */
    float ps_buf[PX_PS_N]; int ps_w, ps_nv;
    float ps_ph[2], ps_inc[2], ps_W[2], ps_lvl[2], ps_off[2][2], ps_dry, ps_r, ps_rt, ps_glide, ps_whammy_blend;
    px_erb_octave erb_pitch, erb_syn;
    struct {                                           /* v98 POG OCTAVE HQ (rc_pitch from CHARACTER; docs/research/POG-OCTAVE.md) */
        uint8_t on;                                    /* POG OCTAVE HQ or POLY OCTAVE 2: the 36/46-band voicing path */
        uint8_t ranged;                                /* POLY OCTAVE 2: RANGE gates notes by pitch (gate_hz) */
        float cut_hz;                                  /* POLY OCTAVE 2: the RANGE cutoff: a note whose fundamental is above it gets no octave-down */
        float h1, h3, h4;                              /* the +1's enrichment: the band itself, Re z^3 / |z|^2, Re z^4 / |z|^3, of the +1's level */
        float dsq;                                     /* the -1's per-band shaping */
        float o2;                                      /* OCT +2: Re z^4 / |z|^3 per band (the bands under 1250 Hz) */
        float eq[5][5];                                /* voicing biquads at the bank's rate: [0..2] the +1 (low cut x2, presence), [3..4] the -1 (b0 b1 b2 a1 a2) */
        float trim, dtrim;                             /* the wet voices' level match, the -1's own */
        float tr, tr_k, tr_lp, tr_fast, tr_slow, tr_g; /* the onset path: level, high-pass coefficient and state, followers, gate */
        float hx, hx_lp, hx_lp2;                       /* the top band's octave (above the bank): level, its two high-pass states */
        px_bq hx_in, hx_out;                           /* its band limits: the input under 5.5 kHz (2f under 11 kHz), the output under 12 kHz */
    } pog;
    uint8_t up_stab;                                   /* v98: POLY / LOWEST OCTAVE HQ's +1 steadied (erb_bank): 0 off, 1 its level smoothed; erb_pitch only */
    td_t dt; int dt_on;                                /* WP10 DOWN TUNE: the time-domain shifter (its own 16 KB ring) */
    int dt_type;                                       /* WP10: the type the time-domain shifter (dt) was set up for (DOWN TUNE or PITCH SHIFT) */
    float dt_rm;                                       /* WP10 WHAMMY: the ratio its anti-alias filter was last tuned for */
    px_pshift psh;                                     /* POLY SHIFTER's MIX (and DOWN TUNE's) */                 /* (v49: the bank's coefficients are shared statics, px_dsp.c) */
    float erb_pitch_range;
    int erb_pitch_active;
    px_bq oct_lp, oct_lp2, oct_sublp, oct_sublp2, oct_bp, oct_uphp;
    float oct_env, oct_ff, oct_ff2, oct_prev, oct_dry, oct_s1, oct_s2, oct_up;
    /* special fx (v99: FILTER's wahs and SYNTH's SQUARE SYNTH have their own copy) */
    px_fxs sfx, flt, sqs;
    int   crush_n, crush_k; float crush_v, crush_q;
    uint8_t ord[PX_NBLK];
    /* SYNTH block: POLY OCT FUZZ (the only type that runs; Synth2 types are added here) */
    px_bbe bbe;                                        /* SFX MAXIMIZER: three bands, two delay lines (about 1 KB) */
    px_ep ep;                                          /* SFX EP BOOST: the JFET stage (about 100 bytes) */
    px_vw vw;                                          /* BST VOX FIXED WAH: one biquad (about 70 bytes) */
    px_ap ap;                                          /* BST ACOUSTIC PREAMP (v76): seven biquads, about 250 bytes */
    px_signature signature;                            /* BST SIGNATURE: tone, JFET color and pick enhancement */
    union { px_ep ep; px_ap ap; px_signature signature; } bst_previous;
    unsigned bst_fade, bst_fade_length;
    float bst_fade_step;
    uint8_t bst_edit_pending, bst_applied[PX_NPAR];
    px_as as;                                          /* v101 SFX ACOUSTIC SIM (engine/px_acsim.h) */
    px_ad ad;                                          /* SFX ACOUSTIC DRIVE (v76): four biquads and the oversampling filter, about 450 bytes */
    px_ff ff;                                          /* BST FUZZ FACE: the two-transistor circuit, solved per sample (engine/px_pedals.h) */
    px_range_master range_master;
    px_sixpence sixpence;
    px_enhance enh;                                    /* SFX ENHANCE v4 (about 40 bytes); set up by pxe_init in px_engine_init and when the SFX type or on/off changes */
    struct {                                           /* v99 DRIVE POLY OCT FUZZ (was SYNTH): its own octave bank, the Fuzz Face clipper, tone and level */
        px_erb_octave erb;
        px_hb os[4];
        px_drive_state fuzz;
        float tone, lvl[2], out, lp, lpk;
        int type;                                      /* the DRIVE type last set up */
    } ofz;
    float syn_out, syn_lp, syn_lpk; int syn_type;      /* SYNTH: effect level, tone low-pass; the type last set up */
    px_bsyn bs;                                        /* the waveform-following synths (px_banksyn.h) */
    float ham_drive, ham_mk, ham_h, ham_d, ham_hs, ham_ds, ham_ht, ham_dt, ham_buf[512]; int ham_w, ham_on, ham_les; px_bq ham_x;   /* v98 HAMMOND (v99: no key click) */
    float org_bar[5], org_perc_lvl, org_sus, org_fast, org_slow, org_agc, org_gate, org_swell, org_swk, org_perc, org_pk; int org_since, org_arm;   /* ORGAN (org_pk, org_arm: v99 pick detector) */
    /* eq */
    px_bq eq[5], eq_target[5]; int eq_n, eq_left, eq_wait;
    float hum_s1[6], hum_s2[6], hum_c[6]; int hum_n, hum_hz, hum_vote;   /* v75 HUM FILTER: the mains detector (six resonators: the 1st..3rd harmonics of 50 and of 60 Hz, half-second windows), the mains it chose, its pending vote */
    /* modulation */
    int16_t mod_buf[2048]; int mod_w;                  /* v98: 16-bit (PX_RG_Q a unit): 4 KB, was 8 */
    float mod_ph, mod_inc, mod_depth, mod_mix, mod_fb, mod_base, mod_sweep, mod_shape;
    px_bq mod_lp;
    float ph_vds[4], ph_in_k, ph_out_k, ph_in_z, ph_out_z; /* Phase 90 JFET history and coupling capacitors */
    float ph_z[4], ph_fb, ph_lo, ph_hi, uv_k[4], uv_lamp, uv_up, uv_dn, trem_g, trem_att, trem_rel;
    float rot_h, rot_d, rot_hs, rot_ds, rot_ht, rot_dt, rot_hk, rot_dk, rot_bal;
    float cmp_la[128]; int cmp_lw, cmp_closing;                     /* v36: swell look-ahead (128 samples) */
    struct {
        px_hb up, down;
        float cathode_v, output_dc, cathode_step, dc_step, drive, level, mix;
    } triode;
    float btr[PX_NBLK], patch_g;                        /* v36: per-block level trims, preset level */
    /* v38: changes without clicks. A knob's new values glide there over PX_GLIDE_TICKS blocks (gl_t: where to, gl_left:
     * blocks to go); a block switched on or off fades in or out (bf: its gain now, bfa: at the start of this block, bfd:
     * +1 / -1 while it fades). run: the preset the processing plays, cur with the blocks still fading out kept on. */
    float gl_t[PX_GL_MAX]; int gl_left;
    float bf[PX_NBLK], bfa[PX_NBLK]; int8_t bfd[PX_NBLK];
    px_preset_t run;
    uint32_t pf[PX_NBLK];                              /* v38: time spent per block (px_clock ticks) */
    float pfs[PX_NBLK];                                /* v75: each block's time per call, smoothed (ticks): what px_engine_heaviest ranks */
    uint16_t shed;                                     /* v75: blocks switched off by the load safeguard (px_engine_shed): bit b = block b */
    /* v75: the global settings (px_global_t) and what they run: the input high-pass, the output EQ and limiter */
    px_global_t glob;
    px_bq g_hp, g_eq[5];
    int g_hp_on, g_eq_n;
    float g_lim_c, g_lim_g;                            /* the ceiling (linear) and the limiter's gain now */
    /* v107: the leveller (glob.lvl): K-weighted energy in and out over the samples played since the last change, the correction it sets */
    px_bq lv_ki[2], lv_ko[2];
    float lv_ei, lv_eo, lv_g, lv_gt, lv_tg, lv_dl, lv_k;   /* energies; the gain now and its target; the target loudness and the player's own gain (linear); glide */
    uint32_t lv_n, lv_next;                            /* samples played since the change; the next update */
    uint8_t lv_on, lv_held;
} px_engine;
float px_engine_leveller_db(const px_engine *e);      /* v107: the leveller's correction now, dB (0 when it is off) */

/* v98 POG OCTAVE HQ's tuning at CHARACTER 100 (docs/research/POG-OCTAVE.md); CHARACTER scales it. A variable, so that the host
 * benches (tools/research/pog) can try each part alone; the pedal never changes it. */
typedef struct {
    float h1, h3, h4;                                  /* +1 enrichment: the 1st, 3rd and 4th multiples of the input, of the +1's level */
    float tr, tr_fc;                                   /* onset path: level (of the +1's), the high-pass (Hz) it takes from the input */
    float up_hp, up_pres_f, up_pres_db;                /* +1 voicing: low cut (Hz), presence peak (Hz, dB) */
    float dn_hp, dn_peak_f, dn_peak_db, dn_peak_q;     /* -1 voicing: low cut (Hz), low-mid peak (Hz, dB, Q) */
    float dn_sq;                                       /* -1: each band's sub shaped v (1 + a) - a v^3 (its own 3rd harmonic of f/2: a synth sub's edge) */
    float hx;                                          /* the top band's octave: the input over tr_fc full-wave rectified, high-passed again (level) */
    float trim_db;                                     /* the wet's level at CHARACTER 100, against 0 (dB) */
    float dn_trim_db;                                  /* the -1's own (its voicing adds level) */
    float boost;                                       /* CHARACTER 50 is the tuning above (the POGs as measured); 100 is this many times it */
    float o2_gain;                                     /* OCT +2 at 100, of the bank's 2' */
} px_pog_tune_t;
extern px_pog_tune_t px_pog_tune;
void px_engine_init(px_engine *e, float sr);
void px_engine_set(px_engine *e, const px_preset_t *p);
/* v38: changes without clicks.
 * px_engine_change: what going from the engine's preset to p takes: PX_CH_NONE; PX_CH_KNOBS (settings and blocks on or
 *   off only: px_engine_knobs, between two blocks, no stop); PX_CH_FULL (another type or order: px_engine_set,
 *   the caller fading the output out and back in round it).
 * px_engine_knobs: the new settings glide in over ~23 ms, blocks switched on or off fade. Light (only the blocks whose
 *   settings changed are recomputed), so the audio side can call it at the start of a block.
 * px_engine_prepare: kept for the firmware's call; nothing is made ahead any more. */
enum { PX_CH_NONE, PX_CH_KNOBS, PX_CH_FULL };
int  px_engine_change(const px_engine *e, const px_preset_t *p);
void px_engine_knobs(px_engine *e, const px_preset_t *p);
/* v75: load shedding (the firmware's safeguard, firmware/px_audio.h). px_engine_heaviest: the block that costs the most of those playing (the gate
 * excepted), or -1. px_engine_shed: switches it off with the
 * usual fade, the preset (what the screen and the editor show) unchanged. It comes back when the block is switched or its type changed (px_engine_knobs),
 * when another preset is set, or at px_engine_unshed. e->shed is the set of shed blocks. */
int  px_engine_heaviest(const px_engine *e);
void px_engine_shed(px_engine *e, int b);
void px_engine_unshed(px_engine *e);
void px_engine_prepare(const px_engine *e, const px_preset_t *p);
void px_engine_process(px_engine *e, const float *in, float *out, int n);
enum { PX_PART_ALL };                  /* px_engine_part: the whole chain (the NAM stages are gone) */
void px_engine_part(px_engine *e, const float *in, float *out, int n, int part);
extern uint32_t (*px_clock)(void);      /* v38: set by the firmware: px_engine.pf counts each block's time */
#ifndef PX_WP4_ERB
#define PX_WP4_ERB 1                                  /* WP4 design B (engine/px_erb_par.h): default ON since the WP8 freeze (configuration 3); -DPX_WP4_ERB=0 builds the earlier cores (the simulator engine) */
#endif
#ifndef PX_WP4_CHECK
#define PX_WP4_CHECK 0                                /* WP4 on-device parity check (a research image only): CPU1 re-runs the single-core bank on sampled calls and compares */
#endif
#if PX_WP4_CHECK && !PX_WP4_ERB
#error "PX_WP4_CHECK needs PX_WP4_ERB"
#endif
#if PX_WP4_ERB
extern int (*px_wp4_fork)(void (*fn)(uint32_t), uint32_t arg);   /* the firmware's: hand a function to the second core (1 = taken) */
extern int (*px_wp4_join)(void);                                  /* ...and wait for it (0 done, < 0 it failed) */
extern uint32_t px_wp4_m;                                         /* the first band of the second core's range (of 26) */
typedef struct {                                                  /* the master's record of its last call and the counters (the firmware's E3 metrics and its split adaptation read it) */
    uint32_t a0[2], a1[2], j1[2];                                 /* per pass (0 = B1, 1 = B2): posted, the master's own range done, joined */
    uint32_t b0[2], b1[2];                                        /* the helper's start and end of the pass, as read at the join */
    uint32_t end, ns, fell, calls, posted;                        /* the end of the reduction; the call's bank steps; passes the master finished itself; calls; posts taken */
} px_wp4_stat_t;
extern px_wp4_stat_t px_wp4_stat;
#define PX_WP4_BANDS 36u                                          /* the bank's bands (px_erb.h ERB_P_BANDS; checked in px_erb_par.h) */
extern int px_wp4_on;                                             /* the engine runs as the master this block (CPU0): the bank may be shared */
int px_engine_wp4_wants(const px_engine *e);
void px_wp4_lane_b(uint32_t arg);
void px_bs_lane_b(uint32_t arg);                                  /* v107: the bank synths' second-core range (px_banksyn.h) */
extern uint32_t px_bs_m;
void px_eo_lane_b(uint32_t arg);                                  /* v107: OCT FUZZ's bank, the second core's range (px_erb_par.h) */
extern uint32_t px_eo_m;
#if PX_WP4_CHECK
void px_wp4_check_lane(uint32_t arg);
int px_wp4_chk_pending(void);                                     /* a sampled call was handed to the second core: join it (fm1_cpu1_wait), then take */
void px_wp4_chk_drop(void);                                       /* ... or forget it, when the join failed */
int px_wp4_chk_take(uint32_t *result);                            /* its verdict, once: mismatching output words | 1<<16 if the final state differs; 0xFFFFFFFF = discarded */
#endif
#endif

#ifndef OP_C2PROBE
#define OP_C2PROBE 0                                  /* WP4 contention probe (firmware/px_c2probe.h): research flag, off in the release */
#endif
#if OP_C2PROBE
void px_c2p_init(px_engine *e);                       /* private workload state; needs the engine's init done */
int  px_c2p_guard_ok(void);                           /* 1 = the guard words around the private blocks are intact */
void px_c2p_erb_chunk(const px_engine *e);            /* W0: 4 samples through a private ERB bank (e is only an address) */
void px_c2p_drive_chunk(void);                        /* W1: 8 samples through a private Fuzz Face clipper, oversampled */
#endif
#ifdef __cplusplus
}
#endif
#endif
