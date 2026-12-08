/* WP10 spectral pitch-shift engine (prototype; original code on textbook DSP: Hann-windowed STFT, spectral peak picking with parabolic
 * interpolation, frequency from the phase advance between frames, partial tracking with its own synthesis phase, identity phase locking of each
 * peak's region of influence, fractional-bin placement by cubic interpolation, overlap-add).
 *
 * Signal path (44.1 kHz in and out): half-band decimation to 22.05 kHz -> frames of N samples every Ha samples -> spectrum -> each peak's region is
 * moved by (r - 1) x (its bin position) bins (not an integer: the region is resampled in frequency by cubic interpolation) and rotated so that the
 * peak's phase is the previous frame's phase for the same partial advanced by the shifted frequency over the hop -> inverse transform ->
 * overlap-add -> half-band interpolation. Frames are centred (the odd bins' sign is flipped) so that bin phases are the phases at the frame centre.
 * Everything is parameterised for measurement (tools/research/wp10/ps_bench.py). */
#ifndef PX_SPSHIFT_H
#define PX_SPSHIFT_H
#include <math.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#ifndef SP_NMAX
#define SP_NMAX 2048
#endif
#define SP_PMAX 64
typedef struct { int N, hop, maxpk, interp, lock, resid, ntap, lobe, lobew; float thr_db, floor_abs, tol; } sp_opt_t;
typedef struct { float k, psi, w; int on; } sp_trk_t;           /* a partial: destination bin position, synthesis phase, destination frequency (rad/internal sample) */
typedef struct {
    sp_opt_t o; int N, M; float ratio;
    float win[SP_NMAX], tw[SP_NMAX]; uint16_t brev[SP_NMAX / 2];   /* window; twiddles (cos, -sin interleaved over N/2 entries); bit reversal for the N/2 complex FFT */
    float inr[SP_NMAX]; int inw;                                   /* input ring (internal rate) */
    float ola[2 * SP_NMAX]; int olaw;                              /* output ring (internal rate) */
    float zr[SP_NMAX / 2], zi[SP_NMAX / 2];                        /* complex work for the packed real transform */
    float Xr[SP_NMAX / 2 + 2], Xi[SP_NMAX / 2 + 2], Yr[SP_NMAX / 2 + 2], Yi[SP_NMAX / 2 + 2], mag[SP_NMAX / 2 + 2], phprev[SP_NMAX / 2 + 2], phcur[SP_NMAX / 2 + 2];
    sp_trk_t trk[2][SP_PMAX]; int cur; int have_prev; int hopcnt;
    float hb[96]; int ntap; float dz[128]; int dw, dph; float iz[64]; int iw; float pend;       /* half-band filter (ntap odd), decimator and interpolator histories */
    float fb[SP_NMAX]; float Pr[SP_NMAX / 2 + 2], Pi[SP_NMAX / 2 + 2];                         /* frame buffer; previous frame's spectrum */
    long tint; int nframes, npk_sum, npk_max;
} sp_t;

#define SP_BODY
static void sp_fft(sp_t *s, float *re, float *im, int inv)           /* in place, complex, size M = N/2, radix-2 DIT; inv: conjugate twiddles, no scaling */
{
    const int M = s->M;
    for (int i = 0; i < M; i++) { const int j = s->brev[i]; if (j > i) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; } }
    for (int len = 2; len <= M; len <<= 1) {
        const int half = len >> 1, step = s->N / len;
        for (int i = 0; i < M; i += len)
            for (int k = 0; k < half; k++) {
                const float wr = s->tw[2 * k * step], wi = inv ? -s->tw[2 * k * step + 1] : s->tw[2 * k * step + 1];
                const int a = i + k, b = a + half;
                const float tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
                re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
            }
    }
}
static void sp_rfft(sp_t *s, const float *x, float *Xr, float *Xi)   /* real forward transform of x[0..N): X[0..N/2] */
{
    const int M = s->M;
    for (int n = 0; n < M; n++) { s->zr[n] = x[2 * n]; s->zi[n] = x[2 * n + 1]; }
    sp_fft(s, s->zr, s->zi, 0);
    Xr[0] = s->zr[0] + s->zi[0]; Xi[0] = 0.0f; Xr[M] = s->zr[0] - s->zi[0]; Xi[M] = 0.0f;
    for (int k = 1; k < M; k++) {
        const float ar = s->zr[k], ai = s->zi[k], br = s->zr[M - k], bi = -s->zi[M - k];
        const float er = 0.5f * (ar + br), ei = 0.5f * (ai + bi), dr = 0.5f * (ar - br), di = 0.5f * (ai - bi);
        const float wr = s->tw[2 * k], wi = s->tw[2 * k + 1];
        Xr[k] = er + (wr * di + wi * dr); Xi[k] = ei + (wi * di - wr * dr);
    }
}
static void sp_irfft(sp_t *s, const float *Xr, const float *Xi, float *x)   /* X[0..N/2] -> x[0..N), rfft then irfft is the identity */
{
    const int M = s->M;
    for (int k = 0; k < M; k++) {
        const float ar = Xr[k], ai = Xi[k], br = Xr[M - k], bi = -Xi[M - k];
        const float er = 0.5f * (ar + br), ei = 0.5f * (ai + bi), dr = 0.5f * (ar - br), di = 0.5f * (ai - bi);
        const float wr = s->tw[2 * k], wi = -s->tw[2 * k + 1];
        s->zr[k] = er - (wi * dr + wr * di); s->zi[k] = ei + (wr * dr - wi * di);
    }
    sp_fft(s, s->zr, s->zi, 1);
    const float sc = 1.0f / (float)M;
    for (int n = 0; n < M; n++) { x[2 * n] = s->zr[n] * sc; x[2 * n + 1] = s->zi[n] * sc; }
}
static float sp_i0(float x) { float t = 1.0f, sum = 1.0f; const float q = x * x * 0.25f; for (int k = 1; k < 30; k++) { t *= q / ((float)k * (float)k); sum += t; } return sum; }
static void sp_defaults(sp_opt_t *o) { o->N = 1024; o->hop = 512; o->maxpk = 40; o->interp = 1; o->lock = 1; o->resid = 0; o->ntap = 95; o->thr_db = -60.0f; o->floor_abs = 1e-5f; o->tol = 1.2f; o->lobe = 0; o->lobew = 4; }
static void sp_init(sp_t *s, double st, const sp_opt_t *o)
{
    memset(s, 0, sizeof *s); s->o = *o; s->N = o->N; s->M = o->N / 2; s->ratio = (float)pow(2.0, st / 12.0);
    for (int n = 0; n < s->N; n++) s->win[n] = 0.5f - 0.5f * cosf(6.2831853071795864f * (float)n / (float)s->N);
    for (int k = 0; k < s->N / 2; k++) { const double a = 6.283185307179586 * k / s->N; s->tw[2 * k] = (float)cos(a); s->tw[2 * k + 1] = (float)-sin(a); }
    int lg = 0; while ((1 << lg) < s->M) lg++;
    for (int i = 0; i < s->M; i++) { int r = 0; for (int b = 0; b < lg; b++) if (i & (1 << b)) r |= 1 << (lg - 1 - b); s->brev[i] = (uint16_t)r; }
    s->ntap = o->ntap; const int c = (s->ntap - 1) / 2; const float beta = 7.5f, ib = sp_i0(beta);       /* half-band: h[n] = sinc((n - c) / 2) / 2 times a Kaiser window */
    for (int n = 0; n < s->ntap; n++) {
        const float d = (float)(n - c), x = d * 0.5f, sinc = (n == c) ? 1.0f : sinf(3.14159265f * x) / (3.14159265f * x);
        const float r = d / (float)c, w = sp_i0(beta * sqrtf(1.0f - r * r > 0.0f ? 1.0f - r * r : 0.0f)) / ib; s->hb[n] = 0.5f * sinc * w;
    }
}
static inline float sp_cub(float y0, float y1, float y2, float y3, float f)      /* Catmull-Rom */
{
    const float c1 = 0.5f * (y2 - y0), c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2), c2 = y0 - y1 + c1 - c3;
    return ((c3 * f + c2) * f + c1) * f + y1;
}
static inline float sp_hann_lobe(float d)       /* the Hann window's spectrum, sinc(d) / (1 - d^2), 1 at the centre; the limit at d = +-1 is 0.5 (0/0 otherwise) */
{
    const float a = d < 0.0f ? -d : d;
    if (a < 1e-6f) return 1.0f;
    if (a > 0.9999f && a < 1.0001f) return 0.5f;
    return sinf(3.14159265f * d) / (3.14159265f * d) / (1.0f - d * d);
}
static void sp_frame(sp_t *s)
{
    const int N = s->N, M = s->M, Ha = s->o.hop; const float r = s->ratio;
    for (int n = 0; n < N; n++) s->fb[n] = s->inr[(s->inw - N + n) & (N - 1)] * s->win[n];
    sp_rfft(s, s->fb, s->Xr, s->Xi);
    for (int k = 1; k <= M; k += 2) { s->Xr[k] = -s->Xr[k]; s->Xi[k] = -s->Xi[k]; }           /* centre the frame: bin phases are the phases at the middle */
    float mx = 0.0f;
    for (int k = 0; k <= M; k++) { const float m = sqrtf(s->Xr[k] * s->Xr[k] + s->Xi[k] * s->Xi[k]); s->mag[k] = m; if (m > mx) mx = m; }
    float thr = mx * powf(10.0f, s->o.thr_db / 20.0f); if (thr < s->o.floor_abs * (float)N) thr = s->o.floor_abs * (float)N;
    /* peaks */
    int pk[SP_PMAX * 4], np = 0;
    for (int k = 2; k <= M - 2; k++) {
        const float m = s->mag[k];
        if (m > thr && m >= s->mag[k - 1] && m > s->mag[k + 1] && m >= s->mag[k - 2] && m > s->mag[k + 2]) { if (np < SP_PMAX * 4) pk[np++] = k; }
    }
    if (np > s->o.maxpk) {                                                                       /* keep the strongest maxpk (by repeated removal of the weakest) */
        while (np > s->o.maxpk) { int w = 0; for (int i = 1; i < np; i++) if (s->mag[pk[i]] < s->mag[pk[w]]) w = i; for (int i = w; i < np - 1; i++) pk[i] = pk[i + 1]; np--; }
    }
    s->npk_sum += np; if (np > s->npk_max) s->npk_max = np;
    sp_trk_t *ptr = s->trk[s->cur], *ntr = s->trk[s->cur ^ 1]; memset(ntr, 0, sizeof s->trk[0]);
    memset(s->Yr, 0, sizeof(float) * (M + 2)); memset(s->Yi, 0, sizeof(float) * (M + 2));
    int valley[SP_PMAX * 4];
    for (int p = 0; p < np; p++) {                                                               /* region edges: the quietest bin between neighbouring peaks */
        if (p == np - 1) { valley[p] = M; break; }
        int v = pk[p] + 1; for (int k = pk[p] + 1; k < pk[p + 1]; k++) if (s->mag[k] < s->mag[v]) v = k; valley[p] = v;
    }
    for (int p = 0; p < np; p++) {
        const int k = pk[p]; const float al = logf(s->mag[k - 1] + 1e-20f), be = logf(s->mag[k] + 1e-20f), ga = logf(s->mag[k + 1] + 1e-20f);
        float den = al - 2.0f * be + ga, dl = den < -1e-9f ? 0.5f * (al - ga) / den : 0.0f; if (dl > 0.5f) dl = 0.5f; if (dl < -0.5f) dl = -0.5f;
        float kap = (float)k + dl;                                                                 /* parabolic estimate of the true bin position */
        const float php = atan2f(s->Xi[k], s->Xr[k]);                                            /* analysis phase at the peak bin */
        if (s->have_prev) {
            const float adv = atan2f(s->Xi[k] * s->Pr[k] - s->Xr[k] * s->Pi[k], s->Xr[k] * s->Pr[k] + s->Xi[k] * s->Pi[k]);   /* arg(X conj(Xprev)) */
            const float exp_ = 6.2831853f * kap * (float)Ha / (float)N; const float nn = floorf((exp_ - adv) / 6.2831853f + 0.5f);
            const float kin = (adv + 6.2831853f * nn) * (float)N / (6.2831853f * (float)Ha);
            if (fabsf(kin - kap) < 0.6f) kap = kin;
        }
        const float w = 6.2831853f * kap / (float)N, wd = r * w, kd = r * kap, sh = kd - kap;
        float psi = php;
        if (s->o.lock) {
            int q = -1; float bd = s->o.tol;
            for (int i = 0; i < SP_PMAX; i++) if (ptr[i].on) { const float d = fabsf(ptr[i].k - kd); if (d < bd) { bd = d; q = i; } }
            if (q >= 0) psi = ptr[q].psi + 0.5f * (wd + ptr[q].w) * (float)Ha;
        }
        if (p < SP_PMAX) { ntr[p].on = 1; ntr[p].k = kd; ntr[p].psi = psi; ntr[p].w = wd; }
        const float th = s->o.lock ? psi - php : 0.0f, cr = cosf(th), ci = sinf(th);
        if (s->o.lobe) {                                                   /* inverse-FFT additive synthesis: the peak is re-created as the Hann window's spectrum at its exact new position */
            const float d0 = kap - (float)k, hw0 = sp_hann_lobe(d0);
            const float amp = s->mag[k] / (hw0 > 0.3f ? hw0 : 0.3f);                           /* the sinusoid's own amplitude (window gain removed) */
            const float pr = s->Xr[k] / (s->mag[k] + 1e-20f), pi_ = s->Xi[k] / (s->mag[k] + 1e-20f);
            const float er = pr * cr - pi_ * ci, ei = pr * ci + pi_ * cr;   /* unit phasor e^{i psi} (analysis phase rotated onto the synthesis phase) */
            const int jc = (int)floorf(kd + 0.5f), L = s->o.lobew;
            for (int j = jc - L; j <= jc + L; j++) {
                if (j < 1 || j > M - 1) continue;
                const float w = sp_hann_lobe((float)j - kd);
                s->Yr[j] += amp * w * er; s->Yi[j] += amp * w * ei;
            }
            continue;
        }
        const int a = p == 0 ? 0 : valley[p - 1] + 1, b = valley[p];
        int j0 = (int)ceilf((float)a + sh), j1 = (int)floorf((float)b + sh); if (j0 < 1) j0 = 1; if (j1 > M - 1) j1 = M - 1;
        for (int j = j0; j <= j1; j++) {
            const float pos = (float)j - sh; int i = (int)floorf(pos); const float f = pos - (float)i;
            const int i0 = i - 1 < 0 ? 0 : i - 1, i1 = i, i2 = i + 1 > M ? M : i + 1, i3 = i + 2 > M ? M : i + 2;
            float xr, xi;
            if (s->o.interp) { xr = sp_cub(s->Xr[i0], s->Xr[i1], s->Xr[i2], s->Xr[i3], f); xi = sp_cub(s->Xi[i0], s->Xi[i1], s->Xi[i2], s->Xi[i3], f); }
            else { const int ii = (int)(pos + 0.5f); xr = s->Xr[ii > M ? M : ii]; xi = s->Xi[ii > M ? M : ii]; }
            s->Yr[j] += xr * cr - xi * ci; s->Yi[j] += xr * ci + xi * cr;
        }
    }
    if (s->o.resid == 2) for (int k = 0; k <= M; k++) { s->Yr[k] = s->Xr[k]; s->Yi[k] = s->Xi[k]; }   /* test bypass */
    s->cur ^= 1;
    for (int k = 0; k <= M; k++) { s->Pr[k] = s->Xr[k]; s->Pi[k] = s->Xi[k]; }
    s->have_prev = 1;
    for (int k = 1; k <= M; k += 2) { s->Yr[k] = -s->Yr[k]; s->Yi[k] = -s->Yi[k]; }
    sp_irfft(s, s->Yr, s->Yi, s->fb);
    const float sc = 2.0f * (float)Ha / (float)N; const int om = 2 * N - 1; const long start = s->tint - N;
    for (int n = 0; n < N; n++) s->ola[(int)((start + n) & om)] += s->fb[n] * sc;
    s->nframes++;
}
/* one 44.1 kHz sample in, one out */
static float sp_sample(sp_t *s, float x)
{
    const int c = (s->ntap - 1) / 2; float out;
    s->dz[s->dw & 127] = x; s->dw++; s->dph ^= 1;
    if (s->dph == 0) {                                                                           /* every second input sample: one internal sample */
        float acc = s->hb[c] * s->dz[(s->dw - 1 - c) & 127];                                      /* nonzero taps: the centre and those at odd distance from it */
        for (int k = ((c & 1) ? 0 : 1); k < s->ntap; k += 2) acc += s->hb[k] * s->dz[(s->dw - 1 - k) & 127];
        s->inr[s->inw & (s->N - 1)] = acc; s->inw++; s->tint++;
        if (s->inw >= s->N && (s->inw % s->o.hop) == 0) sp_frame(s);
        const int om = 2 * s->N - 1; const long rd = s->tint - s->N; float v = 0.0f;
        if (rd >= 0) { v = s->ola[(int)(rd & om)]; s->ola[(int)(rd & om)] = 0.0f; }
        s->iz[s->iw & 63] = v; s->iw++;
        float a0 = 0.0f;                                                                           /* y[2m] = 2 sum h[k] v[m - k/2] over the odd-distance taps; y[2m+1] = v[m - (c-1)/2] */
        for (int k = ((c & 1) ? 0 : 1); k < s->ntap; k += 2) a0 += s->hb[k] * s->iz[(s->iw - 1 - (k >> 1)) & 63];
        out = 2.0f * a0; s->pend = s->iz[(s->iw - 1 - ((c - 1) >> 1)) & 63];
    } else { out = s->pend; }
    return out;
}
#ifdef LAB_OPT
static sp_t SP; static sp_opt_t SPO;
static size_t sp_lab_init(const cfg_t *c)
{
    sp_defaults(&SPO); SPO.N = (int)lab_opt(c, "N", SPO.N); SPO.hop = (int)lab_opt(c, "hop", SPO.N / 2); SPO.maxpk = (int)lab_opt(c, "maxpk", SPO.maxpk);
    SPO.interp = (int)lab_opt(c, "interp", SPO.interp); SPO.lock = (int)lab_opt(c, "lock", SPO.lock); SPO.thr_db = (float)lab_opt(c, "thr", SPO.thr_db);
    SPO.ntap = (int)lab_opt(c, "ntap", SPO.ntap); SPO.tol = (float)lab_opt(c, "tol", SPO.tol); SPO.resid = (int)lab_opt(c, "resid", 0); SPO.lobe = (int)lab_opt(c, "lobe", 0); SPO.lobew = (int)lab_opt(c, "lobew", 4);
    sp_init(&SP, c->st, &SPO); return sizeof(sp_t);
}
static void sp_lab_run(const float *x, float *y, int n) { for (int i = 0; i < n; i++) y[i] = sp_sample(&SP, x[i]); }
#endif
#endif
