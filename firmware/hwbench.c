/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket research: hardware-arithmetic benchmark (OP_HWBENCH, test channel only; the shipped image is unchanged).
 *
 * Question: what do madd.f, fmin/fmax, `rep` hardware loops and the 16-bit SIMD multiply-accumulate buy on this
 * chip, on code shaped like our DSP, and are they numerically the same as the plain operations?
 *
 * Method. Every case is a function that works on 128 samples (the audio block). `reference` cases are the C that the
 * engine uses today (compiled -O2 like px_dsp.c); `variant` cases compute the same thing with px_hwops.h or with a
 * `rep` loop. The harness runs a variant and its reference on the same input from the same state and compares the
 * outputs bit for bit (mism = number of differing words, maxd = the largest absolute difference as a float), then times
 * the case with the core's cycle counter (C0_TL_CKCNTL, 0x1EEE218). All code and data are in RAM (the engine's audio path
 * is RAM code too). Phase A runs once at boot with interrupts still off (clean cycles); phase B (hwb_bg) runs a subset
 * from the main loop with the audio, USB and BLE interrupts live and checks that the results stay identical (register
 * clobbering and interrupt behaviour inside `rep` loops), keeping the minimum and maximum cycles.
 *
 * Results are read over USB MIDI by tools/research/hwbench.mjs (PING extras, 12 words per page).
 * Cycle counts are core clock cycles at the running clock; per-unit figures are computed on the host.
 * No UltraRig code is used here. */
#include <stdint.h>
#include "px_hwops.h"

#define RAMF __attribute__((section(".ram_text.hwb"), noinline))
#define CKCNT (*(volatile uint32_t *)0x10804u)   /* TIMER4, 24 MHz: the clock this firmware trusts. The core cycle counter (0x1EEE218) read as not moving on this chip (first run, 2026-12-03) */
#define N 128
#define REPS 24u

/* ---- results ---------------------------------------------------------------------------------------------------- */
#define HWB_HDR 8
#define HWB_MAXCASES 60
#define HWB_NW (HWB_HDR + 4 * HWB_MAXCASES + HWB_MAXCASES)    /* 308: the cases, then the slowest of the trials of each case; the reader pages it 12 words at a time (26 pages) */
#define HWB_TRIALS 7
uint32_t hwb_w[324];
static uint32_t ncase;

typedef union { float f; uint32_t u; } fu;
static inline __attribute__((always_inline)) uint32_t fbits(float f) { fu x; x.f = f; return x.u; }
static inline __attribute__((always_inline)) float bitsf(uint32_t u) { fu x; x.u = u; return x.f; }

/* ---- data ------------------------------------------------------------------------------------------------------- */
static uint32_t seed = 12345u;
static inline __attribute__((always_inline)) uint32_t rnd(void) { seed = seed * 1664525u + 1013904223u; return seed; }
static inline __attribute__((always_inline)) float rndf(void) { return (float)((int32_t)rnd() >> 8) * (1.0f / 8388608.0f); }   /* -1..1 */

static float xs[N + 64] __attribute__((aligned(8)));     /* -1..1  (the extra tail: the FIR looks 32 samples back/ahead) */
static float xb[N + 64] __attribute__((aligned(8)));     /* second input */
static float xw[N] __attribute__((aligned(8)));          /* -6..6: half of it outside the tanh range */
static float xi[N] __attribute__((aligned(8)));          /* -2..2: inside the clamp range */
static float o[N] __attribute__((aligned(8)));           /* output */
static float tb[260] __attribute__((aligned(8)));        /* interpolation table */
static float hr[32] __attribute__((aligned(8)));         /* FIR coefficients (reversed so both walk upward) */
static float big[1024] __attribute__((aligned(8)));
static float big_lo[1024] __attribute__((aligned(8), section(".bss.lo.hwb")));
static float pp[16], qq[16];
static volatile float ga = 0.99937f, gb = 0.0011f, gm = 0.37f, gk = 0.0123f, gg = 0.7071f;   /* "runtime" constants */
static int16_t xq0[N + 64] __attribute__((aligned(8))), xq1[N + 64] __attribute__((aligned(8)));   /* Q15 input, and shifted by one sample */
static int16_t hq[32] __attribute__((aligned(8)));
static int32_t qref[N];
static float qout[N];
static int32_t qouti[N];

/* biquad: a low-pass, bounded for any input */
static const float BQ[5] = {0.0046f, 0.0092f, 0.0046f, -1.7990f, 0.8174f};
/* all-pass section coefficients */
static const float APC[3] = {0.1241f, 0.4377f, 0.7124f};

/* ---- the primitives under test ------------------------------------------------------------------------------------ */
static inline __attribute__((always_inline)) float tanh_ref(float x)               /* = px_tanh (engine/px_dsp.c) */
{
    if (x < -3.0f) return -1.0f;
    if (x > 3.0f) return 1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
static inline __attribute__((always_inline)) float tanh_clamp(float x)             /* the same curve with a branch-free clamp */
{
    x = px_clampf(x, -3.0f, 3.0f);
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/* ===== isolated instruction cases ======================================================================================= */
RAMF static void k_chain_c(void)      { float a = ga, b = gb, x = 0.5f; for (int i = 0; i < 32; i++) { x = x * a + b; x = x * a + b; x = x * a + b; x = x * a + b; x = x * a + b; x = x * a + b; x = x * a + b; x = x * a + b; } o[0] = x; }
RAMF static void k_chain_madd(void)   { float a = ga, b = gb, x = 0.5f; for (int i = 0; i < 32; i++) { x = px_madd(b, x, a); x = px_madd(b, x, a); x = px_madd(b, x, a); x = px_madd(b, x, a); x = px_madd(b, x, a); x = px_madd(b, x, a); x = px_madd(b, x, a); x = px_madd(b, x, a); } o[0] = x; }
RAMF static void k_acc_c(void)        { float acc = 0.0f; for (int i = 0; i < 256; i += 4) { acc += pp[i & 15] * qq[i & 15]; acc += pp[(i + 1) & 15] * qq[(i + 1) & 15]; acc += pp[(i + 2) & 15] * qq[(i + 2) & 15]; acc += pp[(i + 3) & 15] * qq[(i + 3) & 15]; } o[0] = acc; }
RAMF static void k_acc_madd(void)     { float acc = 0.0f; for (int i = 0; i < 256; i += 4) { acc = px_madd(acc, pp[i & 15], qq[i & 15]); acc = px_madd(acc, pp[(i + 1) & 15], qq[(i + 1) & 15]); acc = px_madd(acc, pp[(i + 2) & 15], qq[(i + 2) & 15]); acc = px_madd(acc, pp[(i + 3) & 15], qq[(i + 3) & 15]); } o[0] = acc; }
RAMF static void k_ind4_c(void)       { float a = ga, b = gb, x0 = 0.1f, x1 = 0.2f, x2 = 0.3f, x3 = 0.4f; for (int i = 0; i < 64; i++) { x0 = x0 * a + b; x1 = x1 * a + b; x2 = x2 * a + b; x3 = x3 * a + b; } o[0] = x0; o[1] = x1; o[2] = x2; o[3] = x3; }
RAMF static void k_ind4_madd(void)    { float a = ga, b = gb, x0 = 0.1f, x1 = 0.2f, x2 = 0.3f, x3 = 0.4f; for (int i = 0; i < 64; i++) { x0 = px_madd(b, x0, a); x1 = px_madd(b, x1, a); x2 = px_madd(b, x2, a); x3 = px_madd(b, x3, a); } o[0] = x0; o[1] = x1; o[2] = x2; o[3] = x3; }

/* clamps: branches against fmin/fmax, on data that crosses the limits (wide) and data that never does (in range) */
RAMF static void k_clamp_br_wide(void) { for (int i = 0; i < N; i++) { float x = xw[i]; if (x < -3.0f) x = -3.0f; if (x > 3.0f) x = 3.0f; o[i] = x; } }
RAMF static void k_clamp_mm_wide(void) { for (int i = 0; i < N; i++) o[i] = px_clampf(xw[i], -3.0f, 3.0f); }
RAMF static void k_clamp_br_in(void)   { for (int i = 0; i < N; i++) { float x = xi[i]; if (x < -3.0f) x = -3.0f; if (x > 3.0f) x = 3.0f; o[i] = x; } }
RAMF static void k_clamp_mm_in(void)   { for (int i = 0; i < N; i++) o[i] = px_clampf(xi[i], -3.0f, 3.0f); }

/* loop control: the same multiply, three ways to loop */
RAMF static void k_scale_c(void)      { float g = gg; for (int i = 0; i < N; i++) o[i] = xs[i] * g; }
RAMF static void k_scale_rep(void)
{
    const float *p = xs; float *q = o; float t, g = gg;
    for (int c = 0; c < 4; c++)
        __asm__ volatile("rep 32 {\n\t%0 = [%1++=4]\n\t%0 = %0 * %3 (f)\n\t[%2++=4] = %0\n\t}" : "=&r"(t), "+r"(p), "+r"(q) : "r"(g) : "memory");
}
RAMF static void k_scale_unr4(void)   { float g = gg; for (int i = 0; i < N; i += 4) { float a = xs[i], b = xs[i + 1], c = xs[i + 2], d = xs[i + 3]; o[i] = a * g; o[i + 1] = b * g; o[i + 2] = c * g; o[i + 3] = d * g; } }

/* mixing / crossfade: a + (b - a) * m */
RAMF static void k_mix_c(void)        { float m = gm; for (int i = 0; i < N; i++) o[i] = xs[i] + (xb[i] - xs[i]) * m; }
RAMF static void k_mix_madd(void)     { float m = gm; for (int i = 0; i < N; i++) o[i] = px_madd(xs[i], xb[i] - xs[i], m); }
RAMF static void k_mix_rep(void)
{
    const float *p = xs, *r = xb; float *q = o; float a, b, m = gm;
    for (int c = 0; c < 4; c++)
        __asm__ volatile("rep 32 {\n\t%0 = [%2++=4]\n\t%1 = [%3++=4]\n\t%1 = %1 - %0 (f)\n\t%0 += %1 * %5 (f)\n\t[%4++=4] = %0\n\t}"
                         : "=&r"(a), "=&r"(b), "+r"(p), "+r"(r), "+r"(q) : "r"(m) : "memory");
}

/* linear interpolation of a table read at a moving fractional position (delay taps, wavetables, pitch) */
RAMF static void k_interp_c(void)     { float ph = 3.7f, inc = 0.3711f; for (int i = 0; i < N; i++) { int k = (int)ph; float fr = ph - (float)k; o[i] = tb[k] + (tb[k + 1] - tb[k]) * fr; ph += inc; } }
RAMF static void k_interp_madd(void)  { float ph = 3.7f, inc = 0.3711f; for (int i = 0; i < N; i++) { int k = (int)ph; float fr = ph - (float)k; o[i] = px_madd(tb[k], tb[k + 1] - tb[k], fr); ph += inc; } }

/* envelope follower: env += (|x| - env) * k */
RAMF static void k_env_c(void)        { float env = 0.0f, k = gk; for (int i = 0; i < N; i++) { float x = xs[i]; float a = x < 0.0f ? -x : x; env = env + (a - env) * k; o[i] = env; } }
RAMF static void k_env_madd(void)     { float env = 0.0f, k = gk; for (int i = 0; i < N; i++) { float a = bitsf(fbits(xs[i]) & 0x7FFFFFFFu); env = px_madd(env, a - env, k); o[i] = env; } }

/* biquad (the engine's bq_run, transposed direct form II) */
RAMF static void k_biquad_c(void)
{
    float z1 = 0.0f, z2 = 0.0f; const float b0 = BQ[0], b1 = BQ[1], b2 = BQ[2], a1 = BQ[3], a2 = BQ[4];
    for (int i = 0; i < N; i++) { float x = xs[i]; float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; o[i] = y; }
}
RAMF static void k_biquad_madd(void)    /* same operation order, so the same bits */
{
    float z1 = 0.0f, z2 = 0.0f; const float b0 = BQ[0], b1 = BQ[1], b2 = BQ[2], a1 = BQ[3], a2 = BQ[4];
    for (int i = 0; i < N; i++) {
        float x = xs[i];
        float y = px_madd(z1, b0, x);                    /* z1 + b0*x  (= b0*x + z1) */
        float t = px_msub(b1 * x, a1, y);                /* b1*x - a1*y */
        z1 = t + z2;
        z2 = px_msub(b2 * x, a2, y);
        o[i] = y;
    }
}
RAMF static void k_biquad_madd2(void)   /* madd and two samples per pass */
{
    float z1 = 0.0f, z2 = 0.0f; const float b0 = BQ[0], b1 = BQ[1], b2 = BQ[2], a1 = BQ[3], a2 = BQ[4];
    for (int i = 0; i < N; i += 2) {
        float x = xs[i], y = px_madd(z1, b0, x), t = px_msub(b1 * x, a1, y);
        z1 = t + z2; z2 = px_msub(b2 * x, a2, y); o[i] = y;
        x = xs[i + 1]; y = px_madd(z1, b0, x); t = px_msub(b1 * x, a1, y);
        z1 = t + z2; z2 = px_msub(b2 * x, a2, y); o[i + 1] = y;
    }
}

/* one all-pass half-band section: t = (a - y0) * c + x0; x0 = a; y0 = t */
RAMF static void k_ap1_c(void)        { float x0 = 0.0f, y0 = 0.0f, c = APC[0]; for (int i = 0; i < N; i++) { float a = xs[i]; float t = (a - y0) * c + x0; x0 = a; y0 = t; o[i] = t; } }
RAMF static void k_ap1_madd(void)     { float x0 = 0.0f, y0 = 0.0f, c = APC[0]; for (int i = 0; i < N; i++) { float a = xs[i]; float t = px_madd(x0, a - y0, c); x0 = a; y0 = t; o[i] = t; } }
RAMF static void k_ap1_rep(void)
{
    const float *p = xs; float *q = o; float a, d, u, x0 = 0.0f, y0 = 0.0f, c = APC[0];
    for (int k = 0; k < 4; k++)
        __asm__ volatile("rep 32 {\n\t%0 = [%5++=4]\n\t%1 = %0 - %4 (f)\n\t%2 = %3\n\t%2 += %1 * %7 (f)\n\t%3 = %0\n\t%4 = %2\n\t[%6++=4] = %2\n\t}"
                         : "=&r"(a), "=&r"(d), "=&r"(u), "+r"(x0), "+r"(y0), "+r"(p), "+r"(q) : "r"(c) : "memory");
}
/* three sections in a chain (the half-band filters' hb_br3) */
RAMF static void k_ap3_c(void)
{
    float x0 = 0, x1 = 0, x2 = 0, y0 = 0, y1 = 0, y2 = 0; const float c0 = APC[0], c1 = APC[1], c2 = APC[2];
    for (int i = 0; i < N; i++) {
        float a = xs[i], t;
        t = (a - y0) * c0 + x0; x0 = a; y0 = t; a = t;
        t = (a - y1) * c1 + x1; x1 = a; y1 = t; a = t;
        t = (a - y2) * c2 + x2; x2 = a; y2 = t; o[i] = t;
    }
}
RAMF static void k_ap3_madd(void)
{
    float x0 = 0, x1 = 0, x2 = 0, y0 = 0, y1 = 0, y2 = 0; const float c0 = APC[0], c1 = APC[1], c2 = APC[2];
    for (int i = 0; i < N; i++) {
        float a = xs[i], t;
        t = px_madd(x0, a - y0, c0); x0 = a; y0 = t; a = t;
        t = px_madd(x1, a - y1, c1); x1 = a; y1 = t; a = t;
        t = px_madd(x2, a - y2, c2); x2 = a; y2 = t; o[i] = t;
    }
}
RAMF static void k_ap3_madd2(void)      /* madd and two samples per pass */
{
    float x0 = 0, x1 = 0, x2 = 0, y0 = 0, y1 = 0, y2 = 0; const float c0 = APC[0], c1 = APC[1], c2 = APC[2];
    for (int i = 0; i < N; i += 2) {
        for (int j = 0; j < 2; j++) {
            float a = xs[i + j], t;
            t = px_madd(x0, a - y0, c0); x0 = a; y0 = t; a = t;
            t = px_madd(x1, a - y1, c1); x1 = a; y1 = t; a = t;
            t = px_madd(x2, a - y2, c2); x2 = a; y2 = t; o[i + j] = t;
        }
    }
}

/* the soft clipper's curve (px_tanh) on data that crosses the limits */
RAMF static void k_tanh_c(void)       { for (int i = 0; i < N; i++) o[i] = tanh_ref(xw[i]); }
RAMF static void k_tanh_mm(void)      { for (int i = 0; i < N; i++) o[i] = tanh_clamp(xw[i]); }
RAMF static void k_tanh_in_c(void)    { for (int i = 0; i < N; i++) o[i] = tanh_ref(xi[i] * 0.5f); }
RAMF static void k_tanh_in_mm(void)   { for (int i = 0; i < N; i++) o[i] = tanh_clamp(xi[i] * 0.5f); }

/* 32-tap FIR, 128 outputs = 4096 multiply-accumulates (hr reversed: both walk upward) */
RAMF static void k_fir_c(void)        { for (int n = 0; n < N; n++) { float acc = 0.0f; for (int k = 0; k < 32; k++) acc += hr[k] * xs[n + k]; o[n] = acc; } }
RAMF static void k_fir_madd(void)     { for (int n = 0; n < N; n++) { float acc = 0.0f; for (int k = 0; k < 32; k++) acc = px_madd(acc, hr[k], xs[n + k]); o[n] = acc; } }
RAMF static void k_fir_madd4(void)    /* four accumulators: breaks the add chain, changes the summation order (not bit-identical) */
{
    for (int n = 0; n < N; n++) {
        float a0 = 0, a1 = 0, a2 = 0, a3 = 0;
        for (int k = 0; k < 32; k += 4) { a0 = px_madd(a0, hr[k], xs[n + k]); a1 = px_madd(a1, hr[k + 1], xs[n + k + 1]); a2 = px_madd(a2, hr[k + 2], xs[n + k + 2]); a3 = px_madd(a3, hr[k + 3], xs[n + k + 3]); }
        o[n] = (a0 + a1) + (a2 + a3);
    }
}
RAMF static void k_fir_rep(void)       /* the inner 32 taps as one hardware loop (same order: bit-identical) */
{
    for (int n = 0; n < N; n++) {
        const float *h = hr, *x = xs + n; float a, b, acc = 0.0f;
        __asm__ volatile("rep 32 {\n\t%0 = [%2++=4]\n\t%1 = [%3++=4]\n\t%4 += %0 * %1 (f)\n\t}" : "=&r"(a), "=&r"(b), "+r"(h), "+r"(x), "+r"(acc) :: "memory");
        o[n] = acc;
    }
}
/* the same filter in Q15 on the SIMD multiply-accumulate: two products per instruction (each lane accumulates alone) */
static inline __attribute__((always_inline)) long long mac2(long long acc, uint32_t x, uint32_t h) { __asm__("%0 += sum(%1.h,%1.l *|* %2.h,%2.l) (s)" : "+r"(acc) : "r"(x), "r"(h)); return acc; }
RAMF static void k_fir_q15(void)
{
    const uint32_t *hw = (const uint32_t *)hq;
    for (int n = 0; n < N; n++) {
        const uint32_t *xw_ = (const uint32_t *)((n & 1) ? (xq1 + (n - 1)) : (xq0 + n));
        long long acc = 0;
        for (int j = 0; j < 16; j++) acc = mac2(acc, xw_[j], hw[j]);
        qref[n] = (int32_t)acc + (int32_t)(acc >> 32);        /* lane sums: low word the even lane, high word the odd lane */
    }
}
RAMF static void k_fir_q15_ref(void)   /* plain C on the same integers */
{
    for (int n = 0; n < N; n++) { int64_t acc = 0; for (int k = 0; k < 32; k++) acc += (int32_t)xq0[n + k] * (int32_t)hq[k]; qouti[n] = (int32_t)acc; qout[n] = (float)qouti[n]; }
}

/* memory access: loads one at a time and in pairs, strides, two RAM regions */
RAMF static void k_sum1(void)         { float s0 = 0, s1 = 0; for (int i = 0; i < 1024; i += 2) { s0 += big[i]; s1 += big[i + 1]; } o[0] = s0 + s1; }
RAMF static void k_sum_pair(void)
{
    float s0 = 0, s1 = 0; const float *p = big;
    for (int i = 0; i < 1024; i += 2) { union { long long v; float f[2]; } u; __asm__ volatile("%0 = d[%1+0]" : "=r"(u.v) : "r"(p) : "memory"); s0 += u.f[0]; s1 += u.f[1]; p += 2; }
    o[0] = s0 + s1;
}
RAMF static void k_stride1(void)      { float s = 0; for (int i = 0; i < N; i++) s += big[i]; o[0] = s; }
RAMF static void k_stride2(void)      { float s = 0; for (int i = 0; i < N; i++) s += big[2 * i]; o[0] = s; }
RAMF static void k_stride4(void)      { float s = 0; for (int i = 0; i < N; i++) s += big[4 * i]; o[0] = s; }
RAMF static void k_sum_lo(void)       { float s0 = 0, s1 = 0; for (int i = 0; i < 1024; i += 2) { s0 += big_lo[i]; s1 += big_lo[i + 1]; } o[0] = s0 + s1; }

/* register pressure: ten live accumulators updated with madd (does the compiler's allocation survive the asm?) */
RAMF static void k_press_c(void)
{
    float a0 = 0, a1 = 0, a2 = 0, a3 = 0, a4 = 0, a5 = 0, a6 = 0, a7 = 0, a8 = 0, a9 = 0;
    for (int i = 0; i < N; i++) { float v = xs[i]; a0 += v * pp[0]; a1 += v * pp[1]; a2 += v * pp[2]; a3 += v * pp[3]; a4 += v * pp[4]; a5 += v * pp[5]; a6 += v * pp[6]; a7 += v * pp[7]; a8 += v * pp[8]; a9 += v * pp[9]; }
    o[0] = a0; o[1] = a1; o[2] = a2; o[3] = a3; o[4] = a4; o[5] = a5; o[6] = a6; o[7] = a7; o[8] = a8; o[9] = a9;
}
RAMF static void k_press_madd(void)
{
    float a0 = 0, a1 = 0, a2 = 0, a3 = 0, a4 = 0, a5 = 0, a6 = 0, a7 = 0, a8 = 0, a9 = 0;
    for (int i = 0; i < N; i++) { float v = xs[i]; a0 = px_madd(a0, v, pp[0]); a1 = px_madd(a1, v, pp[1]); a2 = px_madd(a2, v, pp[2]); a3 = px_madd(a3, v, pp[3]); a4 = px_madd(a4, v, pp[4]); a5 = px_madd(a5, v, pp[5]); a6 = px_madd(a6, v, pp[6]); a7 = px_madd(a7, v, pp[7]); a8 = px_madd(a8, v, pp[8]); a9 = px_madd(a9, v, pp[9]); }
    o[0] = a0; o[1] = a1; o[2] = a2; o[3] = a3; o[4] = a4; o[5] = a5; o[6] = a6; o[7] = a7; o[8] = a8; o[9] = a9;
}

/* ---- the case table ------------------------------------------------------------------------------------------------- */
typedef void (*kfn)(void);
typedef struct { kfn f; int ref; uint16_t nout; uint8_t integer; } hcase;   /* ref: index of the case to compare with (-1: none); integer: compare qref */
enum {
    C_CHAIN_C, C_CHAIN_MADD, C_ACC_C, C_ACC_MADD, C_IND4_C, C_IND4_MADD,
    C_CLAMP_BR_W, C_CLAMP_MM_W, C_CLAMP_BR_I, C_CLAMP_MM_I,
    C_SCALE_C, C_SCALE_REP, C_SCALE_UNR4,
    C_MIX_C, C_MIX_MADD, C_MIX_REP,
    C_INTERP_C, C_INTERP_MADD, C_ENV_C, C_ENV_MADD,
    C_BQ_C, C_BQ_MADD, C_BQ_MADD2,
    C_AP1_C, C_AP1_MADD, C_AP1_REP, C_AP3_C, C_AP3_MADD, C_AP3_MADD2,
    C_TANH_C, C_TANH_MM, C_TANHI_C, C_TANHI_MM,
    C_FIR_C, C_FIR_MADD, C_FIR_MADD4, C_FIR_REP, C_FIR_Q15, C_FIR_Q15_REF,
    C_SUM1, C_SUMPAIR, C_STRIDE1, C_STRIDE2, C_STRIDE4, C_SUMLO,
    C_PRESS_C, C_PRESS_MADD,
    C_NCASE
};
static const hcase CASES[C_NCASE] = {
    {k_chain_c, -1, 1, 0}, {k_chain_madd, C_CHAIN_C, 1, 0}, {k_acc_c, -1, 1, 0}, {k_acc_madd, C_ACC_C, 1, 0}, {k_ind4_c, -1, 4, 0}, {k_ind4_madd, C_IND4_C, 4, 0},
    {k_clamp_br_wide, -1, N, 0}, {k_clamp_mm_wide, C_CLAMP_BR_W, N, 0}, {k_clamp_br_in, -1, N, 0}, {k_clamp_mm_in, C_CLAMP_BR_I, N, 0},
    {k_scale_c, -1, N, 0}, {k_scale_rep, C_SCALE_C, N, 0}, {k_scale_unr4, C_SCALE_C, N, 0},
    {k_mix_c, -1, N, 0}, {k_mix_madd, C_MIX_C, N, 0}, {k_mix_rep, C_MIX_C, N, 0},
    {k_interp_c, -1, N, 0}, {k_interp_madd, C_INTERP_C, N, 0}, {k_env_c, -1, N, 0}, {k_env_madd, C_ENV_C, N, 0},
    {k_biquad_c, -1, N, 0}, {k_biquad_madd, C_BQ_C, N, 0}, {k_biquad_madd2, C_BQ_C, N, 0},
    {k_ap1_c, -1, N, 0}, {k_ap1_madd, C_AP1_C, N, 0}, {k_ap1_rep, C_AP1_C, N, 0}, {k_ap3_c, -1, N, 0}, {k_ap3_madd, C_AP3_C, N, 0}, {k_ap3_madd2, C_AP3_C, N, 0},
    {k_tanh_c, -1, N, 0}, {k_tanh_mm, C_TANH_C, N, 0}, {k_tanh_in_c, -1, N, 0}, {k_tanh_in_mm, C_TANHI_C, N, 0},
    {k_fir_c, -1, N, 0}, {k_fir_madd, C_FIR_C, N, 0}, {k_fir_madd4, C_FIR_C, N, 0}, {k_fir_rep, C_FIR_C, N, 0}, {k_fir_q15, C_FIR_Q15_REF, N, 1}, {k_fir_q15_ref, -1, N, 2},
    {k_sum1, -1, 1, 0}, {k_sum_pair, C_SUM1, 1, 0}, {k_stride1, -1, 1, 0}, {k_stride2, -1, 1, 0}, {k_stride4, -1, 1, 0}, {k_sum_lo, -1, 1, 0},
    {k_press_c, -1, 10, 0}, {k_press_madd, C_PRESS_C, 10, 0},
};
_Static_assert(C_NCASE <= HWB_MAXCASES, "raise HWB_MAXCASES");

static float refbuf[HWB_MAXCASES][8];                  /* the first outputs of each reference, for the bit compare (words 0..7) */
static uint32_t ref_all[N];                            /* the whole output of the reference being compared */

RAMF static uint32_t cycles_of(kfn f, uint32_t reps)
{
    uint32_t t0 = CKCNT;
    for (uint32_t r = 0; r < reps; r++) f();
    return CKCNT - t0;
}
RAMF static void nothing(void) { }

RAMF static void init_data(void)
{
    for (int i = 0; i < N + 64; i++) { xs[i] = rndf(); xb[i] = rndf(); }
    for (int i = 0; i < N; i++) { xw[i] = 6.0f * rndf(); xi[i] = 2.0f * rndf(); }
    for (int i = 0; i < 260; i++) tb[i] = rndf();
    for (int i = 0; i < 32; i++) hr[i] = 0.04f * rndf();
    for (int i = 0; i < 1024; i++) { big[i] = rndf(); big_lo[i] = rndf(); }
    for (int i = 0; i < 16; i++) { pp[i] = rndf(); qq[i] = rndf(); }
    for (int i = 0; i < N + 64; i++) { int16_t v = (int16_t)(xs[i] * 16000.0f); xq0[i] = v; }
    for (int i = 0; i < N + 63; i++) xq1[i] = xq0[i + 1];          /* xq1[k] = xq0[k + 1]: pointer (xq1 + n - 1) is xq0 + n for odd n */
    for (int i = 0; i < 32; i++) hq[i] = (int16_t)(hr[i] * 32767.0f * 4.0f);
}

/* hq is the Q15 form of hr (times 4: the lane sums stay inside 32 bits: 16 products of at most 16000 * 5243) */
RAMF void hwb_edge(void);

RAMF void hwb_run_all(void)
{
    uint32_t k;
    for (k = 0; k < HWB_NW; k++) hwb_w[k] = 0;
    init_data();
    {   /* the counter must be moving for any of this to mean anything */
        uint32_t a = CKCNT; for (volatile int i = 0; i < 2000; i++) { }
        hwb_w[1] = (CKCNT != a) ? 1u : 0u;
    }
    uint32_t base = cycles_of(nothing, REPS) / REPS;       /* one call of an empty function: the harness's own cost */
    hwb_w[2] = base;
    hwb_w[3] = C_NCASE;
    for (int c = 0; c < C_NCASE; c++) {
        const hcase *h = &CASES[c];
        uint32_t mism = 0, maxd = 0, chk = 0;
        /* (1) outputs */
        for (int i = 0; i < N; i++) o[i] = 0.0f;
        for (int i = 0; i < N; i++) qref[i] = 0;
        h->f();
        uint32_t nout = h->nout;
        if (h->integer == 1) { for (uint32_t i = 0; i < nout; i++) chk ^= (uint32_t)qref[i] + i; }
        else if (h->integer == 2) { for (uint32_t i = 0; i < nout; i++) chk ^= (uint32_t)qouti[i] + i; }
        else for (uint32_t i = 0; i < nout; i++) chk ^= fbits(o[i]) + i;
        if (h->ref >= 0) {
            kfn rf = CASES[h->ref].f;
            if (h->integer == 1) {              /* Q15: against the integer-valued reference in qout (plain C) */
                for (int i = 0; i < N; i++) ref_all[i] = (uint32_t)qref[i];
                rf();
                float md = 0.0f;
                for (uint32_t i = 0; i < nout; i++) {
                    if ((int32_t)ref_all[i] != qouti[i]) mism++;
                    float d = (float)((int32_t)((uint32_t)ref_all[i] - (uint32_t)qouti[i])); if (d < 0) d = -d; if (d > md) md = d;
                }
                maxd = fbits(md);
            } else {
                for (uint32_t i = 0; i < nout; i++) ref_all[i] = fbits(o[i]);
                for (int i = 0; i < N; i++) o[i] = 0.0f;
                rf();
                float md = 0.0f;
                for (uint32_t i = 0; i < nout; i++) {
                    if (ref_all[i] != fbits(o[i])) mism++;
                    float d = bitsf(ref_all[i]) - o[i]; if (d < 0) d = -d; if (d > md) md = d;
                }
                maxd = fbits(md);
            }
        }
        /* (2) time */
        uint32_t cyc = 0xFFFFFFFFu, cmx = 0;
        for (int t = 0; t < HWB_TRIALS; t++) { uint32_t x = cycles_of(h->f, REPS); if (x < cyc) cyc = x; if (x > cmx) cmx = x; }
        hwb_w[HWB_HDR + 4 * HWB_MAXCASES + c] = cmx;                 /* the slowest trial (the fastest is in word 0) */
        hwb_w[HWB_HDR + 4 * c + 0] = cyc;                  /* REPS calls (the host subtracts REPS * base) */
        hwb_w[HWB_HDR + 4 * c + 1] = mism;
        hwb_w[HWB_HDR + 4 * c + 2] = maxd;
        hwb_w[HWB_HDR + 4 * c + 3] = chk;
    }
    (void)refbuf;
    hwb_edge();
    hwb_w[0] = 0x48574231u;                                /* "HWB1" */
}

/* ===== edge and random equivalence of the primitives themselves ======================================================= */
#define EDGE_N 24
static uint32_t edge_vals[EDGE_N];
static inline __attribute__((always_inline)) int isnanb(uint32_t u) { return (u & 0x7F800000u) == 0x7F800000u && (u & 0x007FFFFFu); }
static inline __attribute__((always_inline)) int same_or_nan(uint32_t a, uint32_t b) { return a == b || (isnanb(a) && isnanb(b)); }

RAMF void hwb_edge(void)
{
    static const uint32_t E[EDGE_N] = {
        0x00000000u, 0x80000000u, 0x00000001u, 0x80000001u, 0x007FFFFFu, 0x00800000u, 0x80800000u, 0x3F800000u, 0xBF800000u, 0x40400000u,
        0x33800000u, 0x3F7FFFFFu, 0x3F800001u, 0x7F7FFFFFu, 0xFF7FFFFFu, 0x7F800000u, 0xFF800000u, 0x7FC00000u, 0x1E3CE508u, 0x5E0A0000u,
        0x3DCCCCCDu, 0xC0490FDBu, 0x00FFFFFFu, 0x4B800000u };
    uint32_t i, j, k, mm_madd = 0, mm_msub = 0, nan_madd = 0, mm_min = 0, mm_max = 0, nan_min = 0, nan_max = 0, nanflags = 0;
    for (i = 0; i < EDGE_N; i++) edge_vals[i] = E[i];
    for (i = 0; i < EDGE_N; i++) for (j = 0; j < EDGE_N; j++) for (k = 0; k < EDGE_N; k++) {
        float a = bitsf(E[i]), b = bitsf(E[j]), c = bitsf(E[k]);
        volatile float p = a * b;
        uint32_t m = fbits(px_madd(c, a, b)), r = fbits(c + p);
        uint32_t s = fbits(px_msub(c, a, b)), q = fbits(c - p);
        if (!same_or_nan(m, r)) mm_madd++; else if (m != r) nan_madd++;
        if (!same_or_nan(s, q)) mm_msub++;
    }
    for (i = 0; i < EDGE_N; i++) for (j = 0; j < EDGE_N; j++) {
        float a = bitsf(E[i]), b = bitsf(E[j]);
        uint32_t mn = fbits(px_fminf(a, b)), mx = fbits(px_fmaxf(a, b));
        volatile float vmin = a < b ? a : b, vmax = a > b ? a : b;       /* the C ternary, no NaN rule */
        int an = isnanb(E[i]), bn = isnanb(E[j]);
        if (an || bn) {                                                   /* record the NaN rule: bit0 fmin(NaN,x) returns x, bit1 fmin(x,NaN) returns x, bit2/3 the same for fmax */
            if (an && !bn && mn == E[j]) nanflags |= 1u;
            if (bn && !an && mn == E[i]) nanflags |= 2u;
            if (an && !bn && mx == E[j]) nanflags |= 4u;
            if (bn && !an && mx == E[i]) nanflags |= 8u;
            nan_min++; nan_max++;
            continue;
        }
        /* -0 and +0 compare equal: the choice between them is the one place two correct forms may differ */
        if (mn != fbits(vmin) && !((mn & 0x7FFFFFFFu) == 0 && (fbits(vmin) & 0x7FFFFFFFu) == 0)) mm_min++;
        if (mx != fbits(vmax) && !((mx & 0x7FFFFFFFu) == 0 && (fbits(vmax) & 0x7FFFFFFFu) == 0)) mm_max++;
    }
    {   /* random bit patterns (every exponent) and random normal-range values (exponent +-40) */
        uint32_t mm_rb = 0, mm_rn = 0, mm_rs = 0, n;
        for (n = 0; n < 40000; n++) {
            uint32_t ua = rnd(), ub = rnd(), uc = rnd();
            float a = bitsf(ua), b = bitsf(ub), c = bitsf(uc);
            volatile float p = a * b;
            if (!same_or_nan(fbits(px_madd(c, a, b)), fbits(c + p))) mm_rb++;
            if (!same_or_nan(fbits(px_msub(c, a, b)), fbits(c - p))) mm_rs++;
            a = bitsf((ua & 0x807FFFFFu) | ((87u + (ub & 63u)) << 23)); b = bitsf((ub & 0x807FFFFFu) | ((87u + (uc & 63u)) << 23)); c = bitsf((uc & 0x807FFFFFu) | ((87u + (ua & 63u)) << 23));
            p = a * b;
            if (fbits(px_madd(c, a, b)) != fbits(c + p)) mm_rn++;
        }
        hwb_w[HWB_HDR + 4 * (HWB_MAXCASES - 1) + 0] = mm_rb; hwb_w[HWB_HDR + 4 * (HWB_MAXCASES - 1) + 1] = mm_rn;
        hwb_w[HWB_HDR + 4 * (HWB_MAXCASES - 1) + 2] = mm_rs; hwb_w[HWB_HDR + 4 * (HWB_MAXCASES - 1) + 3] = 40000u;
    }
    {   /* slots 58 and 59: edge results */
        uint32_t *e = &hwb_w[HWB_HDR + 4 * (HWB_MAXCASES - 3)];
        e[0] = mm_madd; e[1] = mm_msub; e[2] = nan_madd; e[3] = EDGE_N * EDGE_N * EDGE_N;
        e = &hwb_w[HWB_HDR + 4 * (HWB_MAXCASES - 2)];
        e[0] = mm_min; e[1] = mm_max; e[2] = nanflags; e[3] = EDGE_N * EDGE_N;
    }
    (void)nan_min; (void)nan_max;
}

/* ===== phase B: the same kernels with the interrupts live ================================================================ */
static struct { uint32_t runs, mism, cmin, cmax, last; uint32_t exp[8]; uint8_t have; } bg;
RAMF static uint32_t bg_sig(void)       /* a signature of the outputs of the accelerated variants */
{
    uint32_t s = 0, i;
    k_biquad_madd(); for (i = 0; i < N; i++) s = s * 31u + fbits(o[i]);
    k_ap1_rep();     for (i = 0; i < N; i++) s = s * 31u + fbits(o[i]);
    k_mix_rep();     for (i = 0; i < N; i++) s = s * 31u + fbits(o[i]);
    k_tanh_mm();     for (i = 0; i < N; i++) s = s * 31u + fbits(o[i]);
    k_press_madd();  for (i = 0; i < 10; i++) s = s * 31u + fbits(o[i]);
    return s;
}
RAMF void hwb_bg(void)
{
    uint32_t sig = bg_sig();
    uint32_t t0 = CKCNT; k_fir_rep(); uint32_t c = CKCNT - t0;
    uint32_t fsig = 0; for (int i = 0; i < N; i++) fsig = fsig * 31u + fbits(o[i]);
    uint32_t both = sig ^ (fsig * 0x9E3779B1u);
    if (!bg.have) { bg.exp[0] = both; bg.have = 1; bg.cmin = 0xFFFFFFFFu; }
    else {
        if (both != bg.exp[0]) bg.mism++;
        if (c < bg.cmin) bg.cmin = c;
        if (c > bg.cmax) bg.cmax = c;
    }
    bg.runs++;
    hwb_w[4] = bg.runs; hwb_w[5] = bg.mism; hwb_w[6] = bg.cmin; hwb_w[7] = bg.cmax;
}
