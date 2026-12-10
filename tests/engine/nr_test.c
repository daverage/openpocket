/* GATE NOISE REDUCER (engine/px_nr.h): the catalogue, REDUCTION 0 untouched, the hiss turned down between notes at
 * any noise level (no threshold to set), the hiss in empty bands turned down under a note, a decaying note kept until it
 * reaches the hiss (not learnt as noise), steady playing not learnt as noise, finite and bounded output. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "px_dsp.c"
static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)
#define FS 44100.0f
enum { N = (int)(FS * 13), S = (int)FS, T0 = (int)(FS * 6) };
static float in[N], out[N], ref[N], cl[N];
static unsigned rs = 1;
static float wn(void) { rs = rs * 1664525u + 1013904223u; return ((float)(rs >> 8) / 16777216.0f) * 2.0f - 1.0f; }
static px_engine eng;
static void preset(px_preset_t *p, int on, int red)
{
    px_preset_base(p); for (int b = 0; b < PX_NBLK; b++) p->on[b] = 0;
    p->on[PX_B_GATE] = (uint8_t)on; p->type[PX_B_GATE] = PX_GATE_NR;
    uint8_t *q = p->p[PX_B_GATE]; q[0] = 50; q[1] = (uint8_t)red; q[2] = 20; q[3] = 0;
}
static void run(const px_preset_t *p, const float *x, float *y)
{
    px_engine_init(&eng, FS); px_engine_set(&eng, p);
    for (int b = 0; b + 64 <= N; b += 64) px_engine_process(&eng, x + b, y + b, 64);
}
/* 6 s of hiss, then an A2 (-12 dBFS, 60 dB down over 4 s) or, with chug, eighth notes at an even level */
static void make_signal(float nl, int chug)
{
    const float a = powf(10.0f, nl / 20.0f) * 1.732f;
    for (int i = 0; i < N; i++) {
        float s = 0.0f; const int t = i - T0;
        if (t >= 0) {
            float env = chug ? 0.12f * expf(-(float)(t % (S / 4)) / (FS * 0.06f)) : 0.25f * expf(-(float)t / (FS * 4.0f / 6.9f));
            s = env * (sinf(6.2832f * 110.0f * t / FS) + 0.5f * sinf(6.2832f * 220.0f * t / FS) + 0.3f * sinf(6.2832f * 330.0f * t / FS) + 0.1f * sinf(6.2832f * 1320.0f * t / FS)) / 1.9f;
        }
        cl[i] = s; in[i] = s + a * wn();
    }
}
static double pw(const float *s, int a, int b) { double e = 0; for (int i = a; i < b; i++) e += (double)s[i] * s[i]; return e / (b - a); }
static double note(int a, int b)                     /* the note's level in the output, dB against the input */
{
    double xy = 0, xx = 0; for (int i = a; i < b; i++) { xy += (double)out[i] * cl[i]; xx += (double)cl[i] * cl[i]; }
    return 20.0 * log10(fabs(xy / xx) + 1e-9);
}
static double hf(const float *s, int a, int b)       /* power above about 3 kHz: two 2nd-order high-passes */
{
    px_bq h1, h2; bq_highpass(&h1, FS, 3000.0f, 0.7071f); bq_highpass(&h2, FS, 3000.0f, 0.7071f);
    double e = 0; for (int i = 0; i < b; i++) { const float y = bq_run(&h2, bq_run(&h1, s[i])); if (i >= a) e += (double)y * y; }
    return e / (b - a);
}
int main(void)
{
    char buf[16];
    CHECK(px_ntypes(PX_B_GATE) == 3 && px_nparams(PX_B_GATE, PX_GATE_NR) == 4, "catalogue: NOISE REDUCER is the third gate type, four controls");
    CHECK(px_param_text(PX_B_GATE, PX_GATE_NR, 3, 80, buf) && !strcmp(buf, "AUTO"), "HUM label");
    px_preset_t p;
    make_signal(-70.0f, 0);
    preset(&p, 0, 50); run(&p, in, ref);
    preset(&p, 1, 0); run(&p, in, out);
    double m = 0; for (int i = 0; i < N; i++) { const double d = fabs(out[i] - ref[i]); if (d > m) m = d; }
    CHECK(m < 1e-6, "REDUCTION 0: the bands sum back to the input (largest difference %.2e)", m);
    const float levels[] = {-85.0f, -75.0f, -65.0f};
    for (int k = 0; k < 3; k++) {
        make_signal(levels[k], 0); preset(&p, 1, 50); run(&p, in, out);
        const double idle = 10.0 * log10(pw(out, T0 - S, T0) / pw(in, T0 - S, T0));
        const double under = 10.0 * log10(hf(out, T0 + S, T0 + 2 * S) / hf(in, T0 + S, T0 + 2 * S));
        const double n1 = note(T0, T0 + S), n2 = note(T0 + 2 * S, T0 + 3 * S);
        printf("hiss %3.0f dBFS: between notes %6.1f dB, above 3 kHz under the note %6.1f dB, note %5.2f / %5.2f dB\n", levels[k], idle, under, n1, n2);
        CHECK(idle < -25.0, "hiss %.0f dBFS: turned down by more than 25 dB between notes (%.1f)", levels[k], idle);
        CHECK(fabs(n1) < 0.3, "hiss %.0f dBFS: the note's first second kept (%.2f dB)", levels[k], n1);
        CHECK(n2 > -3.0, "hiss %.0f dBFS: the decay kept while above the hiss (%.2f dB)", levels[k], n2);
        if (levels[k] > -70.0f) CHECK(under < -3.0, "hiss %.0f dBFS: the hiss above 3 kHz turned down while a low note sounds (%.1f dB)", levels[k], under);
        int fin = 1; for (int i = 0; i < N; i++) if (!isfinite(out[i]) || fabsf(out[i]) > 2.0f) fin = 0;
        CHECK(fin, "finite and bounded");
    }
    /* bursts of interference just above the hiss (a USB poll, a button's click): not opened up into ticks */
    {
        const float a = powf(10.0f, -70.0f / 20.0f) * 1.732f;
        for (int i = 0; i < N; i++) { const double t = (double)i / FS; in[i] = ((t > 7.0 && fmod(t, 1.0) < 0.02) ? 2.5f : 1.0f) * a * wn(); }
        preset(&p, 1, 50); run(&p, in, out);
        double ob = 0, og = 0; int nb = 0, ng = 0;
        for (int i = (int)(FS * 7); i < N; i++) { const double t = (double)i / FS; if (fmod(t, 1.0) < 0.03) { ob += (double)out[i] * out[i]; nb++; } else if (fmod(t, 1.0) > 0.2) { og += (double)out[i] * out[i]; ng++; } }
        const double rise = 10.0 * log10((ob / nb) / (og / ng));
        for (int i = 0; i < N; i++) in[i] = a * wn();
        for (double t = 7.0; t < 11.0; t += 0.5) { const int s = (int)(FS * t); for (int j = 0; j < 44; j++) in[s + j] += 0.0056f * expf(-(float)j / 10.0f) * ((j & 1) ? 1.0f : -1.0f); }
        static float yc[N]; preset(&p, 1, 50); run(&p, in, yc);
        double ci = 0, co = 0; for (double t = 7.0; t < 11.0; t += 0.5) { const int s = (int)(FS * t); for (int j = 0; j < 441; j++) { ci += (double)in[s + j] * in[s + j]; co += (double)yc[s + j] * yc[s + j]; } }
        const double click = 10.0 * log10(co / ci);
        printf("bursts +8 dB over the hiss come out %+.1f dB over the reduced hiss; 1 ms clicks passed %.1f dB\n", rise, click);
        CHECK(rise < 8.0, "a burst just above the hiss is not opened up (%.1f dB, the input's is +8)", rise);
        CHECK(click < -20.0, "a quiet click is reduced with the hiss (%.1f dB)", click);
    }
    make_signal(-80.0f, 1); preset(&p, 1, 50); run(&p, in, out);
    const double c = note(N - 3 * S, N);
    printf("steady eighth notes after 7 s: %.2f dB\n", c);
    CHECK(c > -1.0, "steady playing is not learnt as noise (%.2f dB after 7 s)", c);
    if (bad) { printf("%d problems\n", bad); return 1; }
    printf("nr_test: ok\n");
    return 0;
}
