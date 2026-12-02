/* POLY OCTAVE 2 (PX_PIT_POLY2_HQ, v104): POG's +1 and -1 voicing at CHARACTER 0, with RANGE and OCT -2.
 *  - finite and bounded at every knob's 0 / 50 / 100
 *  - OCT -2 adds an octave-down-of-the-octave: with OCT -2 at 100 the output carries more energy at a quarter of the note
 *  - RANGE: the band taper (as POLY OCTAVE HQ's): a note above the cutoff gives no octave-down
 *  - with DRY 0 and OCT +1 only, the +1 is steady: its envelope ripple is no more than POG OCTAVE HQ's at CHARACTER 0 (the same voicing)
 * Build with -DPX_RUNS=0 or 1. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "px_dsp.h"
enum { RATE = 44100, N = 44100 * 2 };
static px_engine e;
static float in[N], out[N];
static void render(int type, const uint8_t *q)
{
    px_preset_t p; px_preset_base(&p); memset(p.on, 0, sizeof p.on); p.valve_on = 0; p.patch_volume = 50;
    p.on[PX_B_PITCH] = 1; p.type[PX_B_PITCH] = (uint8_t)type; memcpy(p.p[PX_B_PITCH], q, 5);
    px_engine_init(&e, RATE); px_engine_set(&e, &p);
    for (int i = 0; i < N; i += 64) px_engine_process(&e, in + i, out + i, N - i < 64 ? N - i : 64);
}
static double amp_at(const float *x, double hz)
{
    double re = 0, im = 0;
    for (int i = N / 2; i < N; i++) { re += x[i] * cos(2 * M_PI * hz * i / RATE); im += x[i] * sin(2 * M_PI * hz * i / RATE); }
    return 2.0 * hypot(re, im) / (N / 2);
}
static double ripple(const float *x)
{   /* sd / mean of the output's level (20 ms smoothing) over the second half */
    double lp = 0, s = 0, s2 = 0; int n = 0;
    for (int i = N / 4; i < N; i++) { lp += (fabs(x[i]) - lp) * 0.0023; if (i > N / 2) { s += lp; s2 += lp * lp; n++; } }
    const double m = s / n;
    return sqrt(s2 / n - m * m) / m;
}
int main(void)
{
    int bad = 0;
    /* a three-note chord: low E, its fifth-octave partial and the B above */
    for (int i = 0; i < N; i++) {
        const float t = i / (float)RATE, env = t < 0.05f ? t / 0.05f : 1.0f;
        in[i] = 0.2f * env * (sinf(6.2831853f * 82.41f * i / RATE) + 0.5f * sinf(6.2831853f * 164.8f * i / RATE) + 0.3f * sinf(6.2831853f * 123.5f * i / RATE));
    }
    static const uint8_t KN[3] = {0, 50, 100};
    for (int k = 0; k < 5; k++) for (int v = 0; v < 3; v++) {
        uint8_t q[5] = {50, 50, 50, 50, 50}; q[k] = KN[v];
        render(PX_PIT_POLY2_HQ, q);
        float pk = 0; int nan = 0;
        for (int i = 0; i < N; i++) { if (out[i] != out[i]) nan = 1; if (fabsf(out[i]) > pk) pk = fabsf(out[i]); }
        if (nan || !(pk < 4.0f)) { printf("FAIL knob %d = %d: nan %d, peak %.2f\n", k, KN[v], nan, pk); bad++; }
    }
    /* OCT -2 at 100 adds the second octave down: energy at a quarter of the note's pitch (20.6 Hz for a low E), the other octave voices off */
    {
        const uint8_t off[5] = {0, 0, 100, 100, 0}, on[5] = {0, 0, 100, 100, 100};
        render(PX_PIT_POLY2_HQ, off); const double a0 = amp_at(out, 82.41 / 4.0);
        render(PX_PIT_POLY2_HQ, on);  const double a1 = amp_at(out, 82.41 / 4.0);
        printf("OCT -2 at 0: %.4f, at 100: %.4f (20.6 Hz)\n", a0, a1);
        if (!(a1 > 2.0 * a0 + 1e-4)) { printf("FAIL OCT -2 adds no octave-down\n"); bad++; }
    }
    /* RANGE (the band taper, as POLY OCTAVE HQ's): a note above the cutoff (RANGE 50 = C4, 262 Hz) loses its octave-down;
     * a note below it is kept, though its partials above the cutoff are tapered too (measured, not a pass/fail) */
    {
        static float a[N], b[N];
        for (int i = 0; i < N; i++) {                  /* E2 with its partials 1..6, decaying */
            const float t = i / (float)RATE, env = t < 0.05f ? t / 0.05f : 1.0f;
            float s = 0; for (int h = 1; h <= 6; h++) s += sinf(6.2831853f * 82.41f * h * i / RATE) / h;
            in[i] = 0.1f * env * s;
        }
        const uint8_t r50[5] = {0, 100, 0, 50, 0}, r100[5] = {0, 100, 0, 100, 0};
        render(PX_PIT_POLY2_HQ, r50); memcpy(a, out, sizeof a);
        render(PX_PIT_POLY2_HQ, r100); memcpy(b, out, sizeof b);
        double d = 0, ref = 0;
        for (int i = N / 2; i < N; i++) { d += (a[i] - b[i]) * (a[i] - b[i]); ref += b[i] * b[i]; }
        printf("kept note (E2, below C4): RANGE 50 vs 100 difference %.2f %%\n", 100.0 * sqrt(d / (ref + 1e-30)));

        for (int i = 0; i < N; i++) {                  /* A4 with its partials 1..4: above C4 */
            const float t = i / (float)RATE, env = t < 0.05f ? t / 0.05f : 1.0f;
            float s = 0; for (int h = 1; h <= 4; h++) s += sinf(6.2831853f * 440.0f * h * i / RATE) / h;
            in[i] = 0.1f * env * s;
        }
        render(PX_PIT_POLY2_HQ, r50);
        const double up50 = amp_at(out, 220.0);
        render(PX_PIT_POLY2_HQ, r100);
        const double up100 = amp_at(out, 220.0);
        printf("note above C4 (A4): its octave-down at 220 Hz: RANGE 100 %.5f, RANGE 50 %.5f\n", up100, up50);
        if (!(up50 < 0.02 * up100)) { printf("FAIL RANGE 50 does not remove a note above its cutoff\n"); bad++; }
    }
    /* steadiness: the same +1-only setting as POG OCTAVE HQ at CHARACTER 0 (the voicing POLY OCTAVE 2 keeps) */
    {
        const uint8_t q9[5] = {0, 0, 100, 100, 0}, q8[5] = {0, 0, 100, 0, 0};
        render(PX_PIT_POLY2_HQ, q9); const double r9 = ripple(out);
        render(PX_PIT_POG_HQ, q8); const double r8 = ripple(out);
        printf("+1 ripple: POLY OCTAVE 2 %.3f, POG OCTAVE HQ at CHARACTER 0 %.3f\n", r9, r8);
        if (r9 > r8 * 1.2 + 0.005) { printf("FAIL POLY OCTAVE 2's +1 is less steady than POG's\n"); bad++; }
    }
    printf("%s: %d problems\n", bad ? "poly2 FAILED" : "poly2 ok", bad);
    return bad ? 1 : 0;
}
