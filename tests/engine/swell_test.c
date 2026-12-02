/* SPDX-License-Identifier: GPL-3.0-only */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "px_dsp.h"

enum { RATE = 44100, FRAMES = 2 * RATE, REPICK = RATE };
static float input[FRAMES], output[FRAMES];
static px_engine engine;

static int repick(px_preset_t *preset, float picked, float phase)
{
    for (int i = 0; i < FRAMES; i++) {
        const float ramp = i < REPICK ? 0.0f : fminf(1.0f, (i - REPICK) / 44.0f);
        input[i] = (0.04f + (picked - 0.04f) * ramp)
            * sinf(6.2831853f * 123.0f * (i - REPICK) / RATE + phase);
    }

    px_engine_init(&engine, RATE);
    px_engine_set(&engine, preset);
    for (int i = 0; i < FRAMES; i += 64)
        px_engine_process(&engine, input + i, output + i, FRAMES - i < 64 ? FRAMES - i : 64);

    float step = 0.0f, closed = 0.0f, recovered = 0.0f;
    for (int i = REPICK; i < REPICK + 320; i++)
        step = fmaxf(step, fabsf(output[i] - output[i - 1]));
    for (int i = REPICK + 320; i < REPICK + 480; i++)
        closed = fmaxf(closed, fabsf(output[i]));
    for (int i = FRAMES - 1024; i < FRAMES; i++)
        recovered = fmaxf(recovered, fabsf(output[i]));

    if (step < 0.012f && closed < 0.01f && recovered > 0.5f * picked) return 0;
    fprintf(stderr, "repick %.2f at phase %.2f: step %.5f, closed %.5f, recovered %.5f\n",
            picked, phase, step, closed, recovered);
    return 1;
}

int main(void)
{
    px_preset_t preset;
    px_preset_base(&preset);
    memset(preset.on, 0, sizeof preset.on);
    preset.valve_on = 0;
    preset.patch_volume = 50;
    preset.on[PX_B_COMP] = 1;
    preset.type[PX_B_COMP] = PX_CMP_SWELL;
    px_type_defaults(PX_B_COMP, PX_CMP_SWELL, preset.p[PX_B_COMP]);

    /* Keep the old saved LEVEL to test the fade independently of the new default. */
    preset.p[PX_B_COMP][2] = 50;
    int failures = 0;
    for (int phase = 0; phase < 4; phase++) {
        failures += repick(&preset, 0.11f, phase * 1.5707963f);
        failures += repick(&preset, 0.34f, phase * 1.5707963f);
    }
    if (failures) return 1;
    puts("Slow Swell repicks fade down and recover");
    return 0;
}
