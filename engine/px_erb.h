/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket engine: the ERB octave bank (POLY OCTAVE HQ, OCT FUZZ, ORGAN).
 * v98: split out of px_dsp.c, which includes it at this point (one translation unit, as before): it uses px_dsp.c's tools
 * above the include and is not a header to include anywhere else. */
#pragma once
/* HQ octave (and v49 note tracker) analysis: complex band-pass filters (Noga's transform of the cookbook low-pass,
 * Thuillier's phase scaling; docs/research/POLYPHONIC-PITCH-RESEARCH.md). v49: 29 bands from 60 Hz, each ERB_S0 + ERB_SC x
 * its centre from the next and ERB_WIDTH of that wide, at a quarter of the rate after two half-band stages
 * (docs/archive/NOTE-TRACKING.md). The coefficients
 * depend only on the rate: shared by every engine and every user (PITCH, SYN, the tracker), each with its own state. */
#define ERB_LOW   60.0f                                /* the first band's centre (Hz) */
#define ERB_S0    37.5f                                /* the spacing to the next band: ERB_S0 + ERB_SC x centre (Hz) */
#define ERB_SC    0.04f
#define ERB_WIDTH 0.8f                                 /* bandwidth, of the spacing */
static px_erb_band erb_band[PX_ERB_BANDS];
static float erb_hb[8], erb_fc[PX_ERB_BANDS], erb_bw[PX_ERB_BANDS], erb_rate;
/* v62 (poly-test): the octave voices get their own bank, 26 bands 60 Hz + 2% apart and 0.7 of the spacing wide
 * (docs/archive/OCTAVE-LAYOUT-v62.md: less added wobble, faster low notes); the note tracker keeps erb_band */
#define ERB_O_BANDS 26
#define ERB_O_S0    60.0f
#define ERB_O_SC    0.02f
#ifndef ERB_O_WIDTH
#define ERB_O_WIDTH 0.7f
#endif
static px_erb_band erb_oband[ERB_O_BANDS];
static float erb_ofc[ERB_O_BANDS];
/* v98: what erb_bank worked out per band at every sample, once per rate: the bands under the 2' and 2 2/3' limits
 * (erb_ofc rises), and each band's -24 floor ((0.25 fc - 30) 0.1, at most 1; 0: the band takes no part) */
static int erb_o_up2_n, erb_o_up3_n;
static float erb_o_floor2[ERB_O_BANDS];
/* v98 POG OCTAVE HQ's own, finer layout: 46 bands from 60 Hz, 20 Hz + 3 % apart (at 100 Hz 23 Hz, POLY OCTAVE HQ's 62): fewer
 * partials of a chord share a band, so the +1 no longer warbles (a major third's off-octave energy -17.7 dB, -1.4 in the
 * 26 bands; docs/research/POG-OCTAVE.md 4b); its notes build up more slowly (half level ~30 ms on a low E, 13 in the 26) */
#ifndef ERB_P_BANDS
#define ERB_P_BANDS 36                              /* v98 round 4: 46 -> 36 for DSP load (the upper bands further apart, 20 Hz + 5 %) */
#define ERB_P_SC    0.05f
#endif
#define ERB_P_S0    20.0f
#ifndef ERB_P_WIDTH
#define ERB_P_WIDTH 0.7f
#endif
static px_erb_band erb_pband[ERB_P_BANDS];
static float erb_pfc[ERB_P_BANDS], erb_p_floor2[ERB_P_BANDS];
static float erb_p_w1[ERB_P_BANDS], erb_p_w2[ERB_P_BANDS];   /* v98 round 3: the +1's and +2's per-band weights (the top bands lifted) */
static int erb_p_up2_n, erb_p_up3_n;
/* WP9 LN-1 (host experiment, default off): LOWEST OCTAVE HQ's own layout, fine at the low end and coarse above, so the lowest-note rule
 * (low_sel) can tell E2 from B2: in the 26-band layout they sit in ADJACENT bands and the rule leaves the adjacent band out of `below`.
 * PX_LOW_LAYOUT 0 = LOWEST OCTAVE HQ runs on erb_oband as before (bit-exact); 1 = on this layout (the rest of the bank is untouched). */
#ifndef PX_LOW_LAYOUT
#define PX_LOW_LAYOUT 0
#endif
#if PX_LOW_LAYOUT
#ifndef ERB_L_BANDS                                    /* the WP9 winner (docs/research/WP9-LOWEST-NOTE.md): 26 bands (the same cost as erb_oband), 30 Hz + 6 % apart (at 80 Hz 35 Hz: E2 and B2 two bands apart), 1.3 x the spacing wide */
#define ERB_L_BANDS 26
#define ERB_L_S0    30.0f
#define ERB_L_SC    0.06f
#endif
#ifndef ERB_L_WIDTH
#define ERB_L_WIDTH 1.3f
#endif
#ifndef ERB_L_LOW
#define ERB_L_LOW   60.0f                              /* the first band's centre (Hz) */
#endif
#ifndef LOW_SEL_MIN
#define LOW_SEL_MIN 0.2f                               /* WP9 LN-2: the threshold of the lowest-note rule (0.1 as shipped) */
#endif
#ifndef LOW_ADJ_X
#define LOW_ADJ_X 1                                    /* WP9 LN-2: the adjacent band counts in `below` at a quarter */
#define LOW_ADJ_W 0.25f
#endif
_Static_assert(ERB_L_BANDS <= PX_ERB_OBANDS, "state arrays hold PX_ERB_OBANDS bands");
static px_erb_band erb_lband[ERB_L_BANDS];
static float erb_lfc[ERB_L_BANDS], erb_l_floor2[ERB_L_BANDS];
static int erb_l_up2_n, erb_l_up3_n;
#endif
#define ERB_FULL  ((float)ERB_O_BANDS)
#ifndef PX_UP_STAB
#define PX_UP_STAB 1                                   /* v98: 0 = POLY / LOWEST OCTAVE HQ's +1 as before v98 */
#endif
#ifndef ERB_UP_GEO
#define ERB_UP_GEO 0
#endif
#ifndef ERB_UP_ATTACK
#define ERB_UP_ATTACK  0.02f                           /* v98: the steadied +1's level follower, 4.5 ms up, */
#define ERB_UP_RELEASE 0.0018f                         /* 50 ms down, at 11.025 kHz */
#endif
#ifndef ERB_UP_TRIM
#define ERB_UP_TRIM    0.88f                           /* (its level as the plain +1's: the follower's peaks read ~1 dB high) */
#endif
#define ERB_UP2_TOP 1250.0f                            /* the 2' from the bands under this (their fourfold under the rate's limit) */
#ifndef POG_W1_K
#define POG_W1_K 0.6f
#define POG_W1_F0 600.0f
#define POG_W2_K 1.5f
#define POG_W2_F0 400.0f
#endif
#ifndef LOW_SEL_MIN
#define LOW_SEL_MIN 0.1f
#endif
#ifndef LOW_MAKEUP
#define LOW_MAKEUP 2.8f                                /* v73: +9 dB at RANGE 1 */
#endif
#ifndef PX_LOWEST_HQ_GAIN
#define PX_LOWEST_HQ_GAIN 1.4f                         /* Synth2: LOWEST OCTAVE HQ's own octave-down gain, on top of LOW_MAKEUP (not shared with POLY OCTAVE HQ) */
#endif
#ifndef PX_POLY_RANGE_MAKEUP
#define PX_POLY_RANGE_MAKEUP 0.196f                 /* POLY OCTAVE HQ: the -1's make-up exponent as RANGE cuts (0 = none): the measured drop is about 1.7 dB per ln step of RANGE */
#endif
#ifndef PX_POLY_RANGE_LIFT
#define PX_POLY_RANGE_LIFT 9.0f                     /* POLY OCTAVE HQ: dB added to the -1 once RANGE is engaged (LOWEST OCTAVE HQ's level), full by RANGE 90 */
#endif
#ifndef LOW_RANGE_BOOST
#define LOW_RANGE_BOOST 0.7f                           /* Synth2: LOWEST OCTAVE HQ extra make-up at RANGE 1 (x1.7, +4.6 dB) */
#endif
#ifndef LOW_ADJ_X
#define LOW_ADJ_X 0                                    /* WP9 LN-2 (a): 1 = the adjacent band counts in `below` at LOW_ADJ_W (0 = the rule as shipped) */
#endif
#ifndef LOW_ADJ_W
#define LOW_ADJ_W 0.0f
#endif
#ifndef LOW_TRANS_X
#define LOW_TRANS_X 0                                  /* WP9 LN-2 (b): 1 = the ramp between LOW_T0 and LOW_T1 (x low_sel) instead of 1 and 2 */
#endif
#ifndef LOW_T0
#define LOW_T0 1.0f
#define LOW_T1 2.0f
#endif
#ifndef LOW_ATTACK
#define LOW_ATTACK  0.06f                              /* v73: 1.5 ms at 11.025 kHz */
#define LOW_RELEASE 0.0018f                            /* v73: 50 ms */
#endif
static void erb_layout(px_erb_band *band, float *fc, float *bw, int n, float s0, float sc, float width, float rate, float first)
{
    float center = first;
    for (int i = 0; i < n; ++i, center += s0 + sc * center) {
        const float omega = PI_F * width * (s0 + sc * center) / rate;
        const float a0 = 1.0f / (1.0f + 0.70710678f * sinf(omega));
        const float half_sine = sinf(0.5f * omega);
        const float b0 = a0 * half_sine * half_sine;
        const float a1 = -2.0f * cosf(omega) * a0, a2 = 2.0f * a0 - 1.0f;
        const float phase = 2.0f * PI_F * center / rate;
        const float c = cosf(phase), s = sinf(phase);
        const float c2 = c * c - s * s, s2 = 2.0f * c * s;
        fc[i] = center; if (bw) bw[i] = width * (s0 + sc * center);
        band[i] = (px_erb_band){ b0, {2.0f * b0 * c, 2.0f * b0 * s},
                                 {b0 * c2, b0 * s2}, {a1 * c, a1 * s}, {a2 * c2, a2 * s2} };
    }
}
static void erb_prepare(px_engine *e)
{
    const float rate = e->sr * 0.25f;
    if (erb_rate == rate) return;
    erb_layout(erb_band, erb_fc, erb_bw, PX_ERB_BANDS, ERB_S0, ERB_SC, ERB_WIDTH, rate, ERB_LOW);
    erb_layout(erb_oband, erb_ofc, NULL, ERB_O_BANDS, ERB_O_S0, ERB_O_SC, ERB_O_WIDTH, rate, ERB_LOW);
    erb_o_up2_n = erb_o_up3_n = 0;
    for (int i = 0; i < ERB_O_BANDS; ++i) {
        if (erb_ofc[i] < ERB_UP2_TOP) erb_o_up2_n = i + 1;
        if (erb_ofc[i] < 1800.0f) erb_o_up3_n = i + 1;
        const float floor2 = (0.25f * erb_ofc[i] - 30.0f) * 0.1f;
        erb_o_floor2[i] = floor2 > 0.0f ? (floor2 < 1.0f ? floor2 : 1.0f) : 0.0f;
    }
    erb_layout(erb_pband, erb_pfc, NULL, ERB_P_BANDS, ERB_P_S0, ERB_P_SC, ERB_P_WIDTH, rate, ERB_LOW);
    erb_p_up2_n = erb_p_up3_n = 0;
    for (int i = 0; i < ERB_P_BANDS; ++i) {
        if (erb_pfc[i] < ERB_UP2_TOP) erb_p_up2_n = i + 1;
        if (erb_pfc[i] < 1800.0f) erb_p_up3_n = i + 1;
        const float floor2 = (0.25f * erb_pfc[i] - 30.0f) * 0.1f;
        erb_p_floor2[i] = floor2 > 0.0f ? (floor2 < 1.0f ? floor2 : 1.0f) : 0.0f;
        /* v98 round 3: high notes lose their upper partials (the bank stops at 2.1 kHz, the +2 at ERB_UP2_TOP): the top bands
         * lifted so a note's octaves keep their level up the neck */
        const float a1 = (erb_pfc[i] - POG_W1_F0) * (1.0f / (2100.0f - POG_W1_F0)), a2 = (erb_pfc[i] - POG_W2_F0) * (1.0f / (ERB_UP2_TOP - POG_W2_F0));
        erb_p_w1[i] = 1.0f + POG_W1_K * (a1 < 0.0f ? 0.0f : a1 > 1.0f ? 1.0f : a1);
        erb_p_w2[i] = 1.0f + POG_W2_K * (a2 < 0.0f ? 0.0f : a2 > 1.0f ? 1.0f : a2);
    }
#if PX_LOW_LAYOUT
    erb_layout(erb_lband, erb_lfc, NULL, ERB_L_BANDS, ERB_L_S0, ERB_L_SC, ERB_L_WIDTH, rate, ERB_L_LOW);
    erb_l_up2_n = erb_l_up3_n = 0;
    for (int i = 0; i < ERB_L_BANDS; ++i) {
        if (erb_lfc[i] < ERB_UP2_TOP) erb_l_up2_n = i + 1;
        if (erb_lfc[i] < 1800.0f) erb_l_up3_n = i + 1;
        const float floor2 = (0.25f * erb_lfc[i] - 30.0f) * 0.1f;
        erb_l_floor2[i] = floor2 > 0.0f ? (floor2 < 1.0f ? floor2 : 1.0f) : 0.0f;
    }
#endif
    for (int i = 0; i < 8; ++i) {
        const float offset = (float)(2 * i + 1);
        const float window = 0.54f + 0.46f * cosf(2.0f * PI_F * offset / 30.0f);
        erb_hb[i] = (i & 1 ? -window : window) / (PI_F * offset);
    }
    erb_rate = rate;
}

#ifndef PX_ERB_HB_REP
#define PX_ERB_HB_REP 1                                /* O1: the half-band FIR as an eight-pass hardware repeat on the pedal (PI32v2 only: the host always runs the C loop, so host tests
                                                          cannot validate it; the on-target kernel comparison does); 0 = the C loop on the pedal too, the reference path */
#endif
static inline float erb_halfband(const float *samples, unsigned pos, const float *coeff)
{
    float y = 0.5f * samples[(pos - 15) & 31];
#if defined(__PI32V2__) && PX_ERB_HB_REP
    /* Keep both wrapped indices out of the hardware repeat body. Each row lists
     * the symmetric tap pairs in the scalar accumulation order. */
#define ERB_HB_PAIR(pos, offset) (((pos) - 15u + (offset)) & 31u), (((pos) - 15u - (offset)) & 31u)
#define ERB_HB_ROW(pos) { ERB_HB_PAIR(pos, 1u), ERB_HB_PAIR(pos, 3u), ERB_HB_PAIR(pos, 5u), ERB_HB_PAIR(pos, 7u), \
                          ERB_HB_PAIR(pos, 9u), ERB_HB_PAIR(pos, 11u), ERB_HB_PAIR(pos, 13u), ERB_HB_PAIR(pos, 15u) }
    static const uint8_t offsets[32][16] = {
        ERB_HB_ROW(0u),  ERB_HB_ROW(1u),  ERB_HB_ROW(2u),  ERB_HB_ROW(3u),
        ERB_HB_ROW(4u),  ERB_HB_ROW(5u),  ERB_HB_ROW(6u),  ERB_HB_ROW(7u),
        ERB_HB_ROW(8u),  ERB_HB_ROW(9u),  ERB_HB_ROW(10u), ERB_HB_ROW(11u),
        ERB_HB_ROW(12u), ERB_HB_ROW(13u), ERB_HB_ROW(14u), ERB_HB_ROW(15u),
        ERB_HB_ROW(16u), ERB_HB_ROW(17u), ERB_HB_ROW(18u), ERB_HB_ROW(19u),
        ERB_HB_ROW(20u), ERB_HB_ROW(21u), ERB_HB_ROW(22u), ERB_HB_ROW(23u),
        ERB_HB_ROW(24u), ERB_HB_ROW(25u), ERB_HB_ROW(26u), ERB_HB_ROW(27u),
        ERB_HB_ROW(28u), ERB_HB_ROW(29u), ERB_HB_ROW(30u), ERB_HB_ROW(31u),
    };
#undef ERB_HB_ROW
#undef ERB_HB_PAIR
    const uint8_t *indices = offsets[pos & 31];
    float a, b, weight;
    unsigned forward, reverse;
    __asm__ volatile(
        "rep 8 {\n\t"
        "%0 = b[%5++=1]\n\t"
        "%1 = b[%5++=1]\n\t"
        "%2 = [%8+%0<<2]\n\t"
        "%3 = [%8+%1<<2]\n\t"
        "%4 = [%6++=4]\n\t"
        "%2 = %2 + %3 (f)\n\t"
        "%7 += %4 * %2 (f)\n\t"
        "}"
        : "=&r"(forward), "=&r"(reverse), "=&r"(a), "=&r"(b), "=&r"(weight), "+&r"(indices), "+&r"(coeff), "+&r"(y)
        : "r"(samples)
        : "memory");
#else
    for (unsigned i = 0; i < 8; ++i) {
        const unsigned offset = 2 * i + 1;
        y += coeff[i] * (samples[(pos - 15 + offset) & 31] + samples[(pos - 15 - offset) & 31]);
    }
#endif
    return y;
}

#ifndef POG_PK_LO
#define POG_PK_LO 0.1f
#endif
#ifndef POG_PK_HI
#define POG_PK_HI 0.3f
#endif
#ifndef ERB_UP_CAP
#define ERB_UP_CAP 1.5f
#endif
static inline float erb_inverse_root(float power)
{
    union { float f; uint32_t u; } root = { .f = power };
    root.u = 0x5f3759dfu - (root.u >> 1);
    float inv = root.f;
    inv *= 1.5f - (0.5f * power * inv) * inv;
    inv *= 1.5f - (0.5f * power * inv) * inv;
    return inv;
}

/* the bank at 11.025 kHz: one sample in, the octaves out, mixed by their levels: up (+12), down (-12) and, v49, up2
 * (+24: CHURCH ORGAN HQ's 2', phase x4, from the bands below ERB_UP2_TOP, whose fourfold stays under the rate's limit) */
#include "px_erb_host.h"                               /* v98: the host-only experiment hooks (tools/research); nothing on the pedal */
/* v98: the voice switches read once (state's floats could alias the band state it writes, so they were read again for
 * every band), the per-band limits from erb_prepare's tables; FULL = 0: a build without the 2', the 2 2/3' and the -24 */
#ifndef POLY2_GATE_ENV
#define POLY2_GATE_ENV 0.02f                           /* v104: the RANGE gate's band level smoothing, per bank step */
#endif
#ifndef POLY2_GATE_SENSE
#define POLY2_GATE_SENSE 0.3f                          /* v104: a band counts as sounding above this share of the loudest band (the lowest such is the note) */
#endif
#ifndef POLY2_GATE_FADE
#define POLY2_GATE_FADE 0.005f                         /* v104: the RANGE gate's fade, per bank step (about 20 ms) */
#endif
PX_AINL static inline float erb_bank_t(px_erb_octave *state, float x, float up, float down, float up2, float range, const int FULL,
                                      const int STAB, float *upo, const int SPLIT)
{   /* v98: SPLIT (POG OCTAVE HQ) runs over its own finer layout; the rest over POLY OCTAVE HQ's (constants: the same code as before) */
    /* v104 POLY OCTAVE 2 RANGE gate: while the lowest sounding band is below the cut, the bands above the cut are restored
     * (so a kept note keeps its harmonics); a chord takes its cut notes' bands back with it. Uses low_env (unused on this path). */
    const int gate = SPLIT && range < (float)ERB_P_BANDS;
    int low_next = -1; float top_next = 0.0f;
    const float gate_on = gate ? state->gate_on : 0.0f, gate_top = state->gate_top;
#if PX_LOW_LAYOUT
    const int lowl = !SPLIT && state->low_sel > 0.0f;  /* WP9 LN-1: LOWEST OCTAVE HQ on its own layout */
    const px_erb_band *const bands = SPLIT ? erb_pband : lowl ? erb_lband : erb_oband;
    const float *const floor2s = SPLIT ? erb_p_floor2 : lowl ? erb_l_floor2 : erb_o_floor2;
    const int nb = SPLIT ? ERB_P_BANDS : lowl ? ERB_L_BANDS : ERB_O_BANDS, up2n = SPLIT ? erb_p_up2_n : lowl ? erb_l_up2_n : erb_o_up2_n,
              up3n = SPLIT ? erb_p_up3_n : lowl ? erb_l_up3_n : erb_o_up3_n;
#else
    const px_erb_band *const bands = SPLIT ? erb_pband : erb_oband;
    const float *const floor2s = SPLIT ? erb_p_floor2 : erb_o_floor2;
    const int nb = SPLIT ? ERB_P_BANDS : ERB_O_BANDS, up2n = SPLIT ? erb_p_up2_n : erb_o_up2_n, up3n = SPLIT ? erb_p_up3_n : erb_o_up3_n;
#endif
    float raised = 0.0f, lowered = 0.0f, raised2 = 0.0f;
    float lowered2 = 0.0f, raised3 = 0.0f, mid8 = 0.0f;
    float below = 0.0f, neighbour = 0.0f;              /* v73: the level of the bands under this one (bar the next) */
    const float sel = state->low_sel, up3 = state->up3, down2 = state->down2, mid8w = state->mid8;
    const int use_up2 = FULL && up2 != 0.0f, use_up3 = FULL && up3 != 0.0f, use_down2 = FULL && down2 != 0.0f;
    const int use_sel = sel > 0.0f, use_down = down != 0.0f;
    for (int i = 0; i < nb; ++i) {
        const px_erb_band *b = &bands[i];
        const float real = b->b0 * x + state->z1[i].r;
        const float imag = state->z1[i].i;
        state->z1[i].r = b->b1.r * x - (b->a1.r * real - b->a1.i * imag) + state->z2[i].r;
        state->z1[i].i = b->b1.i * x - (b->a1.r * imag + b->a1.i * real) + state->z2[i].i;
        state->z2[i].r = b->b2.r * x - (b->a2.r * real - b->a2.i * imag);
        state->z2[i].i = b->b2.i * x - (b->a2.r * imag + b->a2.i * real);

        /* Phase doubling is Re(z² / |z|). For phase halving, track the
         * square root's sign across each crossing of the negative real axis. */
        const float rr = real * real, ii = imag * imag, power = rr + ii + 1e-24f;
        const float inv = erb_inverse_root(power);
        float g = 1.0f;
        if (use_sel) {                              /* v73: the lowest sounding band (Roland EP3929910B1's rule): a
                                                          band with much more level under it (bar its neighbour) is muted */
            float *env = &state->low_env[i];
            const float lvl = power * inv;             /* |z| */
            *env += (lvl - *env) * (lvl > *env ? LOW_ATTACK : LOW_RELEASE);
            const float den = *env + 1e-12f, se = sel * den;
#if LOW_ADJ_X
            const float bl = below + LOW_ADJ_W * neighbour;   /* WP9 LN-2: the adjacent band at a fractional weight */
#else
            const float bl = below;
#endif
#if LOW_TRANS_X
            { const float r = bl / den;                        /* WP9 LN-2: the ramp from LOW_T0 sel (full) to LOW_T1 sel (blocked) */
              g = r <= LOW_T0 * sel ? 1.0f : (r >= LOW_T1 * sel ? 0.0f : (LOW_T1 * sel - r) / ((LOW_T1 - LOW_T0) * sel)); }
#else
            if (bl < 0.5f * se) g = 1.0f;             /* v98: clear of the ramp (by a factor of 2 either side: the same */
            else if (bl > 4.0f * se) g = 0.0f;        /* answer as the division's), no division */
            else {
                const float r = bl / den;
                g = r < sel ? 1.0f : (r > 2.0f * sel ? 0.0f : 2.0f - r / sel);
            }
#endif
            below += neighbour; neighbour = *env;
        }
        ERB_HOST_COHERE(i, power);
        float wst = 0.0f, c2 = 0.0f;                              /* (STAB: the smoothed level, for the +1 and, in POG, the other upper voices) */
        if (STAB) {                                    /* v98: the +1 steadied: |z| cos 2a, with |z| the band's smoothed level
                                                          (the beating of two partials in one band no longer flutters it: on an A
                                                          major chord 1.40 dB of level flutter, 2.51 before; the -1 is untouched) */
            float *ue = &state->up_env[i];
            const float lvl = power * inv, prev = *ue;
            *ue += (lvl - prev) * (lvl > prev ? ERB_UP_ATTACK : ERB_UP_RELEASE);
#if ERB_UP_GEO
            const float g2 = *ue * lvl;                 /* the geometric mean of the smoothed and the instant level: it dips with a dying band */
            const float w = g2 > 0.0f ? g2 * erb_inverse_root(g2) * ERB_UP_TRIM : 0.0f;
#else
            float w = *ue * ERB_UP_TRIM;
            if (w > ERB_UP_CAP * lvl) w = ERB_UP_CAP * lvl;   /* v98: a dying band (its phase gone to noise) no longer
                                                          plays at its old level for 50 ms: the crackle */
#endif
            c2 = (rr - ii) * inv * inv;                 /* cos 2a, shared with POG's other voices */
            raised += w * c2;
            wst = w;
        } else
            raised += ERB_HOST_W(cohere) (rr - ii) * inv;
        if (STAB && SPLIT) {                           /* v98 POG: the 4th, 3rd and 1st multiples at the smoothed level too, |z| cos k a
                                                          -> w cos k a (with the instant level they beat on chords: the warble) */
            /* v98: from cos a and cos 2a (cos 4a = 2 cos²2a - 1, cos 3a = cos a (2 cos 2a - 1)): fewer multiplies */
            const float wc = wst * real * inv;         /* w cos a */
            raised += wst * c2 * (state->pg1[i] - 1.0f);   /* v98 round 3: the peak rule and the lift (pog_weights) */
            if (use_up2 && i < up2n) raised2 += state->pg2[i] * wst * (2.0f * c2 * c2 - 1.0f);
            if (use_up3 && i < up3n) raised3 += wc * (2.0f * c2 - 1.0f);
            mid8 += wc;
        } else {
        if (use_up2 && i < up2n) {     /* v49: Re(z⁴) / |z|³, two octaves up */
            const float d = rr - ii;
            raised2 += (d * d - 4.0f * rr * ii) * inv * inv * inv;
        }
        if (use_up3 && i < up3n) raised3 += real * (rr - 3.0f * ii) * inv * inv;   /* ORGAN: Re(z³) / |z|², the 2 2/3' */
        mid8 += real;                                  /* ORGAN: the band itself, the 8' */
        }
        const unsigned negative = imag < 0.0f;
        unsigned phase = state->half_phase[i];
        /* v64: two octaves down, |z| cos((a + 2 pi k) / 4): k counts the crossings of the negative real axis modulo 4
         * (tools/research/sub2_proto.c); a band whose -24 would sound under 35 Hz fades out (a low E's 20.6 Hz) */
        if (real < 0.0f && (phase & 1) != negative) state->quarter[i] = (uint8_t)((state->quarter[i] + (negative ? 1 : 3)) & 3);
        if (use_down2) {
            const float floor2 = floor2s[i];
            if (floor2 > 0.0f) {
                const unsigned k = state->quarter[i];
                const float hc = 0.5f + 0.5f * real * inv;
                const float h = hc > 0.0f ? hc * erb_inverse_root(hc + 1e-30f) : 0.0f;
                const float qc = 0.5f + 0.5f * ((k & 1) ? -h : h);
                const float qa = qc > 0.0f ? qc * erb_inverse_root(qc + 1e-30f) : 0.0f;
                const float sign = k == 0 ? 1.0f : k == 2 ? -1.0f : ((k == 1) == (negative != 0) ? 1.0f : -1.0f);
                lowered2 += power * inv * sign * qa * floor2;
            }
        }
        if (real < 0.0f && (phase & 1) != negative) phase ^= 2;
        state->half_phase[i] = (uint8_t)((phase & 2) | negative);
        /* Taper the octave-down band mix around the selected input pitch.
         * Keep phase history for every band while the dial moves. */
        float weight = range + 0.5f - (float)i;
        if (gate) {
            float *he = &state->low_env[i];
            const float lvl = power * inv;
            *he += (lvl - *he) * POLY2_GATE_ENV;
            top_next = *he > top_next ? *he : top_next;
            if (low_next < 0 && *he > POLY2_GATE_SENSE * gate_top) low_next = i;
            const float tw = weight < 0.0f ? 0.0f : weight > 1.0f ? 1.0f : weight;
            weight = tw + gate_on * (1.0f - tw);
        }
        if (g < 1.0f) weight = weight < g ? weight : g;
        ERB_HOST_SIG(real * g);
        if (use_down && weight > 0.0f) {
            /* |z| cos(arg(z)/2), evaluated without a per-band division. */
            const float half_cosine_squared = 0.5f + 0.5f * real * inv;
            const float squared = half_cosine_squared > 0.0f ? power * half_cosine_squared + 1e-30f : 1e-30f;
            float sample = squared * erb_inverse_root(squared);
            if (SPLIT) sample *= 1.0f + state->pog_dsq * (1.0f - half_cosine_squared);   /* v98 POG: |z| (u (1 + a) - a u^3), u^2 = hc */
            if (weight < 1.0f) sample *= weight;
            ERB_HOST_SAMPLE(sample, i, cohere);
            lowered += (phase & 2) ? -sample : sample;
        }
    }
    if (gate) {                                        /* v104: the cut test is the lowest band's position against the cut's (no margin: a band above it is cut) */
        const float kept = state->gate_low >= 0 && (float)state->gate_low < range ? 1.0f : 0.0f;
        state->gate_on += (kept - state->gate_on) * POLY2_GATE_FADE;
        state->gate_top = top_next; state->gate_low = low_next;
    }
    if (SPLIT) {                                       /* v98 POG OCTAVE HQ: the upper voices apart from the lower, for their voicing */
        *upo = up * raised * ERB_GAIN_UP + up2 * raised2 * ERB_GAIN_UP2 + up3 * raised3 * 0.55f + mid8w * mid8;
        return down * lowered * ERB_GAIN_DOWN + down2 * lowered2 * ERB_GAIN_DOWN2;
    }
    return up * raised * ERB_GAIN_UP + down * lowered * ERB_GAIN_DOWN + up2 * raised2 * ERB_GAIN_UP2
         + down2 * lowered2 * ERB_GAIN_DOWN2 + up3 * raised3 * 0.55f + mid8w * mid8;
}
static inline float pog_bq(const float *c, float *z, float x)   /* a biquad, coefficients apart from the state (bq_run's form) */
{
    const float y = c[0] * x + z[0];
    z[0] = c[1] * x - c[3] * y + z[1];
    z[1] = c[2] * x - c[4] * y;
    return y;
}
static inline void pog_weights(px_erb_octave *state)
{   /* v98 round 3 POG OCTAVE HQ: a band well under a neighbour holds mostly that neighbour's partial (its phase is a mix: the
     * +1's and +2's intermodulation), so its upper voices fade out between POG_PK_LO and POG_PK_HI of the louder neighbour's level
     * (a quiet chord note in its own band stays: tested at -12 dB); times the per-band lift. Six bands per sample in turn (each
     * every 0.7 ms: the levels move over ms), none under 1e-6 (no work on near-silence) */
    unsigned i = state->pk_i;
    for (int n = 0; n < 6; ++n) {
        const float l = i > 0 ? state->up_env[i - 1] : 0.0f, r = i + 1 < ERB_P_BANDS ? state->up_env[i + 1] : 0.0f;
        const float nbv = l > r ? l : r, u = state->up_env[i];
        float gp = 1.0f;
        if (nbv > 1e-6f && u < POG_PK_HI * nbv)
            gp = u <= POG_PK_LO * nbv ? 0.0f : (u - POG_PK_LO * nbv) * erb_inverse_root(nbv * nbv) * (1.0f / (POG_PK_HI - POG_PK_LO));
        state->pg1[i] = gp * erb_p_w1[i]; state->pg2[i] = gp * erb_p_w2[i];
        i = i + 1 < ERB_P_BANDS ? i + 1 : 0;
    }
    state->pk_i = (uint8_t)i;
}
#if PX_WP4_CHECK                                       /* WP4's on-device parity check: the single-core bank also runs on a private copy of the state (px_erb_par.h) */
extern px_erb_octave *const px_wp4_shadow_st;
#define ERB_IS_PITCH(e, s) ((s) == &(e)->erb_pitch || (s) == px_wp4_shadow_st)
#else
#define ERB_IS_PITCH(e, s) ((s) == &(e)->erb_pitch)
#endif
static PX_HOT float erb_bank(const px_engine *e, px_erb_octave *state, float x, float up, float down, float up2, float range)
{
    const int stab = ERB_IS_PITCH(e, state) && (up != 0.0f || e->pog.on) ? e->up_stab : 0;   /* (v98: POG's follower always runs: OCT +2
                                                          alone is steadied too, and a voice turned on finds a current level) */
    if (ERB_IS_PITCH(e, state) && e->pog.on) {         /* v98 POG OCTAVE HQ: the +1 enriched by the input's own multiples (the 1st,
                                                          3rd and 4th, from each band: what the POGs add, ~25 dB under the octave),
                                                          then each voice through its own voicing; the -1 made as POLY OCTAVE HQ's */
        state->up3 = e->pog.h3 * up; state->mid8 = e->pog.h1 * up; state->pog_dsq = e->pog.dsq;
        pog_weights(state);
        float upo;
        const float u2 = e->pog.h4 * up + e->pog.o2;  /* the 4th multiple: CHARACTER's share, and OCT +2 */
        const float rng = e->pog.ranged ? range : (float)ERB_P_BANDS;   /* POLY OCTAVE 2's RANGE: the band taper, as POLY OCTAVE HQ's; POG OCTAVE HQ: every band */
        const float dn = stab ? erb_bank_t(state, x, up, down, u2, rng, 1, 1, &upo, 1)
                              : erb_bank_t(state, x, up, down, u2, rng, 1, 0, &upo, 1);
        upo = pog_bq(e->pog.eq[2], state->pog_z[2], pog_bq(e->pog.eq[1], state->pog_z[1], pog_bq(e->pog.eq[0], state->pog_z[0], upo)));
        const float lo = pog_bq(e->pog.eq[4], state->pog_z[4], pog_bq(e->pog.eq[3], state->pog_z[3], dn)) * e->pog.dtrim;
        return (upo + lo) * e->pog.trim;
    }
    if (up2 == 0.0f && state->up3 == 0.0f && state->down2 == 0.0f) {
        if (stab) return erb_bank_t(state, x, up, down, 0.0f, range, 0, 1, 0, 0);
        return erb_bank_t(state, x, up, down, 0.0f, range, 0, 0, 0, 0);
    }
    if (stab) return erb_bank_t(state, x, up, down, up2, range, 1, 1, 0, 0);
    return erb_bank_t(state, x, up, down, up2, range, 1, 0, 0, 0);
}

/* one 44.1 kHz sample in, the octave voices (mixed by their levels) out: down to 11.025 kHz in two half-band stages,
 * the bank, and back up */
#define ERB_IDLE 64                                    /* v49: (the halfband tails are 32 samples) */
static PX_HOT float erb_octaves2(const px_engine *e, px_erb_octave *state, float input, float up, float down, float up2, float range)
{
    /* v49: with every voice at zero (STRINGS HQ with OCT at 0, say) the bank's output is silent: once its tail is out
     * the bank rests and its state is cleared. A voice turned up again starts from silence and builds up with the
     * bands (their own ~10-17 ms), so it fades in rather than stepping in on stale filter state. */
    if (up == 0.0f && down == 0.0f && up2 == 0.0f && state->down2 == 0.0f && state->up3 == 0.0f && state->mid8 == 0.0f && state->pog_o2 == 0.0f) {
        if (state->idle >= ERB_IDLE) return 0.0f;
        if (++state->idle == ERB_IDLE) { memset(state, 0, sizeof *state); state->idle = ERB_IDLE; return 0.0f; }
    } else state->idle = 0;
    const unsigned pos = state->pos;
    state->input[pos] = input;
    if ((pos & 1) == 0) {                              /* 22.05 kHz */
        const unsigned p2 = state->pos2;
        state->in2[p2] = erb_halfband(state->input, pos, erb_hb);
        if ((p2 & 1) == 0)                             /* 11.025 kHz: the bank */
            state->up2[p2] = erb_bank(e, state, erb_halfband(state->in2, p2, erb_hb), up, down, up2, range);
        /* back up to 22.05 kHz (the odd slots of up2 stay zero: their centre tap alone) */
        state->up[pos] = (p2 & 1) ? state->up2[(p2 - 15) & 31] : 2.0f * erb_halfband(state->up2, p2, erb_hb);
        state->pos2 = (p2 + 1) & 31;
    }
    state->pos = (pos + 1) & 31;
    /* The upsampler's odd samples need only the centre tap. Its even samples
     * use the surrounding taps. The odd history slots stay zero. */
    ERB_HOST_DUCK(state, input, pos);
    if (pos & 1) return state->up[(pos - 15) & 31];
    return 2.0f * erb_halfband(state->up, pos, erb_hb);
}
static inline float erb_octaves(const px_engine *e, px_erb_octave *state, float input, float up, float down, float range)
{ return erb_octaves2(e, state, input, up, down, 0.0f, range); }

#ifndef PX_WP4_ERB
#define PX_WP4_ERB 1                                   /* WP4 design B (docs/research/WP4-IMPLEMENTATION.md): the bank's bands on two cores; default ON since the WP8 freeze (configuration 3) */
#endif
#if PX_WP4_ERB
#include "px_erb_par.h"
#endif
