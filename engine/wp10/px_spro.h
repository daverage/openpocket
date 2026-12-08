/* WP10 Pro Pitch Shift engine, the firmware-shaped version of px_spshift.h's peak-lobe path (original code from published methods; see docs/research/WP10-RESULTS.md, "provenance").
 *
 *  - 44.1 kHz in and out; half-band decimation to 22.05 kHz; frames of N = 2048 internal samples every H = 1024 (Hann analysis window), frame spectrum by a real FFT done as one
 *    in-place complex FFT of M = 1024 points plus a split stage (Smith, Mathematics of the DFT / any DSP text); peaks picked by comparison with two neighbours on each side above a
 *    threshold 60 dB under the frame maximum; fractional position from the phase advance between frames (Flanagan-Golden phase vocoder), parabolic on the log magnitude for new peaks;
 *    each partial is tracked from frame to frame with its own synthesis phase (phase continuity, Laroche and Dolson's identity phase locking applied per peak); the shifted partial is
 *    re-created as the Hann window's own spectrum, sinc(d) / (1 - d^2), at its exact new bin position (inverse-FFT additive synthesis, Rodet and Depalle 1992); inverse FFT, overlap-add.
 *  - One frame is a job of 16 small steps (windowing; two FFT stages per step; split; peaks and tracking; lobes; pre-inverse split; two stages per step; overlap-add in two halves),
 *    run two per call of spr_process (a 64-sample block): no block does more than one FFT step's work. The output is read SPR_J samples later than a synchronous design would, which is the job's room.
 *  - Memory: the caller supplies the input ring (SPR_N floats, the engine's existing 2048-float pitch ring); the state below is the rest (printed by the lab). */
#ifndef PX_SPRO_H
#define PX_SPRO_H
#include <math.h>
#include "px_wp10_math.h"
#include <string.h>
#include <stdint.h>
#define SPR_N 2048
#define SPR_M 1024
#define SPR_LG 10
#define SPR_H 1024
#define SPR_OLA (SPR_N + SPR_H)
#define SPR_J 320                       /* the job's room, internal samples (a job takes at most 9 blocks of 32) */
#define SPR_NPK 40
#define SPR_NTAP 47
#define SPR_STEPS_PER_CALL 2
typedef struct { float k, psi, w; } spr_tr_t;
typedef struct { float kd, amp, er, ei; } spr_pk_t;
typedef struct { int k; float c[6]; } spr_pv_t;            /* the previous frame's centred spectrum at a peak's bin and its two neighbours */
typedef struct {
    float ratio;
    float *ring;                                           /* SPR_N floats, supplied by the caller */
    float a[SPR_N + 2];                                    /* the spectrum / the frame, in place (interleaved) */
    float ola[SPR_OLA];
    float ct[SPR_N / 4 + 1];                               /* quarter-wave cosine table */
    float hb[SPR_NTAP]; float dz[64]; int dw, dph; float iz[32]; int iw; float pend;
    long inw; int rdi; long jstart;
    int step, npk, npv, ntr, cur, have_prev;
    float max2;
    spr_pk_t pk[SPR_NPK]; spr_pv_t pv[SPR_NPK]; spr_tr_t tr[2][SPR_NPK];
    int skipped, late, frames;
} spr_t;
static float spr_i0(float x) { float t = 1.0f, sum = 1.0f; const float q = x * x * 0.25f; for (int k = 1; k < 30; k++) { t *= q / ((float)k * (float)k); sum += t; } return sum; }
static void spr_init(spr_t *s, float *ring)
{
    memset(s, 0, sizeof *s); s->ratio = 1.0f; s->ring = ring; memset(ring, 0, sizeof(float) * SPR_N);
    for (int i = 0; i <= SPR_N / 4; i++) s->ct[i] = cosf(6.2831853f * (float)i / (float)SPR_N);
    const int c = (SPR_NTAP - 1) / 2; const float beta = 7.5f, ib = spr_i0(beta);
    for (int n = 0; n < SPR_NTAP; n++) {                   /* half-band: sinc((n - c) / 2) / 2 times a Kaiser window */
        const float d = (float)(n - c), x = d * 0.5f, sinc = (n == c) ? 1.0f : sinf(3.14159265f * x) / (3.14159265f * x);
        const float r = d / (float)c, w = spr_i0(beta * sqrtf(1.0f - r * r > 0.0f ? 1.0f - r * r : 0.0f)) / ib; s->hb[n] = 0.5f * sinc * w;
    }
    s->rdi = 0;
}
static inline void spr_set_ratio(spr_t *s, float r) { s->ratio = r; }
static inline float spr_cos(const spr_t *s, int i) { i &= SPR_N - 1; if (i > SPR_N / 2) i = SPR_N - i; return i > SPR_N / 4 ? -s->ct[SPR_N / 2 - i] : s->ct[i]; }
static inline float spr_sin(const spr_t *s, int i) { return spr_cos(s, i - SPR_N / 4); }
static inline float spr_lobe(float d)                      /* the Hann window's spectrum, sinc(d) / (1 - d^2); 1 at the centre; 0.5 at d = +-1 (the 0/0 limit) */
{
    const float a = d < 0.0f ? -d : d;
    if (a < 1e-6f) return 1.0f;
    if (a > 0.9999f && a < 1.0001f) return 0.5f;
    return sinf(3.14159265f * d) / (3.14159265f * d) / (1.0f - d * d);
}
static void spr_bitrev(float *a)
{
    for (int i = 1, j = 0; i < SPR_M; i++) {
        int bit = SPR_M >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit;
        if (i < j) { float t = a[2 * i]; a[2 * i] = a[2 * j]; a[2 * j] = t; t = a[2 * i + 1]; a[2 * i + 1] = a[2 * j + 1]; a[2 * j + 1] = t; }
    }
}
static void spr_stage(const spr_t *s, float *a, int st, int inv)       /* decimation-in-time stage st = 1..LG over M complex points */
{
    const int len = 1 << st, half = len >> 1, step = SPR_N / len;
    for (int k = 0; k < half; k++) {
        const float wr = spr_cos(s, k * step), wi = inv ? spr_sin(s, k * step) : -spr_sin(s, k * step);
        for (int i = k; i < SPR_M; i += len) {
            const int p = 2 * i, q = 2 * (i + half);
            const float tr = a[q] * wr - a[q + 1] * wi, ti = a[q] * wi + a[q + 1] * wr;
            a[q] = a[p] - tr; a[q + 1] = a[p + 1] - ti; a[p] += tr; a[p + 1] += ti;
        }
    }
}
static void spr_split(const spr_t *s, float *a)            /* M-point complex FFT of the packed real frame -> bins 0..M (in place; a has N + 2 floats) */
{
    const float z0r = a[0], z0i = a[1];
    a[0] = z0r + z0i; a[1] = 0.0f; a[2 * SPR_M] = z0r - z0i; a[2 * SPR_M + 1] = 0.0f;
    for (int k = 1; k < SPR_M / 2; k++) {
        const int p = 2 * k, q = 2 * (SPR_M - k);
        const float ar = a[p], ai = a[p + 1], br = a[q], bi = -a[q + 1];
        const float er = 0.5f * (ar + br), ei = 0.5f * (ai + bi), dr = 0.5f * (ar - br), di = 0.5f * (ai - bi);
        const float wr = spr_cos(s, k), wi = -spr_sin(s, k);
        const float tr = wr * di + wi * dr, ti = wi * di - wr * dr;
        a[p] = er + tr; a[p + 1] = ei + ti; a[q] = er - tr; a[q + 1] = -(ei - ti);
    }
    a[SPR_M + 1] = -a[SPR_M + 1];                          /* bin M/2: the conjugate of Z */
}
static void spr_presplit(const spr_t *s, float *a)         /* the inverse of spr_split: Hermitian bins 0..M -> packed M complex points */
{
    const float x0 = a[0], xm = a[2 * SPR_M];
    a[0] = 0.5f * (x0 + xm); a[1] = 0.5f * (x0 - xm);
    for (int k = 1; k < SPR_M / 2; k++) {
        const int p = 2 * k, q = 2 * (SPR_M - k);
        const float xr = a[p], xi = a[p + 1], yr = a[q], yi = -a[q + 1];
        const float er = 0.5f * (xr + yr), ei = 0.5f * (xi + yi), dr = 0.5f * (xr - yr), di = 0.5f * (xi - yi);
        const float wr = spr_cos(s, k), wi = spr_sin(s, k);
        const float orr = dr * wr - di * wi, oi = dr * wi + di * wr;
        a[p] = er - oi; a[p + 1] = ei + orr; a[q] = er + oi; a[q + 1] = -(ei - orr);
    }
    a[SPR_M + 1] = -a[SPR_M + 1];
}
static inline void spr_cx(const float *a, int k, float *re, float *im) { const float sg = (k & 1) ? -1.0f : 1.0f; *re = sg * a[2 * k]; *im = sg * a[2 * k + 1]; }   /* the centred bin: phase at the frame's middle */
static void spr_analyse(spr_t *s)
{
    const float *a = s->a; const float r = s->ratio, PI2 = 6.2831853f;
    float thr2 = s->max2 * 1e-6f; if (thr2 < 4e-4f) thr2 = 4e-4f;
    int cand[SPR_NPK], np = 0; float cm[SPR_NPK];
    float w5[5];
    for (int k = 2; k <= SPR_M - 2; k++) {                  /* w5 holds the power of bins k-2 .. k+2 */
        if (k > 2) { w5[0] = w5[1]; w5[1] = w5[2]; w5[2] = w5[3]; w5[3] = w5[4]; const int j = k + 2; w5[4] = a[2 * j] * a[2 * j] + a[2 * j + 1] * a[2 * j + 1]; }
        else { for (int i = 0; i < 5; i++) { const int j = i; w5[i] = a[2 * j] * a[2 * j] + a[2 * j + 1] * a[2 * j + 1]; } }
        const float c = w5[2];
        if (c > thr2 && c >= w5[1] && c > w5[3] && c >= w5[0] && c > w5[4]) {
            if (np < SPR_NPK) { cand[np] = k; cm[np] = c; np++; }
            else { int w = 0; for (int i = 1; i < np; i++) if (cm[i] < cm[w]) w = i; if (c > cm[w]) { cand[w] = k; cm[w] = c; } }
        }
    }
    spr_tr_t *ptr = s->tr[s->cur], *ntr = s->tr[s->cur ^ 1]; const int nptr = s->ntr; int nn = 0;
    spr_pv_t npv[SPR_NPK]; int nnv = 0;
    s->npk = 0;
    for (int p = 0; p < np; p++) {
        const int k = cand[p]; float xr, xi; spr_cx(a, k, &xr, &xi);
        const float mag = sqrtf(xr * xr + xi * xi) + 1e-20f;
        float m1, m2_, m3; { const float q1 = a[2 * k - 2] * a[2 * k - 2] + a[2 * k - 1] * a[2 * k - 1], q3 = a[2 * k + 2] * a[2 * k + 2] + a[2 * k + 3] * a[2 * k + 3]; m1 = 0.5f * logf(q1 + 1e-40f); m2_ = 0.5f * logf(cm[p] + 1e-40f); m3 = 0.5f * logf(q3 + 1e-40f); }
        const float den = m1 - 2.0f * m2_ + m3; float dl = den < -1e-9f ? 0.5f * (m1 - m3) / den : 0.0f; if (dl > 0.5f) dl = 0.5f; if (dl < -0.5f) dl = -0.5f;
        float kap = (float)k + dl;
        const float php = wp_atan2f(xi, xr);
        if (s->have_prev) for (int q = 0; q < s->npv; q++) if (s->pv[q].k - k >= -1 && s->pv[q].k - k <= 1) {
            const float pr = s->pv[q].c[2 * (k - s->pv[q].k + 1)], pi = s->pv[q].c[2 * (k - s->pv[q].k + 1) + 1];
            const float adv = wp_atan2f(xi * pr - xr * pi, xr * pr + xi * pi);
            const float ex = PI2 * kap * (float)SPR_H / (float)SPR_N, nnr = wp_floorf((ex - adv) / PI2 + 0.5f);
            const float kin = (adv + PI2 * nnr) * (float)SPR_N / (PI2 * (float)SPR_H);
            if (fabsf(kin - kap) < 0.6f) kap = kin;
            break;
        }
        const float w = PI2 * kap / (float)SPR_N, wd = r * w, kd = r * kap;
        float psi = php; int bq = -1; float bd = 1.2f;
        for (int q = 0; q < nptr; q++) { const float d = fabsf(ptr[q].k - kd); if (d < bd) { bd = d; bq = q; } }
        if (bq >= 0) psi = ptr[bq].psi + 0.5f * (wd + ptr[bq].w) * (float)SPR_H;
        if (nn < SPR_NPK) { ntr[nn].k = kd; ntr[nn].psi = psi; ntr[nn].w = wd; nn++; }
        const float th = psi - php, cr = cosf(th), ci = sinf(th), ur = xr / mag, ui = xi / mag;
        const float hw0 = spr_lobe(kap - (float)k);
        spr_pk_t *o = &s->pk[s->npk++]; o->kd = kd; o->amp = mag / (hw0 > 0.3f ? hw0 : 0.3f); o->er = ur * cr - ui * ci; o->ei = ur * ci + ui * cr;
        spr_pv_t *v = &npv[nnv++]; v->k = k; for (int d = -1; d <= 1; d++) spr_cx(a, k + d, &v->c[2 * (d + 1)], &v->c[2 * (d + 1) + 1]);
    }
    memcpy(s->pv, npv, sizeof(spr_pv_t) * (size_t)nnv); s->npv = nnv; s->ntr = nn; s->cur ^= 1; s->have_prev = 1;
}
static void spr_synth(spr_t *s)
{
    float *a = s->a; memset(a, 0, sizeof(float) * (SPR_N + 2));
    for (int p = 0; p < s->npk; p++) {
        const spr_pk_t *o = &s->pk[p]; const int jc = (int)wp_floorf(o->kd + 0.5f);
        for (int j = jc - 4; j <= jc + 4; j++) {
            if (j < 1 || j > SPR_M - 1) continue;
            const float v = o->amp * spr_lobe((float)j - o->kd) * ((j & 1) ? -1.0f : 1.0f);      /* the centring sign undone */
            a[2 * j] += v * o->er; a[2 * j + 1] += v * o->ei;
        }
    }
}
/* one step of the frame job; returns 1 while more remain */
static int spr_step(spr_t *s)
{
    float *a = s->a; const int st = s->step;
    if (st == 0) return 0;
    if (st == 1) { spr_bitrev(a); spr_stage(s, a, 1, 0); spr_stage(s, a, 2, 0); }
    else if (st >= 2 && st <= 4) { spr_stage(s, a, 2 * st - 1, 0); spr_stage(s, a, 2 * st, 0); }
    else if (st == 5) { spr_stage(s, a, 9, 0); spr_stage(s, a, 10, 0); }
    else if (st == 6) { spr_split(s, a); float mx = 0.0f; for (int k = 0; k <= SPR_M; k++) { const float q = a[2 * k] * a[2 * k] + a[2 * k + 1] * a[2 * k + 1]; if (q > mx) mx = q; } s->max2 = mx; }
    else if (st == 7) spr_analyse(s);
    else if (st == 8) spr_synth(s);
    else if (st == 9) spr_presplit(s, a);
    else if (st == 10) { spr_bitrev(a); spr_stage(s, a, 1, 1); spr_stage(s, a, 2, 1); }
    else if (st >= 11 && st <= 13) { spr_stage(s, a, 2 * (st - 9) - 1, 1); spr_stage(s, a, 2 * (st - 9), 1); }
    else if (st == 14) { spr_stage(s, a, 9, 1); spr_stage(s, a, 10, 1); }
    else if (st == 15 || st == 16) {
        const int h = st - 15; int idx = (int)((s->jstart + h * (SPR_N / 2)) % SPR_OLA); const float sc = 1.0f / (float)SPR_M;
        for (int n = h * (SPR_N / 2); n < (h + 1) * (SPR_N / 2); n++) { s->ola[idx] += a[n] * sc; if (++idx >= SPR_OLA) idx = 0; }
        if ((long)s->inw - SPR_N - SPR_J > s->jstart + (long)h * (SPR_N / 2)) s->late++;       /* the read pointer passed the region this half adds to: the job was too slow */
        if (st == 16) { s->frames++; s->step = 0; return 0; }
    }
    s->step++; return 1;
}
static void spr_tick(spr_t *s) { for (int i = 0; i < SPR_STEPS_PER_CALL && s->step; i++) if (!spr_step(s)) break; }
/* one 44.1 kHz sample in, one out */
static float spr_sample(spr_t *s, float x)
{
    const int c = (SPR_NTAP - 1) / 2; float out;
    s->dz[s->dw & 63] = x; s->dw++; s->dph ^= 1;
    if (s->dph == 0) {
        float acc = s->hb[c] * s->dz[(s->dw - 1 - c) & 63];
        for (int k = ((c & 1) ? 0 : 1); k < SPR_NTAP; k += 2) acc += s->hb[k] * s->dz[(s->dw - 1 - k) & 63];
        s->ring[s->inw & (SPR_N - 1)] = acc; s->inw++;
        if (s->inw >= SPR_N && (s->inw % SPR_H) == 0) {
            if (s->step) s->skipped++;
            else {                                          /* a frame: window it into the spectrum buffer now, the rest in steps */
                s->jstart = s->inw - SPR_N;
                for (int n = 0; n < SPR_N; n++) s->a[n] = s->ring[(s->inw - SPR_N + n) & (SPR_N - 1)] * (0.5f - 0.5f * spr_cos(s, n));
                s->a[SPR_N] = s->a[SPR_N + 1] = 0.0f; s->step = 1;
            }
        }
        const long rd = s->inw - SPR_N - SPR_J; float v = 0.0f;
        if (rd >= 0) { v = s->ola[s->rdi]; s->ola[s->rdi] = 0.0f; if (++s->rdi >= SPR_OLA) s->rdi = 0; }
        s->iz[s->iw & 31] = v; s->iw++;
        float a0 = 0.0f;
        for (int k = ((c & 1) ? 0 : 1); k < SPR_NTAP; k += 2) a0 += s->hb[k] * s->iz[(s->iw - 1 - (k >> 1)) & 31];
        out = 2.0f * a0; s->pend = s->iz[(s->iw - 1 - ((c - 1) >> 1)) & 31];
    } else out = s->pend;
    return out;
}
static void spr_process(spr_t *s, const float *x, float *y, int n) { for (int i = 0; i < n; i++) y[i] = spr_sample(s, x[i]); spr_tick(s); }
#endif
