/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket X — hardware-math diagnostic (test channel only, -DOP_HWMATH_DIAG). Research branch research/wl82-math.
 *
 * Measures what the FFT / vector block at 0x1EE0400 really does on this chip, using only documented job layouts
 * (docs/HARDWARE-HANDBOOK.md section 6, docs/research/WL82-MATH-CAPABILITIES.md). It never sends an unknown opcode.
 * Run once from app_main after lcd_init, before the audio starts. The results stay in RAM and are read after the normal boot over
 * USB: node tools/research/hwd_read.mjs (the editor protocol's DIAG request, paged). The screen only says it is done.
 *
 * Safety:
 *  - every wait is bounded (40 ms of TIMER4); on a timeout CON is cleared and the remaining HW tests are skipped;
 *  - buffers have guard words, checked after every job; the stack is painted and its high-water mark reported;
 *  - a .noinit flag is set while the tests run. If it is still set at the next boot, the previous run hung or crashed:
 *    the tests are skipped and the stage that hung is kept as the result;
 *  - the watchdog is fed in every loop.
 * Needs from the includer: lcd_rect, ft_box, FT_SM/FT_MD, UI_*, b_str, b_num, b_fix2, fm1_ticks, fm1_wdt_feed, fm1_delay_ms,
 * sinf/cosf/logf (px_math.c). Audio budget for reference: a 128-frame block at 44.1 kHz is 2.9 ms. */
#ifndef OP_HWMATH_DIAG_H
#define OP_HWMATH_DIAG_H

#define HWD_CON   (*(volatile uint32_t *)0x1EE0400u)
#define HWD_CADR  (*(volatile uint32_t *)0x1EE0404u)
#define HWD_CONST (*(volatile uint32_t *)0x1EE0408u)
#define HWD_MAGIC 0x48574D44u
#define HWD_TMO   (24000u * 40u)                 /* 40 ms in TIMER4 ticks (24 MHz): every job here takes far less */
#define HWD_BUDGET_US 2900u                      /* one audio block */

typedef struct { uint32_t con, iadr, oadr, nul; } hwd_ctx_t;
static volatile struct { uint32_t magic, stage; } hwd_flag __attribute__((section(".noinit")));

#define HWD_NMAX 1024                            /* largest FFT */
#define HWD_VMAX 1152                            /* largest complex vector test */
#define HWD_BUF (2 * HWD_VMAX + 8)               /* ints per big buffer */
#define HWD_GUARD 0xC4A7B33Fu
typedef struct { uint32_t pre[8]; int32_t d[HWD_BUF]; uint32_t post[8]; } hwd_big_t;
typedef struct { uint32_t pre[8]; int32_t d[2 * HWD_NMAX + 8]; uint32_t post[8]; } hwd_mid_t;
static hwd_big_t hwd_ba __attribute__((aligned(32)));      /* HW input / round trip result / float scratch */
static hwd_big_t hwd_bb __attribute__((aligned(32)));      /* HW output */
static hwd_mid_t hwd_bc __attribute__((aligned(32)));      /* original input, for the reference; CPU streaming source */
#define hwd_a (hwd_ba.d)
#define hwd_b (hwd_bb.d)
#define hwd_c (hwd_bc.d)
static float   hwd_tc[HWD_NMAX], hwd_ts[HWD_NMAX];                         /* cos / sin 2*pi*i/N */
static hwd_ctx_t hwd_ctx[2] __attribute__((aligned(32)));
static uint32_t hwd_vcmd[8] __attribute__((aligned(32)));
static int32_t hwd_vz[8] __attribute__((aligned(32)));
static int32_t hwd_vx[256] __attribute__((aligned(32))), hwd_vy[256] __attribute__((aligned(32)));

#define HWD_LINES 44
#define HWD_LEN 64
static char hwd_ln[HWD_LINES][HWD_LEN];
static int hwd_nl, hwd_abort;
static uint32_t hwd_seed = 12345u, hwd_maxt, hwd_bad_guard;

/* FFT config word from the documented fields: top = LAST_DIV (bits 31..28), n, lg (bits 15..8), x4 = fft4/DIV4 field (7..4),
 * inv (bit 2), real (bit 1); the fft5/fft3 flags (bits 13/12) are only for sizes that are not powers of two (none here). */
#define HWD_CFG(top, n, lg, x4, inv, real) \
    (((uint32_t)(top) << 28) | ((uint32_t)(n) << 16) | ((uint32_t)(lg) << 8) | ((uint32_t)(x4) << 4) | ((uint32_t)(inv) << 2) | ((uint32_t)(real) << 1))
/* vector command words: x, y, z 32-bit (bits 6, 8, 10 = 2) and the mode (documented in the SDK's jl_math) */
#define HWD_V32  ((2u << 6) | (2u << 8) | (2u << 10))
#define HWD_V_DOT (HWD_V32 | (1u << 5) | 1u)                 /* 0xAA1: multiply, accumulate */
#define HWD_V_CMUL (HWD_V32 | 2u)                            /* complex multiply */
#define HWD_V_CQDT (HWD_V32 | (1u << 18) | (1u << 14) | 3u)  /* complex squared magnitude, one real per complex */

static uint32_t hwd_rand(void) { hwd_seed = hwd_seed * 1664525u + 1013904223u; return hwd_seed; }

/* ---- guard words around the big buffers ---- */
static void hwd_guard_set(void)
{
    for (int i = 0; i < 8; i++) {
        hwd_ba.pre[i] = hwd_ba.post[i] = hwd_bb.pre[i] = hwd_bb.post[i] = hwd_bc.pre[i] = hwd_bc.post[i] = HWD_GUARD;
    }
}
static uint32_t hwd_guard_bad(void)
{
    uint32_t bad = 0;
    for (int i = 0; i < 8; i++) {
        bad += (hwd_ba.pre[i] != HWD_GUARD) + (hwd_ba.post[i] != HWD_GUARD) + (hwd_bb.pre[i] != HWD_GUARD)
             + (hwd_bb.post[i] != HWD_GUARD) + (hwd_bc.pre[i] != HWD_GUARD) + (hwd_bc.post[i] != HWD_GUARD);
    }
    return bad;
}

/* Run one job. Returns the T4 ticks from the start write to done, or 0xFFFFFFFF on a timeout (CON cleared).
 * Records the longest job and checks the guard words afterwards. */
static void hwd_idle(void) { HWD_CON = 0x40u; HWD_CON = 0; }     /* clear a stale done flag, then idle (CON = 0 alone leaves it set) */
static uint32_t hwd_run(const void *ctx, int nb, int vec)
{
    hwd_idle();
    HWD_CADR = (uint32_t)ctx;
    uint32_t t0 = fm1_ticks();
    HWD_CON = ((uint32_t)nb << 8) | (vec ? 0x49u : 0x01u);
    uint32_t t1;
    for (;;) {
        t1 = fm1_ticks();
        if (HWD_CON & 0x80u) break;
        if ((uint32_t)(t1 - t0) > HWD_TMO) { HWD_CON = 0; hwd_abort = 1; return 0xFFFFFFFFu; }
    }
    HWD_CON |= 0x40u;                              /* clear the done flag */
    if (t1 - t0 > hwd_maxt) hwd_maxt = t1 - t0;
    hwd_bad_guard += hwd_guard_bad();
    hwd_guard_set();
    return t1 - t0;
}

static void hwd_new(void) { if (hwd_nl < HWD_LINES) { hwd_ln[hwd_nl][0] = 0; hwd_nl++; } }
static char *hwd_l(void) { return hwd_ln[hwd_nl > 0 ? hwd_nl - 1 : 0]; }
static void hwd_sgn(char *l, int32_t v) { if (v < 0) { b_str(l, "-"); b_num(l, (uint32_t)(-v)); } else b_num(l, (uint32_t)v); }
static void hwd_us(char *l, uint32_t ticks)                     /* microseconds with two decimals */
{
    if (ticks == 0xFFFFFFFFu) { b_str(l, "TMO"); return; }
    b_fix2(l, ticks * 100u / 24u); b_str(l, "us");
}
static void hwd_gain(char *l, float g)                           /* "x1.00" or "/512.00" (gain 1/512) */
{
    if (g < 0.0f) g = -g;
    if (g >= 1.0f) { b_str(l, "x"); b_fix2(l, (uint32_t)(g * 100.0f + 0.5f)); }
    else if (g > 1e-9f) { b_str(l, "/"); b_fix2(l, (uint32_t)(100.0f / g + 0.5f)); }
    else b_str(l, "x0");
}
static void hwd_db(char *l, float resid, float sig)              /* residual / signal energy in dB, whole number */
{
    if (!(sig > 0.0f)) { b_str(l, "?dB"); return; }
    float r = resid / sig;
    int32_t d = (r <= 1e-14f) ? -140 : (int32_t)(4.3429448f * logf(r) - 0.5f);   /* 10*log10(r), rounded down */
    hwd_sgn(l, d); b_str(l, "dB");
}

/* random complex or real test input of peak amplitude amp into hwd_c (and hwd_a). n = number of ints */
static void hwd_gen(int n, int32_t amp)
{
    for (int i = 0; i < n; i++) {
        int32_t v = (int32_t)(hwd_rand() >> 8) - (1 << 23);       /* +-8.4M */
        v = (int32_t)((float)v * (float)amp * (1.0f / 8388608.0f));
        hwd_c[i] = v;
    }
    for (int i = 0; i < n; i++) hwd_a[i] = hwd_c[i];
}

static void hwd_tw(int n)
{
    for (int i = 0; i < n; i++) { float a = 6.2831853f * (float)i / (float)n; hwd_tc[i] = cosf(a); hwd_ts[i] = sinf(a); }
}

/* reference DFT of hwd_c (complex: n complex bins; real: n/2+1 bins) against hwd_b: best-fit gain and residual energy.
 * Two passes: g = sum(hw*ref)/sum(ref^2), then sum((hw - g*ref)^2). */
static void hwd_fit_fwd(int n, int real, float *gain, float *resid, float *sig)
{
    int bins = real ? n / 2 + 1 : n;
    float sxy = 0.0f, sxx = 0.0f, e = 0.0f, s = 0.0f;
    for (int pass = 0; pass < 2; pass++) {
        for (int k = 0; k < bins; k++) {
            float re = 0.0f, im = 0.0f;
            for (int j = 0; j < n; j++) {
                int t = (int)(((uint32_t)j * (uint32_t)k) & (uint32_t)(n - 1));
                float xr, xi;
                if (real) { xr = (float)hwd_c[j]; xi = 0.0f; } else { xr = (float)hwd_c[2 * j]; xi = (float)hwd_c[2 * j + 1]; }
                re += xr * hwd_tc[t] + xi * hwd_ts[t];             /* x * e^{-j 2 pi t / n} */
                im += xi * hwd_tc[t] - xr * hwd_ts[t];
            }
            float hr = (float)hwd_b[2 * k], hi = (float)hwd_b[2 * k + 1];
            if (pass == 0) { sxy += hr * re + hi * im; sxx += re * re + im * im; }
            else { float dr = hr - *gain * re, di = hi - *gain * im; e += dr * dr + di * di; s += *gain * *gain * (re * re + im * im); }
        }
        if (pass == 0) { *gain = sxx > 0.0f ? sxy / sxx : 0.0f; }
        fm1_wdt_feed();
    }
    *resid = e; *sig = s;
}

/* best-fit gain and residual of y against x (ints or floats): the round trip */
static void hwd_fit_xy(const float *x, const float *y, int cnt, float *gain, float *resid, float *sig)
{
    float sxy = 0.0f, sxx = 0.0f, e = 0.0f, s = 0.0f;
    for (int i = 0; i < cnt; i++) { sxy += x[i] * y[i]; sxx += x[i] * x[i]; }
    float g = sxx > 0.0f ? sxy / sxx : 0.0f;
    for (int i = 0; i < cnt; i++) { float d = y[i] - g * x[i]; e += d * d; s += g * g * x[i] * x[i]; }
    *gain = g; *resid = e; *sig = s;
}
static void hwd_fit_rt(int cnt, float *gain, float *resid, float *sig)
{
    float sxy = 0.0f, sxx = 0.0f, e = 0.0f, s = 0.0f;
    for (int i = 0; i < cnt; i++) { float x = (float)hwd_c[i], y = (float)hwd_a[i]; sxy += x * y; sxx += x * x; }
    float g = sxx > 0.0f ? sxy / sxx : 0.0f;
    for (int i = 0; i < cnt; i++) { float x = (float)hwd_c[i], y = (float)hwd_a[i]; float d = y - g * x; e += d * d; s += g * g * x * x; }
    *gain = g; *resid = e; *sig = s;
}

/* one transform test: forward (out of place or in place), then inverse back. brief = the forward line only. */
static void hwd_xform(const char *name, int n, int real, uint32_t fwdcfg, uint32_t invcfg, int inplace, int32_t amp, int brief)
{
    if (hwd_abort) return;
    int cnt = real ? n : 2 * n, outn = real ? n + 2 : 2 * n;
    hwd_tw(n);
    hwd_gen(cnt, amp);
    for (int i = cnt; i < 2 * HWD_NMAX; i++) hwd_a[i] = hwd_b[i] = 0;
    hwd_ctx[0].con = fwdcfg | (inplace ? 1u : 0u);
    hwd_ctx[0].iadr = (uint32_t)hwd_a;
    hwd_ctx[0].oadr = inplace ? (uint32_t)hwd_a : (uint32_t)hwd_b;
    hwd_ctx[0].nul = 0;
    uint32_t tf = hwd_run(&hwd_ctx[0], 1, 0);
    if (hwd_abort) { hwd_new(); b_str(hwd_l(), name); b_str(hwd_l(), " TIMEOUT FWD"); return; }
    if (inplace) for (int i = 0; i < outn; i++) hwd_b[i] = hwd_a[i];
    float g, e, s;
    hwd_fit_fwd(n, real, &g, &e, &s);
    hwd_new(); char *l = hwd_l();
    b_str(l, name); b_str(l, " "); hwd_us(l, tf); b_str(l, " "); hwd_gain(l, g); b_str(l, " "); hwd_db(l, e, s);
    if (brief) return;
    for (int i = 0; i < outn; i++) hwd_a[i] = hwd_b[i];
    for (int i = outn; i < 2 * HWD_NMAX; i++) hwd_a[i] = 0;
    int32_t *outp = inplace ? hwd_a : hwd_b;
    hwd_ctx[0].con = invcfg | (inplace ? 1u : 0u);
    hwd_ctx[0].iadr = (uint32_t)hwd_a; hwd_ctx[0].oadr = (uint32_t)outp;
    uint32_t ti = hwd_run(&hwd_ctx[0], 1, 0);
    if (hwd_abort) { hwd_new(); b_str(hwd_l(), name); b_str(hwd_l(), " TIMEOUT INV"); return; }
    for (int i = 0; i < cnt; i++) hwd_a[i] = outp[i];
    hwd_fit_rt(cnt, &g, &e, &s);
    hwd_new(); l = hwd_l();
    b_str(l, " IFFT "); hwd_us(l, ti); b_str(l, " RT "); hwd_gain(l, g); b_str(l, " "); hwd_db(l, e, s);
}

/* positive control: the documented dot-product command (0xAA1), 64 and 256 pairs, against C. Returns 1 if it is sane. */
static int hwd_vec_control(void)
{
    int ok = 1;
    for (int pass = 0; pass < 2; pass++) {
        int len = pass ? 256 : 64;
        int32_t ref = 0;
        for (int i = 0; i < len; i++) {
            hwd_vx[i] = (int32_t)(hwd_rand() >> 20) - 2048;
            hwd_vy[i] = (int32_t)(hwd_rand() >> 20) - 2048;
            ref += hwd_vx[i] * hwd_vy[i];
        }
        const int q = 4;
        hwd_vz[0] = 0x55555555;
        hwd_vcmd[0] = HWD_V_DOT; hwd_vcmd[1] = (uint32_t)hwd_vx; hwd_vcmd[2] = (uint32_t)hwd_vy; hwd_vcmd[3] = (uint32_t)hwd_vz;
        hwd_vcmd[4] = ((uint32_t)q << 24) | (1u << 12) | (uint32_t)len;
        hwd_vcmd[5] = (4u << 20) | (4u << 10) | 4u;
        hwd_vcmd[6] = 0; hwd_vcmd[7] = 0;
        uint32_t t = hwd_run(hwd_vcmd, 1, 1);
        hwd_new(); char *l = hwd_l();
        b_str(l, "VEC DOT "); b_num(l, (uint32_t)len); b_str(l, " "); hwd_us(l, t);
        if (t == 0xFFFFFFFFu) { ok = 0; break; }
        int32_t want = (int32_t)(ref >> q), d = hwd_vz[0] - want;
        b_str(l, " D"); hwd_sgn(l, d);
        if (d < -1 || d > 1) ok = 0;
    }
    return ok;
}

/* ---- experiment: complex multiply and squared magnitude on batches the ERB work would use ---- */
static void hwd_cvec(int len)                      /* len complex values */
{
    if (hwd_abort) return;
    const int q = 8;
    uint32_t seed0 = hwd_seed;
    for (int i = 0; i < 2 * len; i++) { hwd_a[i] = (int32_t)(hwd_rand() >> 19) - 8192; hwd_b[i] = (int32_t)(hwd_rand() >> 19) - 8192; }
    hwd_vcmd[0] = HWD_V_CMUL; hwd_vcmd[1] = (uint32_t)hwd_a; hwd_vcmd[2] = (uint32_t)hwd_b; hwd_vcmd[3] = (uint32_t)hwd_b;   /* z over y */
    hwd_vcmd[4] = ((uint32_t)q << 24) | (1u << 12) | (uint32_t)len; hwd_vcmd[5] = 0; hwd_vcmd[6] = 0; hwd_vcmd[7] = 0;
    uint32_t tm = hwd_run(hwd_vcmd, 1, 1);
    int32_t em = 0, cm = 0;
    if (!hwd_abort) {                              /* regenerate the inputs and compare with C */
        hwd_seed = seed0;
        for (int i = 0; i < len; i++) {
            int32_t xr = (int32_t)(hwd_rand() >> 19) - 8192, yr = (int32_t)(hwd_rand() >> 19) - 8192;   /* the generator alternates x, y */
            int32_t xi = (int32_t)(hwd_rand() >> 19) - 8192, yi = (int32_t)(hwd_rand() >> 19) - 8192;
            int32_t zr = (yr * xr - yi * xi) >> q, zi = (yr * xi + yi * xr) >> q;
            int32_t d1 = hwd_b[2 * i] - zr, d2 = hwd_b[2 * i + 1] - zi;
            if (d1 < 0) d1 = -d1;
            if (d2 < 0) d2 = -d2;
            if (d1 > em) em = d1;
            if (d2 > em) em = d2;
            cm += (d1 > 1) + (d2 > 1);
        }
    }
    if (len == 36 && !hwd_abort) {                  /* what came out for element 0 and 1, against the product and the conjugate variant */
        hwd_seed = seed0;
        for (int e = 0; e < 2; e++) {
            int32_t xr = (int32_t)(hwd_rand() >> 19) - 8192, yr = (int32_t)(hwd_rand() >> 19) - 8192;   /* the generator alternates x, y */
            int32_t xi = (int32_t)(hwd_rand() >> 19) - 8192, yi = (int32_t)(hwd_rand() >> 19) - 8192;
            hwd_new(); char *d = hwd_l();
            b_str(d, " Z"); b_num(d, (uint32_t)e); b_str(d, " HW "); hwd_sgn(d, hwd_b[2 * e]); b_str(d, ","); hwd_sgn(d, hwd_b[2 * e + 1]);
            b_str(d, " P "); hwd_sgn(d, (yr * xr - yi * xi) >> q); b_str(d, ","); hwd_sgn(d, (yr * xi + yi * xr) >> q);
            b_str(d, " C "); hwd_sgn(d, (yr * xr + yi * xi) >> q); b_str(d, ","); hwd_sgn(d, (yi * xr - yr * xi) >> q);
        }
        hwd_seed = seed0; for (int i = 0; i < 8; i++) (void)hwd_rand();
    }
    /* squared magnitude of x (hwd_a): one result per complex value, into hwd_c; y address is unused but valid */
    const int q2 = 4;
    for (int i = 0; i < len; i++) hwd_c[i] = 0x55555555;
    hwd_vcmd[0] = HWD_V_CQDT; hwd_vcmd[1] = (uint32_t)hwd_a; hwd_vcmd[2] = (uint32_t)hwd_b; hwd_vcmd[3] = (uint32_t)hwd_c;
    hwd_vcmd[4] = ((uint32_t)q2 << 24) | (1u << 12) | (uint32_t)(2 * len); hwd_vcmd[5] = 0; hwd_vcmd[6] = 0; hwd_vcmd[7] = 0;
    uint32_t tq = hwd_run(hwd_vcmd, 1, 1);
    int32_t eq = 0, cq = 0;
    if (!hwd_abort) {
        hwd_seed = seed0;
        for (int i = 0; i < len; i++) {
            int32_t xr = (int32_t)(hwd_rand() >> 19) - 8192; (void)hwd_rand();
            int32_t xi = (int32_t)(hwd_rand() >> 19) - 8192; (void)hwd_rand();
            int32_t z = (xr * xr + xi * xi) >> q2;
            int32_t d = hwd_c[i] - z; if (d < 0) d = -d;
            if (d > eq) eq = d;
            cq += d > 1;
        }
    }
    hwd_new(); char *l = hwd_l();
    b_str(l, "CV"); b_num(l, (uint32_t)len); b_str(l, " MUL "); hwd_us(l, tm); b_str(l, " E"); hwd_sgn(l, em); b_str(l, "/"); b_num(l, (uint32_t)cm);
    b_str(l, " MAG "); hwd_us(l, tq); b_str(l, " E"); hwd_sgn(l, eq); b_str(l, "/"); b_num(l, (uint32_t)cq);
}

/* ---- experiment: does clearing CON stop a running job and its memory writes? ----
 * Start a complex 1024 FFT into a filled output buffer, write CON = 0 after a delay, wait far longer than the job, and count how
 * many output words changed against a full run. 0 changed = stopped at once, all = it ran to the end anyway, between = stopped midway. */
static void hwd_abort_test(void)
{
    if (hwd_abort) return;
    hwd_gen(2048, 1 << 20);
    hwd_ctx[0].con = HWD_CFG(2, 1024, 10, 4, 0, 0); hwd_ctx[0].iadr = (uint32_t)hwd_a; hwd_ctx[0].oadr = (uint32_t)hwd_b; hwd_ctx[0].nul = 0;
    uint32_t full = hwd_run(&hwd_ctx[0], 1, 0);                 /* golden output, kept in hwd_c */
    if (hwd_abort) return;
    for (int i = 0; i < 2048; i++) hwd_c[i] = hwd_b[i];
    static const uint16_t DLY[4] = { 2, 10, 20, 40 };           /* microseconds after the start */
    hwd_new(); char *l = hwd_l();
    b_str(l, "ABORT FULL "); hwd_us(l, full); b_str(l, " CHANGED AFTER CON=0:");
    for (int k = 0; k < 4; k++) {
        for (int i = 0; i < 2048; i++) hwd_b[i] = 0x5A5A5A5A;
        hwd_idle(); HWD_CADR = (uint32_t)&hwd_ctx[0];
        uint32_t t0 = fm1_ticks();
        HWD_CON = 0x101u;
        while ((uint32_t)(fm1_ticks() - t0) < (uint32_t)DLY[k] * 24u) { }
        HWD_CON = 0;
        uint32_t stat = HWD_CON;
        fm1_delay_ms(2);
        uint32_t stat2 = HWD_CON;                               /* after the job could have finished */
        hwd_idle();                                        /* 50 x the job time: anything still running has finished */
        int ch = 0, same = 0;
        for (int i = 0; i < 2048; i++) { ch += hwd_b[i] != 0x5A5A5A5A; same += hwd_b[i] == hwd_c[i]; }
        hwd_new(); l = hwd_l();
        b_str(l, " @"); b_num(l, DLY[k]); b_str(l, "us "); b_num(l, (uint32_t)ch); b_str(l, " CHG ");
        b_num(l, (uint32_t)same); b_str(l, " OK CON "); b_num(l, stat); b_str(l, ">"); b_num(l, stat2);
        fm1_wdt_feed();
    }
    /* then a normal job must give the golden result bit for bit */
    for (int i = 0; i < 2048; i++) hwd_b[i] = 0;
    hwd_gen(2048, 1 << 20);                                      /* hwd_gen also overwrote hwd_c: rebuild the golden run */
    uint32_t ok = hwd_run(&hwd_ctx[0], 1, 0);
    for (int i = 0; i < 2048; i++) hwd_c[i] = hwd_b[i];
    hwd_gen(2048, 1 << 20);
    for (int i = 0; i < 2048; i++) hwd_b[i] = 0x5A5A5A5A;
    uint32_t ok2 = hwd_run(&hwd_ctx[0], 1, 0);
    int diff = 0;
    for (int i = 0; i < 2048; i++) diff += hwd_b[i] != hwd_c[i];
    hwd_new(); l = hwd_l();
    b_str(l, "AFTER ABORT RERUN "); hwd_us(l, ok2); b_str(l, " DIFF "); b_num(l, (uint32_t)diff); (void)ok;
}

/* ---- experiment: CPU throughput while the block works (memory contention) ---- */
static uint32_t hwd_cpu_loop(int mode, int hw, uint32_t *ffts)
{
    const uint32_t W = 24000u * 4u;                              /* 4 ms */
    const volatile int32_t *p = mode == 1 ? hwd_c : hwd_a;
    uint32_t cnt = 0, acc = 1, idx = 0, nf = 0, t, t0;
    hwd_ctx[0].con = HWD_CFG(2, 1024, 10, 4, 0, 0); hwd_ctx[0].iadr = (uint32_t)hwd_a; hwd_ctx[0].oadr = (uint32_t)hwd_b; hwd_ctx[0].nul = 0;
    hwd_idle(); HWD_CADR = (uint32_t)&hwd_ctx[0];
    t0 = fm1_ticks();
    if (hw) HWD_CON = 0x101u;
    do {
        if (mode == 0) { for (int k = 0; k < 32; k++) acc = acc * 1664525u + 1013904223u; }
        else { for (int k = 0; k < 32; k++) { acc += (uint32_t)p[idx]; idx = (idx + 1u) & 1023u; } }
        cnt += 32u;
        t = fm1_ticks();
        if (hw && (HWD_CON & 0x80u)) { hwd_idle(); nf++; HWD_CON = 0x101u; }
    } while ((uint32_t)(t - t0) < W);
    if (hw) {                                                   /* let the last job finish, bounded */
        uint32_t w0 = fm1_ticks();
        while (!(HWD_CON & 0x80u)) { if ((uint32_t)(fm1_ticks() - w0) > HWD_TMO) { hwd_abort = 1; break; } }
        hwd_idle();
    }
    *ffts = nf;
    fm1_wdt_feed();
    return cnt + (acc & 1u);                                    /* keeps acc live */
}
static void hwd_contention(void)
{
    static const char *const N[3] = { "REGS", "RAM-C", "RAM-A" };   /* register loop; read the idle buffer; read the FFT input buffer */
    hwd_gen(2048, 1 << 20);
    for (int m = 0; m < 3 && !hwd_abort; m++) {
        uint32_t f0, f1;
        uint32_t base = hwd_cpu_loop(m, 0, &f0);
        uint32_t with = hwd_cpu_loop(m, 1, &f1);
        hwd_new(); char *l = hwd_l();
        b_str(l, "CPU "); b_str(l, N[m]); b_str(l, " ALONE "); b_num(l, base / 1000u); b_str(l, "k WITH FFT ");
        b_num(l, with / 1000u); b_str(l, "k = "); b_num(l, base ? (uint32_t)((float)with * 100.0f / (float)base + 0.5f) : 0u); b_str(l, "% FFTS ");
        b_num(l, f1);
    }
}

/* ---- experiment: a whole spectral frame, converted, windowed, forward, inverse, converted back, against a CPU float FFT ---- */
static void hwd_cpu_fft(float *re, float *im, int n, int inv)       /* in place, radix 2, from the cos/sin table */
{
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) {
        int step = n / len;
        for (int i = 0; i < n; i += len)
            for (int k = 0; k < len / 2; k++) {
                float wr = hwd_tc[k * step], wi = inv ? hwd_ts[k * step] : -hwd_ts[k * step];
                int a = i + k, b = i + k + len / 2;
                float xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - xr; im[b] = im[a] - xi; re[a] += xr; im[a] += xi;
            }
    }
}
static void hwd_e2e(float amp, const char *tag)
{
    if (hwd_abort) return;
    const int n = 1024;
    float *x = (float *)hwd_c;                                       /* the input frame */
    hwd_tw(n);
    for (int i = 0; i < n; i++) x[i] = amp * (float)((int32_t)(hwd_rand() >> 8) - (1 << 23)) / 8388608.0f;
    const float sc = 16777216.0f * (1.0f / 8.0f);                    /* float 1.0 -> 2^21: 12 bits of headroom */
    int32_t *ia = hwd_a, *ib = hwd_b;
    /* HW path */
    uint32_t t0 = fm1_ticks();
    for (int i = 0; i < n; i++) ia[i] = (int32_t)(x[i] * (0.5f - 0.5f * hwd_tc[i]) * sc);       /* window + float -> int */
    uint32_t t1 = fm1_ticks();
    hwd_ctx[0].con = HWD_CFG(3, 1024, 9, 4, 0, 1); hwd_ctx[0].iadr = (uint32_t)ia; hwd_ctx[0].oadr = (uint32_t)ib; hwd_ctx[0].nul = 0;
    uint32_t tf = hwd_run(&hwd_ctx[0], 1, 0);
    hwd_ctx[0].con = HWD_CFG(3, 1024, 9, 0, 1, 1); hwd_ctx[0].iadr = (uint32_t)ib; hwd_ctx[0].oadr = (uint32_t)ia;
    uint32_t ti = hwd_run(&hwd_ctx[0], 1, 0);
    uint32_t t2 = fm1_ticks();
    float *y = (float *)hwd_b;                                        /* result floats (the spectrum is not needed any more) */
    for (int i = 0; i < n; i++) y[i] = (float)ia[i] * (1.0f / sc);
    uint32_t t3 = fm1_ticks();
    if (hwd_abort) { hwd_new(); b_str(hwd_l(), "E2E TIMEOUT"); return; }
    uint32_t hw_total = t3 - t0;
    /* reference: windowed input, for the error of the HW result */
    float *w = (float *)hwd_a + 0;                                    /* ia is free again: reuse for the windowed input */
    for (int i = 0; i < n; i++) w[i] = x[i] * (0.5f - 0.5f * hwd_tc[i]);
    float g, e, s;
    hwd_fit_xy(w, y, n, &g, &e, &s);
    hwd_new(); char *l = hwd_l();
    b_str(l, "E2E "); b_str(l, tag); b_str(l, " HW "); hwd_us(l, hw_total); b_str(l, " "); b_str(l, " ("); b_num(l, hw_total / 696u); b_str(l, "% BLK) ");
    hwd_gain(l, g); b_str(l, " "); hwd_db(l, e, s);
    hwd_new(); l = hwd_l();
    b_str(l, "  CONV-IN "); hwd_us(l, t1 - t0); b_str(l, " FWD "); hwd_us(l, tf); b_str(l, " INV "); hwd_us(l, ti);
    b_str(l, " CONV-OUT "); hwd_us(l, t3 - t2);
    /* CPU path: window, complex FFT of the real frame, inverse, scale (float, from flash code: a plain C baseline) */
    float *re = (float *)hwd_a, *im = (float *)hwd_a + n;             /* 2 x 1024 floats = 8 KB: fits hwd_a */
    uint32_t c0 = fm1_ticks();
    for (int i = 0; i < n; i++) { re[i] = x[i] * (0.5f - 0.5f * hwd_tc[i]); im[i] = 0.0f; }
    hwd_cpu_fft(re, im, n, 0);
    hwd_cpu_fft(re, im, n, 1);
    for (int i = 0; i < n; i++) re[i] *= 1.0f / (float)n;
    uint32_t c1 = fm1_ticks();
    hwd_new(); l = hwd_l();
    b_str(l, "  CPU C FFT+IFFT "); hwd_us(l, c1 - c0); b_str(l, " (PLAIN C, FLASH CODE)");
}

static void hwd_stack_scan(const uint32_t *lo, uint32_t sp0)
{
    const volatile uint32_t *p = lo;
    while ((uint32_t)p < sp0 && *p == 0xC0DEC0DEu) p++;
    hwd_new(); char *l = hwd_l();
    b_str(l, "STACK SP "); b_num(l, sp0); b_str(l, " LO "); b_num(l, (uint32_t)lo);
    b_str(l, " DEEPEST USE "); b_num(l, (uint32_t)p < sp0 ? sp0 - (uint32_t)p : 0u); b_str(l, "B");
}

extern char _ustack_lo[], _ustack_top[], _sstack_lo[], _sstack_top[];

static void __attribute__((noinline)) hwd_run_all(void)
{
    hwd_nl = 0; hwd_abort = 0; hwd_maxt = 0; hwd_bad_guard = 0;
    hwd_guard_set();
    /* paint the unused part of the stack the running code is on */
    volatile uint32_t here = 0;
    uint32_t sp0 = (uint32_t)&here;                                    /* the stack pointer, near enough */
    const uint32_t *slo = 0;
    if (sp0 >= (uint32_t)_ustack_lo && sp0 < (uint32_t)_ustack_top) slo = (const uint32_t *)_ustack_lo;
    else if (sp0 >= (uint32_t)_sstack_lo && sp0 < (uint32_t)_sstack_top) slo = (const uint32_t *)_sstack_lo;
    if (slo) for (volatile uint32_t *p = (volatile uint32_t *)slo; (uint32_t)p + 512u < sp0; p++) *p = 0xC0DEC0DEu;

    hwd_flag.stage = 1;
    if (!hwd_vec_control()) { hwd_new(); b_str(hwd_l(), "CONTROL FAILED: NO FFT TESTS"); return; }
    const int32_t nom = 1 << 20;
    hwd_flag.stage = 2;
    hwd_xform("CF512 ", 512, 0, HWD_CFG(2, 512, 9, 3, 0, 0), HWD_CFG(4, 512, 9, 1, 1, 0), 0, nom, 0);
    hwd_flag.stage = 3;
    hwd_xform("CF1024", 1024, 0, HWD_CFG(2, 1024, 10, 4, 0, 0), HWD_CFG(3, 1024, 10, 0, 1, 0), 0, nom, 0);
    hwd_flag.stage = 4;
    hwd_xform("CF1024I", 1024, 0, HWD_CFG(2, 1024, 10, 4, 0, 0), HWD_CFG(3, 1024, 10, 0, 1, 0), 1, nom, 0);
    hwd_flag.stage = 5;
    hwd_xform("RF512 ", 512, 1, HWD_CFG(3, 512, 8, 3, 0, 1), HWD_CFG(4, 512, 8, 0, 1, 1), 0, nom, 0);
    hwd_flag.stage = 6;
    hwd_xform("RF1024", 1024, 1, HWD_CFG(3, 1024, 9, 4, 0, 1), HWD_CFG(3, 1024, 9, 0, 1, 1), 0, nom, 0);
    static const uint8_t SH[5] = { 8, 16, 22, 26, 29 };               /* headroom: complex 512 forward at several amplitudes */
    for (int a = 0; a < 5 && !hwd_abort; a++) {
        hwd_flag.stage = 10 + (uint32_t)a;
        hwd_xform("A512", 512, 0, HWD_CFG(2, 512, 9, 3, 0, 0), HWD_CFG(4, 512, 9, 1, 1, 0), 0, (int32_t)1 << SH[a], 1);
        b_str(hwd_l(), " 2^"); b_num(hwd_l(), SH[a]);
    }
    static const uint16_t CV[4] = { 36, 144, 288, 1152 };
    for (int i = 0; i < 4 && !hwd_abort; i++) { hwd_flag.stage = 20 + (uint32_t)i; hwd_cvec(CV[i]); fm1_wdt_feed(); }
    hwd_flag.stage = 30; hwd_abort_test();
    hwd_flag.stage = 31; hwd_contention();
    hwd_flag.stage = 32; hwd_e2e(0.5f, "AMP.5");
    hwd_flag.stage = 33; hwd_e2e(0.001f, "AMP.001");
    hwd_flag.stage = 34;
    if (!hwd_abort) {                                                   /* batch of two against two single starts */
        hwd_gen(2 * HWD_NMAX, nom);
        uint32_t cf = HWD_CFG(2, 512, 9, 3, 0, 0);
        hwd_ctx[0].con = cf; hwd_ctx[0].iadr = (uint32_t)&hwd_a[0];    hwd_ctx[0].oadr = (uint32_t)&hwd_b[0];    hwd_ctx[0].nul = 0;
        hwd_ctx[1].con = cf; hwd_ctx[1].iadr = (uint32_t)&hwd_a[1024]; hwd_ctx[1].oadr = (uint32_t)&hwd_b[1024]; hwd_ctx[1].nul = 0;
        uint32_t tb = hwd_run(hwd_ctx, 2, 0);
        uint32_t ts1 = hwd_run(&hwd_ctx[0], 1, 0), ts2 = hwd_run(&hwd_ctx[1], 1, 0);
        hwd_new(); char *l = hwd_l();
        b_str(l, "BATCH 2xCF512 "); hwd_us(l, tb); b_str(l, " 1+1 "); hwd_us(l, ts1 + ts2);
    }
    hwd_new(); char *l = hwd_l();
    b_str(l, "LONGEST JOB "); hwd_us(l, hwd_maxt); b_str(l, " BUDGET 2900us");
    hwd_new(); l = hwd_l();
    b_str(l, "GUARD WORDS BAD "); b_num(l, hwd_bad_guard + hwd_guard_bad());
    if (slo) hwd_stack_scan(slo, sp0);
}

/* a short line for the screen: the full list is read over USB */
static void hwmath_diag_boot(void)
{
    if (hwd_flag.magic == HWD_MAGIC) {                              /* the previous run did not finish */
        hwd_nl = 0; hwd_new();
        b_str(hwd_l(), "PREVIOUS RUN HUNG AT STAGE "); b_num(hwd_l(), hwd_flag.stage);
        hwd_new(); b_str(hwd_l(), "TESTS SKIPPED THIS BOOT");
        hwd_flag.magic = 0;
        lcd_rect(0, 0, 240, 240, UI_BG);
        ft_box(0, 90, 240, "HWMATH DIAG: PREVIOUS RUN HUNG", &FT_SM, UI_TXT, UI_BG, 1);
        ft_box(0, 120, 240, "TESTS SKIPPED. READ OVER USB", &FT_SM, UI_DIM, UI_BG, 1);
        for (int i = 0; i < 100; i++) { fm1_wdt_feed(); fm1_delay_ms(100); }
        lcd_rect(0, 0, 240, 240, UI_BG);
        return;
    }
    lcd_rect(0, 0, 240, 240, UI_BG);
    ft_box(0, 100, 240, "HWMATH DIAG RUNNING", &FT_SM, UI_TXT, UI_BG, 1);
    hwd_flag.magic = HWD_MAGIC; hwd_flag.stage = 0;
    hwd_run_all();
    hwd_flag.magic = 0;                                             /* finished (a timeout is reported, not a hang) */
    char l[40]; l[0] = 0;
    b_str(l, "DONE "); b_num(l, (uint32_t)hwd_nl); b_str(l, " LINES");
    lcd_rect(0, 0, 240, 240, UI_BG);
    ft_box(0, 90, 240, "HWMATH DIAG DONE", &FT_SM, UI_ACC, UI_BG, 1);
    ft_box(0, 120, 240, l, &FT_SM, UI_TXT, UI_BG, 1);
    ft_box(0, 150, 240, "READ OVER USB", &FT_SM, UI_DIM, UI_BG, 1);
    for (int i = 0; i < 30; i++) { fm1_wdt_feed(); fm1_delay_ms(100); }
    lcd_rect(0, 0, 240, 240, UI_BG);
}

/* DIAG request lines (px_editor.h, paged): the stored results; empty past the end */
static void ed_diag_line(uint32_t i, char *out)
{
    const char *s = i < (uint32_t)hwd_nl ? hwd_ln[i] : "";
    uint32_t k = 0;
    while (s[k] && k < ED_DIAG_LEN - 1u) { out[k] = s[k]; k++; }
    out[k] = 0;
}

#endif
