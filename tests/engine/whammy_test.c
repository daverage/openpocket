/* SPDX-License-Identifier: GPL-3.0-only */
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

static float first_steps(const float *samples)
{
    float peak = 0.0f;
    for (int i = 1; i < 4096; i++) peak = fmaxf(peak, fabsf(samples[i] - samples[i - 1]));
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

static int dry_mix(px_preset_t *p, int type)
{
    p->type[PX_B_PITCH] = type;
    uint8_t *q = p->p[PX_B_PITCH];
    for (int shift = 25; shift <= 75; shift += 50) {
        q[0] = shift;
        q[1] = 0;
        px_engine_init(&engine, RATE);
        px_engine_set(&engine, p);
        render(output);
        if (delta(output, dry, 0) != 0.0f) {
            fprintf(stderr, "%s interval setting %d at MIX 0 differs from bypass\n", px_type_name(PX_B_PITCH, type), shift);
            return 1;
        }

        q[1] = 50;
        px_engine_knobs(&engine, p);
        render(output);
        q[1] = 0;
        px_engine_knobs(&engine, p);
        render(output);
        if (first_steps(output) > 0.04f || delta(output, dry, N - 1024) > 2e-6f) {
            fprintf(stderr, "%s interval setting %d does not return smoothly to dry at MIX 0\n", px_type_name(PX_B_PITCH, type), shift);
            return 1;
        }
    }

    printf("%s MIX 0 matches bypass at nonzero intervals and after a live edit\n",
           px_type_name(PX_B_PITCH, type));
    return 0;
}

int main(void)
{
    const double hz = 41.0 * RATE / N; /* Low E, periodic across render calls. */
    for (int i = 0; i < N; i++) input[i] = 0.15f * sin(6.283185307179586 * hz * i / RATE);
    px_preset_t p;
    px_preset_base(&p);
    memset(p.on, 0, sizeof p.on);
    p.valve_on = 0;
    p.patch_volume = 50;
    p.type[PX_B_PITCH] = PX_PIT_WHAMMY;
    uint8_t *q = p.p[PX_B_PITCH];
    px_type_defaults(PX_B_PITCH, PX_PIT_WHAMMY, q);
    px_engine_init(&engine, RATE);
    px_engine_set(&engine, &p);
    render(dry);

    p.on[PX_B_PITCH] = 1;
    for (int mix = 0; mix <= 100; mix += 25) {
        q[1] = mix;
        px_engine_init(&engine, RATE);
        px_engine_set(&engine, &p);
        render(output);
        const float error = delta(output, dry, 0);
        if (error != 0.0f) {
            fprintf(stderr, "unison MIX %d differs from bypass by %.8f\n", mix, error);
            return 1;
        }
    }

    q[2] = 0; /* Fastest glide is the hardest case for the dry transition. */
    const uint8_t shifts[] = {49, 51, 25, 75, 0, 100};
    for (unsigned k = 0; k < sizeof shifts; ++k) {
        q[0] = shifts[k];
        px_engine_knobs(&engine, &p);
        render(output);
        const double target = hz * pow(2.0, (shifts[k] - 50) * 0.02);
        const double level = amplitude(output, target);
        if (!isfinite(level) || level < 0.07) {
            fprintf(stderr, "SHIFT %u: target %.2f Hz, amplitude %.4f\n", shifts[k], target, level);
            return 1;
        }

        q[0] = 50;
        px_engine_knobs(&engine, &p);
        render(output);
        const float step = first_steps(output);
        if (step > 0.04f || delta(output, dry, N - 1024) > 2e-6f) {
            fprintf(stderr, "return from SHIFT %u: step %.5f, settled error %.8f\n",
                    shifts[k], step, delta(output, dry, N - 1024));
            return 1;
        }
    }

    q[2] = 5; /* GLIDE 0 is an instant 3 ms jump and ticks once as it crosses unison (the shifter changes between its up and down modes); 5 and up stay under the limit */
    const uint8_t sweep[] = {25, 75, 25};
    for (unsigned k = 0; k < sizeof sweep; ++k) {
        q[0] = sweep[k];
        px_engine_knobs(&engine, &p);
        render(output);
        const float step = first_steps(output);
        if (step > 0.04f) {
            fprintf(stderr, "fast sweep to SHIFT %u: step %.5f\n", q[0], step);
            return 1;
        }
    }

    puts("Whammy unison is dry and live glides settle in both directions");
    const int whammy = dry_mix(&p, PX_PIT_WHAMMY);
    const int harmony = dry_mix(&p, PX_PIT_HARMONY);
    return whammy || harmony;
}
