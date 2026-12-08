/* WP10 WHAMMY on PRO PITCH SHIFT's time-domain voice (built with -DPX_DROPTUNE -DPX_PROPITCH), through the whole engine, both pitch paths (PX_RUNS 1 and 0).
 *  - POLY SHIFTER and DOWN TUNE are retired in this build (empty names), WHAMMY and PRO PITCH SHIFT are live
 *  - a 220 Hz sine shifted by -24..+24 semitones lands within 15 cents (SHIFT knob = (st / 48 + 0.5) * 100)
 *  - SHIFT 0 is the dry signal (the feather), MIX 0 is the dry signal
 *  - a SHIFT sweep across the whole knob range (and back) while a chord plays stays finite and bounded
 *  - the attack is not delayed (a pluck's wet onset is within 3 ms of the input's)
 *  - silent on silence */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "px_dsp.c"
static px_engine e;
static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL " __VA_ARGS__); printf("\n"); } } while (0)
#define N 132300
static float in[N], out[N];
static void load(const uint8_t *q)
{
    px_preset_t p; px_preset_base(&p); memset(p.on, 0, sizeof p.on); p.valve_on = 0;
    p.on[PX_B_PITCH] = 1; p.type[PX_B_PITCH] = PX_PIT_WHAMMY; memcpy(p.p[PX_B_PITCH], q, 5);
    px_engine_set(&e, &p);
}
static void render(const uint8_t *q)
{
    px_engine_init(&e, 44100.0f); load(q);
    for (int at = 0; at < N; at += 64) px_engine_process(&e, in + at, out + at, N - at < 64 ? N - at : 64);
}
static double dft_power(const float *x, int n, double hz)
{
    double re = 0, im = 0;
    for (int i = 0; i < n; i++) { const double w = 0.5 - 0.5 * cos(2 * M_PI * i / n); re += w * x[i] * cos(2 * M_PI * hz * i / 44100.0); im += w * x[i] * sin(2 * M_PI * hz * i / 44100.0); }
    return re * re + im * im;
}
static uint8_t knob_for(int st) { return (uint8_t)((st * 100 + 24 * 100 + 24) / 48); }   /* the first knob value that shows st (WHAMMY: -24..+24) */
static double st_of(uint8_t k) { return ((double)k / 100.0 - 0.5) * 48.0; }   /* what the knob really sets (0.48 st a step) */
int main(void)
{
    CHECK(px_type_retired(PX_B_PITCH, PX_PIT_POLYSHIFT), "POLY SHIFTER is retired");
    CHECK(px_type_retired(PX_B_PITCH, PX_PIT_DROPTUNE), "DOWN TUNE is retired");
    CHECK(!px_type_retired(PX_B_PITCH, PX_PIT_WHAMMY) && !px_type_retired(PX_B_PITCH, PX_PIT_PROPITCH), "WHAMMY and PRO PITCH SHIFT are live");
    static const int ST[] = {-24, -19, -12, -7, -1, 1, 7, 12, 19, 24};
    for (int v = 0; v < (int)(sizeof ST / sizeof ST[0]); v++) {
        const int st = ST[v];
        for (int i = 0; i < N; i++) in[i] = 0.2f * sinf(6.2831853f * 220.0f * i / 44100.0f);
        const uint8_t q[5] = {knob_for(st), 100, 0, 0, 0}; render(q);
        const double want = 220.0 * pow(2.0, st_of(q[0]) / 12.0); double best = 0, bh = 0;
        for (double hz = want * 0.97; hz < want * 1.03; hz += 0.1) { const double pw = dft_power(out + 22050, 16384, hz); if (pw > best) { best = pw; bh = hz; } }
        printf("whammy sine %+d: %+.1f cents\n", st, 1200 * log2(bh / want));
        CHECK(fabs(1200 * log2(bh / want)) < 15, "a 220 Hz sine at %+d lands on %.1f Hz (want %.1f)", st, bh, want);
    }
    for (int i = 0; i < N; i++) in[i] = 0.2f * sinf(6.2831853f * 220.0f * i / 44100.0f);
    {   /* SHIFT 0 and MIX 0 are dry */
        const uint8_t q0[5] = {50, 100, 0, 0, 0}; render(q0);
        double d = 0, a = 0; for (int i = 22050; i < 60000; i++) { d += (out[i] - in[i]) * (out[i] - in[i]); a += in[i] * in[i]; }
        CHECK(d < 1e-2 * a, "SHIFT 0 is the dry signal (error %.4f)", d / a);
        const uint8_t q1[5] = {100, 0, 0, 0, 0}; render(q1);
        d = 0; for (int i = 22050; i < 60000; i++) d += (out[i] - in[i]) * (out[i] - in[i]);
        CHECK(d < 1e-2 * a, "MIX 0 is the dry signal (error %.4f)", d / a);
    }
    {   /* a chord and a SHIFT sweep: 0 -> 100 -> 0 over the run, every 64 frames, GLIDE short */
        static const float CH[4] = {82.41f, 123.47f, 164.81f, 207.65f};
        for (int i = 0; i < N; i++) { float s = 0; for (int c = 0; c < 4; c++) for (int h = 1; h <= 6; h++) s += 0.05f / h * sinf(6.2831853f * CH[c] * h * i / 44100.0f + h + c); in[i] = s; }
        px_engine_init(&e, 44100.0f); const uint8_t q0[5] = {50, 100, 10, 0, 0}; load(q0);
        float mx = 0; int nonfin = 0;
        for (int at = 0, b = 0; at < N; at += 64, b++) {
            const int ph = (b * 64 * 2) / N, pos = (b * 64 * 2) % N; (void)ph;
            const int k = pos * 100 / N; uint8_t q[5] = {(uint8_t)((b * 64 * 2 < N) ? k : 100 - k), 100, 10, 0, 0}; load(q);
            px_engine_process(&e, in + at, out + at, N - at < 64 ? N - at : 64);
            for (int i = 0; i < 64 && at + i < N; i++) { if (!isfinite(out[at + i])) nonfin++; else if (fabsf(out[at + i]) > mx) mx = fabsf(out[at + i]); }
        }
        CHECK(nonfin == 0, "the sweep stays finite (%d bad)", nonfin);
        CHECK(mx < 2.0f, "the sweep stays bounded (%.2f)", mx);
    }
    {   /* a pluck: silence, then a 110 Hz note with a short noise burst; the wet onset follows the input's within 3 ms (SHIFT -5) */
        memset(in, 0, sizeof in); const int on0 = 20000; unsigned s = 1;
        for (int i = on0; i < N; i++) { const float t = (float)(i - on0); s = s * 1664525u + 1013904223u; in[i] = 0.5f * expf(-t / 12000.0f) * sinf(6.2831853f * 110.0f * t / 44100.0f) + (t < 300 ? 0.4f * expf(-t / 80.0f) * ((float)(s >> 9) / 4194304.0f - 1.0f) : 0.0f); }
        const uint8_t q[5] = {knob_for(-5), 100, 0, 0, 0}; render(q);
        int wo = -1; for (int i = 0; i < N; i++) if (fabsf(out[i]) > 0.02f) { wo = i; break; }
        printf("pluck: input onset %d, wet onset %d (%.2f ms later)\n", on0, wo, (wo - on0) * 1000.0 / 44100.0);
        CHECK(wo >= 0 && wo - on0 < 3 * 44.1, "the attack is not delayed (%d samples)", wo - on0);
    }
    {   memset(in, 0, sizeof in); const uint8_t q[5] = {knob_for(7), 100, 0, 0, 0}; render(q);
        float mx = 0; for (int i = 0; i < N; i++) if (fabsf(out[i]) > mx) mx = fabsf(out[i]);
        CHECK(mx < 1e-4f, "silence in, silence out (%.6f)", mx);
    }
    if (bad) { printf("whammy_td_test: %d FAILED\n", bad); return 1; }
    printf("whammy_td_test: ok\n"); return 0;
}
