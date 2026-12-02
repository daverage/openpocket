/* SPDX-License-Identifier: GPL-3.0-only */
#include <math.h>
#include <stdio.h>
#include "px_dsp.h"

static px_engine engine;

static float render(float amplitude, int divider)
{
    px_preset_t p = {0};
    px_order_default(p.order);
    p.patch_volume = 50;
    p.on[PX_B_SFX] = 1;
    p.type[PX_B_SFX] = PX_SFX_CRUSH;
    p.p[PX_B_SFX][0] = 100;
    p.p[PX_B_SFX][1] = divider;
    p.p[PX_B_SFX][2] = 100;
    px_engine_init(&engine, 44100.0f);
    px_engine_set(&engine, &p);
    float peak = 0.0f, input[64], output[64];
    for (int block = 0; block < 256; ++block) {
        for (int k = 0; k < 64; ++k)
            input[k] = amplitude * sinf(6.2831853f * 196.0f * (block * 64 + k) / 44100.0f);
        px_engine_process(&engine, input, output, 64);
        for (int k = 0; k < 64; ++k) {
            if (!isfinite(output[k])) return INFINITY;
            peak = fmaxf(peak, fabsf(output[k]));
        }
    }
    return peak;
}

int main(void)
{
    for (int divider = 0; divider <= 100; divider += 100) {
        const float quiet = render(0.025f, divider);
        const float hot = render(0.35f, divider);
        const float tail = render(0.008f, divider);
        printf("Two-bit SR DIV %d: quiet %.5f, hot %.5f, tail %.5f\n", divider, quiet, hot, tail);
        if (quiet < 0.015f || quiet > 0.06f || hot < 0.25f || hot > 0.50f || tail > 1e-6f)
            return 1;
    }
    return 0;
}
