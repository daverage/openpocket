/* WP10 PRO PITCH SHIFT (PX_PIT_PROPITCH, built with -DPX_DROPTUNE -DPX_PROPITCH), through the whole engine, both pitch paths (PX_RUNS 1 and 0).
 *  - the type's defaults are SHIFT +12 semitones, FINE 0, MIX 100 (fully wet)
 *  - a 220 Hz sine shifted by -12..+12 semitones lands within 10 cents
 *  - a low chord (E2 B2 E3 G#3) shifted by +7 and -5: the shifted partials outweigh the original ones
 *  - the attack is not delayed: a pluck's wet onset is within 3 ms of the input's (the time-domain engine of DROP TUNE; the earlier spectral engine was ~90 ms late and was dropped)
 *  - finite and bounded at every knob's 0 / 50 / 100; silent on silence; SHIFT 0 keeps the level */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "px_dsp.c"
static px_engine e;
static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)
#define N 132300
static float in[N], out[N];
static void render(const uint8_t *q)
{
    px_preset_t p; px_preset_base(&p); memset(p.on, 0, sizeof p.on); p.valve_on = 0;
    p.on[PX_B_PITCH] = 1; p.type[PX_B_PITCH] = PX_PIT_PROPITCH; memcpy(p.p[PX_B_PITCH], q, 5);
    px_engine_init(&e, 44100.0f); px_engine_set(&e, &p);
    for (int at = 0; at < N; at += 64) px_engine_process(&e, in + at, out + at, N - at < 64 ? N - at : 64);
}
static double dft_power(const float *x, int n, double hz)
{
    double re = 0, im = 0;
    for (int i = 0; i < n; i++) { const double w = 0.5 - 0.5 * cos(2 * M_PI * i / n); re += w * x[i] * cos(2 * M_PI * hz * i / 44100.0); im += w * x[i] * sin(2 * M_PI * hz * i / 44100.0); }
    return re * re + im * im;
}
static uint8_t knob_for(int st) { return (uint8_t)(((st + 12) * 100 + 12) / 24); }   /* SHIFT knob for st semitones: round((st + 12) * 100 / 24) */
int main(void)
{
    uint8_t d[PX_NPAR] = {0}; px_type_defaults(PX_B_PITCH, PX_PIT_PROPITCH, d);
    CHECK(d[0] == 100 && d[1] == 50 && d[2] == 100, "defaults: SHIFT +12, FINE 0, MIX 100 (got %d %d %d)", d[0], d[1], d[2]);
    static const int SS[9] = {-12, -7, -5, -1, 0, 1, 5, 7, 12};
    for (int si = 0; si < 9; si++) {
        const int st = SS[si];
        for (int i = 0; i < N; i++) in[i] = 0.2f * sinf(6.2831853f * 220.0f * i / 44100.0f);
        const uint8_t q[5] = {knob_for(st), 50, 100, 0, 0}; render(q);
        const double want = 220.0 * pow(2.0, st / 12.0); double best = 0, bh = 0;
        for (double hz = want * 0.97; hz < want * 1.03; hz += 0.1) { const double pw = dft_power(out + 66150, 16384, hz); if (pw > best) { best = pw; bh = hz; } }
        printf("sine %+d: %+.1f cents\n", st, 1200 * log2(bh / want));
        CHECK(fabs(1200 * log2(bh / want)) < 10, "a 220 Hz sine at %+d lands on %.1f Hz (want %.1f)", st, bh, want);
        if (st == 0) { double a = 0, b = 0; for (int i = 66150; i < 82000; i++) { a += in[i] * in[i]; b += out[i] * out[i]; } CHECK(b > 0.8 * a && b < 1.2 * a, "SHIFT 0 keeps the level (%.2f)", b / a); }
    }
    static const float CH[4] = {82.41f, 123.47f, 164.81f, 207.65f};
    for (int i = 0; i < N; i++) { float s = 0; for (int c = 0; c < 4; c++) for (int h = 1; h <= 6; h++) s += 0.05f / h * sinf(6.2831853f * CH[c] * h * i / 44100.0f + h + c); in[i] = s; }
    static const int SH[2] = {7, -5};
    for (int k = 0; k < 2; k++) {
        const uint8_t q[5] = {knob_for(SH[k]), 50, 100, 0, 0}; render(q);
        const double ratio = pow(2.0, SH[k] / 12.0); double on = 0, orig = 0, tot = 0;
        for (double hz = 30; hz < 5000; hz += 2.0) {
            const double pw = dft_power(out + 66150, 16384, hz); tot += pw;
            int near = 0, here = 0; for (int c = 0; c < 4; c++) for (int h = 1; h <= 6; h++) { if (fabs(hz / (CH[c] * h * ratio) - 1.0) < 0.015) near = 1; if (fabs(hz / (CH[c] * h) - 1.0) < 0.015) here = 1; }
            if (near) on += pw;
            if (here) orig += pw;
        }
        printf("chord %+d: %.0f %% of the wet energy on the shifted partials, %.0f %% on the original ones\n", SH[k], 100 * on / tot, 100 * orig / tot);
        CHECK(on > 1.5 * orig, "chord %+d: the shifted partials outweigh the original ones (%.2f : 1)", SH[k], on / (orig + 1e-30));
    }
    {   /* a pluck: silence, then a 110 Hz note with a short noise burst; the wet onset follows the input's within 3 ms */
        memset(in, 0, sizeof in); const int on0 = 40000; unsigned s = 1;
        for (int i = on0; i < N; i++) { const float t = (float)(i - on0); s = s * 1664525u + 1013904223u; in[i] = 0.5f * expf(-t / 12000.0f) * sinf(6.2831853f * 110.0f * t / 44100.0f) + (t < 300 ? 0.4f * expf(-t / 80.0f) * ((float)(s >> 9) / 4194304.0f - 1.0f) : 0.0f); }
        const uint8_t q[5] = {knob_for(-5), 50, 100, 0, 0}; render(q);
        int io = -1, oo = -1; for (int i = on0 - 200; i < N; i++) { if (io < 0 && fabsf(in[i]) > 0.05f) io = i; if (oo < 0 && fabsf(out[i]) > 0.05f) oo = i; }
        printf("pluck: input onset %d, wet onset %d (%.2f ms later)\n", io, oo, (oo - io) / 44.1);
        CHECK(io > 0 && oo >= io - 2 && oo - io < 133, "the attack is not delayed (%.2f ms)", (oo - io) / 44.1);
    }
    static const uint8_t KN[3] = {0, 50, 100};
    for (int k = 0; k < 3; k++) for (int v = 0; v < 3; v++) {
        uint8_t q[5] = {100, 50, 100, 0, 0}; q[k] = KN[v];
        for (int i = 0; i < N; i++) in[i] = (i / 5000) % 2 ? 0.0f : 0.4f * sinf(i * 0.05f) * sinf(i * 0.0011f);
        render(q);
        float mx = 0; for (int i = 0; i < N; i++) { if (!isfinite(out[i])) { bad++; printf("FAIL non-finite at knob %d=%d\n", k, KN[v]); break; } if (fabsf(out[i]) > mx) mx = fabsf(out[i]); }
        CHECK(mx < 2.0f, "knob %d = %d stays bounded (%.2f)", k, KN[v], mx);
    }
    memset(in, 0, sizeof in); { const uint8_t q[5] = {100, 50, 100, 0, 0}; render(q); float mx = 0; for (int i = 0; i < N; i++) if (fabsf(out[i]) > mx) mx = fabsf(out[i]); CHECK(mx < 1e-4f, "silence stays silent (%g)", mx); }
    printf(bad ? "propitch_test: %d FAILED\n" : "propitch_test: ok\n", bad);
    return bad != 0;
}
