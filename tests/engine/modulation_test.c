// SPDX-License-Identifier: GPL-3.0-only
#include <math.h>
#include <stdio.h>
#include "px_dsp.h"

static px_engine engine;

static float phase_rms(px_preset_t *preset, float phase, float hz)
{
    const float rate = 48000.0f;
    const float radians = 6.283185307f * hz / rate;
    px_engine_init(&engine, rate);
    px_engine_set(&engine, preset);
    engine.mod_inc = 0.0f;
    engine.mod_ph = phase;
    float power = 0.0f;
    for (int i = 0; i < 8192; ++i) {
        float output, input = 0.006f * sinf(radians * i);
        px_engine_process(&engine, &input, &output, 1);
        if (i >= 4096) power += output * output;
    }
    return sqrtf(power / 4096.0f);
}

int main(void)
{
    const float rate = 48000.0f;
    const float radians = 6.283185307f * 997.0f / rate;
    px_preset_t preset = {0};
    px_order_default(preset.order);
    preset.patch_volume = 50;
    preset.on[PX_B_MOD] = 1;
    preset.type[PX_B_MOD] = PX_MOD_BIASTREM;
    px_type_defaults(PX_B_MOD, PX_MOD_BIASTREM, preset.p[PX_B_MOD]);
    const int shapes[] = {50, 0, 100};

    for (unsigned shape = 0; shape < sizeof(shapes) / sizeof(shapes[0]); ++shape) {
        preset.p[PX_B_MOD][2] = shapes[shape];
        px_engine_init(&engine, rate);
        px_engine_set(&engine, &preset);
        float min = 1.0f, max = 0.0f, step = 0.0f, previous = 0.0f, older = 0.0f;
        const float recurrence = 2.0f * cosf(radians);
        for (int i = 0; i < (int)rate; ++i) {
            float output, input = 0.06f * sinf(radians * i);
            px_engine_process(&engine, &input, &output, 1);
            if (i > 4800) {
                min = fminf(min, output);
                max = fmaxf(max, output);
                step = fmaxf(step, fabsf(output - recurrence * previous + older));
            }
            older = previous;
            previous = output;
        }
        if (step > 0.002f || max - min < 0.12f) {
            fprintf(stderr, "Bias Tremolo SHAPE %d: range %.6f, max sample step %.6f\n",
                    shapes[shape], max - min, step);
            return 1;
        }
    }
    puts("Bias Tremolo envelopes modulate without sample steps");
    preset.type[PX_B_MOD] = PX_MOD_PHASE90;
    px_type_defaults(PX_B_MOD, PX_MOD_PHASE90, preset.p[PX_B_MOD]);
    // At the sweep trough, the reference circuit lands near 328 Hz per stage.
    // Four equal allpasses mixed with dry cancel near 136 Hz and 792 Hz.
    float lower = phase_rms(&preset, 0.0f, 136.0f);
    float upper = phase_rms(&preset, 0.0f, 792.0f);
    float between = phase_rms(&preset, 0.0f, 328.0f);
    float moved = phase_rms(&preset, 0.65f, 792.0f);
    if (!(between > 0.003f && lower < 0.12f * between && upper < 0.12f * between && moved > 0.5f * between)) {
        fprintf(stderr, "Phase 90 notch responses %.5f %.5f; between %.5f, moved %.5f\n",
                lower, upper, between, moved);
        return 1;
    }
    puts("Phase 90 has two moving notches at the circuit-derived frequencies");

    preset.on[PX_B_MOD] = 0;
    float dry = phase_rms(&preset, 0.0f, 440.0f);
    const int mix_types[] = {PX_MOD_CHORUS, PX_MOD_DIMENSION, PX_MOD_FLANGER, PX_MOD_UNIVIBE};
    const int mix_knobs[] = {2, 1, 4, 2};
    preset.on[PX_B_MOD] = 1;
    for (unsigned i = 0; i < sizeof(mix_types) / sizeof(mix_types[0]); ++i) {
        preset.type[PX_B_MOD] = mix_types[i];
        px_type_defaults(PX_B_MOD, mix_types[i], preset.p[PX_B_MOD]);
        preset.p[PX_B_MOD][mix_knobs[i]] = 0;
        if (fabsf(phase_rms(&preset, 0.0f, 440.0f) - dry) > 1e-6f) {
            fprintf(stderr, "MOD type %d changes the dry level at MIX 0\n", mix_types[i]);
            return 1;
        }
    }
    puts("MOD MIX 0 preserves the dry level");
    return 0;
}
