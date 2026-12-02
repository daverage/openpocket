/* SPDX-License-Identifier: GPL-3.0-only */
/* POLY SHIFTER at unison (SHIFT 0, CENTS 0) is the dry input, exactly, at every MIX; a glide across zero
 * settles back to it in both directions; and a SHIFT of one semitone still shifts. Build with -DPX_RUNS=0 or 1. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "px_dsp.h"

enum { RATE = 44100, N = 22016 };
static px_engine engine;
static float input[N], dry[N], output[N];

static void render(float *out)
{
    for (int i = 0; i < N; i += 64) px_engine_process(&engine, input + i, out + i, 64);
}

static float delta(const float *a, const float *b, int start)
{
    float peak = 0;
    for (int i = start; i < N; ++i) peak = fmaxf(peak, fabsf(a[i] - b[i]));
    return peak;
}

static float largest_step(const float *samples, int from, int to)
{
    float peak = 0.0f;
    for (int i = from + 1; i < to; i++) peak = fmaxf(peak, fabsf(samples[i] - samples[i - 1]));
    return peak;
}

static double amplitude(const float *samples, double hz)
{
    double re = 0, im = 0;
    for (int i = N / 2; i < N; i++) {
        const double phase = 6.283185307179586 * i * hz / RATE;
        re += samples[i] * cos(phase);
        im += samples[i] * sin(phase);
    }
    return 4.0 * hypot(re, im) / N;
}

/* SHIFT knob for a whole number of semitones: the engine reads (int)(knob * 0.24 + 0.5) - 12. */
static uint8_t shift_knob(int semis) { return (uint8_t)lround((semis + 12) * 100.0 / 24.0); }

int main(void)
{
    const double hz = 41.0 * RATE / N; /* Low E, periodic across render calls. */
    for (int i = 0; i < N; i++) input[i] = 0.15f * sin(6.283185307179586 * hz * i / RATE);
    px_preset_t p;
    px_preset_base(&p);
    memset(p.on, 0, sizeof p.on);
    p.valve_on = 0;
    p.patch_volume = 50;
    p.type[PX_B_PITCH] = PX_PIT_POLYSHIFT;
    uint8_t *q = p.p[PX_B_PITCH];
    px_type_defaults(PX_B_PITCH, PX_PIT_POLYSHIFT, q);
    px_engine_init(&engine, RATE);
    px_engine_set(&engine, &p);
    render(dry);

    int bad = 0;
    p.on[PX_B_PITCH] = 1;
    q[0] = shift_knob(0);   /* SHIFT 0 */
    q[1] = 50;              /* CENTS 0 */
    q[3] = 100;  /* WINDOW 100: 1400 samples, the default */
    for (int mix = 0; mix <= 100; mix += 25) {
        q[2] = mix;
        px_engine_init(&engine, RATE);
        px_engine_set(&engine, &p);
        render(output);
        const float error = delta(output, dry, 0);
        if (error != 0.0f) {
            fprintf(stderr, "unison MIX %d differs from bypass by %.8f\n", mix, error);
            bad++;
        }
    }

    /* Glide across zero: one semitone down and back up, then up and back down, fastest glide. */
    q[2] = 100;
    const int16_t sweep[] = {-3, 3, -3, 0};
    for (unsigned k = 0; k < sizeof sweep / sizeof sweep[0]; ++k) {
        int st = sweep[k];
        q[0] = shift_knob(st);
        px_engine_knobs(&engine, &p);
        render(output);
        const float step = largest_step(output, 0, N);
        if (!isfinite(step) || step > 0.05f) {
            fprintf(stderr, "glide to SHIFT %d: largest step %.5f\n", st, step);
            bad++;
        }
    }
    /* After the last glide back to unison the output is dry again. */
    if (delta(output, dry, N - 1024) > 2e-6f) {
        fprintf(stderr, "settled error after the glide to unison: %.8f\n", delta(output, dry, N - 1024));
        bad++;
    }

    /* SHIFT 0 at full MIX stays dry: the wet voice's level at zero shift must not add a second, louder copy. */
    q[0] = shift_knob(0);
    px_engine_knobs(&engine, &p);
    render(output);
    if (delta(output, dry, N - 1024) > 2e-6f) {
        fprintf(stderr, "SHIFT 0 MIX 100 is not dry: %.8f\n", delta(output, dry, N - 1024));
        bad++;
    }

    /* A semitone still shifts: a 220 Hz sine at +1 has its energy near 233 Hz. */
    q[0] = shift_knob(1);
    q[1] = 50;
    px_engine_knobs(&engine, &p);
    for (int i = 0; i < N; i++) input[i] = 0.15f * sinf(6.283185307179586f * 220.0f * i / RATE);
    render(output);
    const double want = 220.0 * pow(2.0, 1.0 / 12.0);
    const double got = amplitude(output, want), wrong = amplitude(output, 220.0);
    if (!(got > 0.05 && got > 4.0 * wrong)) {
        fprintf(stderr, "SHIFT +1: %.1f Hz amplitude %.4f, 220 Hz %.4f\n", want, got, wrong);
        bad++;
    }

    /* WINDOW turned while it plays (100 -> 0 -> 100, 0 -> 50): the window glides, so no click, and the pitch holds.
     * The sine carries on from one render to the next (a restart would itself be a step in the wet signal). */
    static long clock_n = N;   /* the +1 render above ended at sample N - 1 */
    const uint8_t windows[] = {100, 0, 100, 50};
    for (unsigned k = 0; k < sizeof windows / sizeof windows[0]; ++k) {
        for (int i = 0; i < N; i++) input[i] = 0.15f * (float)sin(6.283185307179586 * 220.0 * (double)(clock_n + i) / RATE);
        clock_n += N;
        q[3] = windows[k];
        px_engine_knobs(&engine, &p);
        render(output);
        const float step = largest_step(output, 0, N);
        if (!isfinite(step) || step > 0.02f) {
            fprintf(stderr, "WINDOW %d: largest step %.5f\n", windows[k], step);
            bad++;
        }
        const double got_w = amplitude(output, want), wrong_w = amplitude(output, 220.0);
        if (!(got_w > 0.05 && got_w > 4.0 * wrong_w)) {
            fprintf(stderr, "WINDOW %d: %.1f Hz amplitude %.4f, 220 Hz %.4f\n", windows[k], want, got_w, wrong_w);
            bad++;
        }
    }

    if (bad) return 1;
    puts("Poly Shifter unison is dry and glides settle in both directions");
    return 0;
}
