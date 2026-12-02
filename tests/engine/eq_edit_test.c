/* SPDX-License-Identifier: GPL-3.0-only */
#include <math.h>
#include <stdio.h>
#include "px_dsp.h"

enum { RATE = 44100, BLOCK = 64 };
static px_engine edited, reference;

static int check_eq(int type)
{
    px_preset_t from = {0};
    px_order_default(from.order);
    from.patch_volume = 50;
    from.on[PX_B_EQ] = 1;
    from.type[PX_B_EQ] = type;
    for (int k = 0; k < PX_NPAR; ++k) from.p[PX_B_EQ][k] = 0;
    px_preset_t to = from;
    for (int k = 0; k < PX_NPAR; ++k) to.p[PX_B_EQ][k] = 100;

    px_engine_init(&edited, RATE);
    px_engine_init(&reference, RATE);
    px_engine_set(&edited, &from);
    px_engine_set(&reference, &to);
    float in[BLOCK], out[BLOCK], target[BLOCK], error = 0, max_jump = 0, previous = 0;
    for (int block = 0; block < 480; ++block) {
        if (block == 64 || block == 68 || block == 72)
            px_engine_knobs(&edited, block == 68 ? &from : &to);
        for (int k = 0; k < BLOCK; ++k) {
            const float t = (float)(block * BLOCK + k) / RATE;
            in[k] = 0.01f * (sinf(6.2831853f * 80.0f * t) + sinf(6.2831853f * 440.0f * t));
        }
        px_engine_process(&edited, in, out, BLOCK);
        px_engine_process(&reference, in, target, BLOCK);
        if (block >= 64 && block <= 90) max_jump = fmaxf(max_jump, fabsf(out[0] - previous));
        previous = out[BLOCK - 1];
        for (int k = 0; k < BLOCK; ++k) {
            if (!isfinite(out[k])) return 1;
            if (block >= 448) error = fmaxf(error, fabsf(out[k] - target[k]));
        }
    }
    printf("%s: block-edge step %.5f, settled error %.8f\n", px_type_name(PX_B_EQ, type), max_jump, error);
    return max_jump >= 0.006f || error >= 1e-5f;
}

int main(void)
{
    const int band = check_eq(PX_EQ_5BAND);
    const int graphic = check_eq(PX_EQ_GEQ);
    const int parametric = check_eq(PX_EQ_PARAM);
    return band || graphic || parametric;
}
