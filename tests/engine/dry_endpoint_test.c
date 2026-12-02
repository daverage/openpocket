/* SPDX-License-Identifier: GPL-3.0-only */
#include <math.h>
#include <stdio.h>
#include "px_dsp.h"

enum { RATE = 44100, BLOCK = 64 };
static px_engine effect, bypass;

static int check_dry_endpoint(int effect_block, int type, int mix_param)
{
    px_preset_t p = {0};
    px_order_default(p.order);
    p.patch_volume = 50;
    p.type[effect_block] = type;
    px_type_defaults(effect_block, type, p.p[effect_block]);
    px_engine_init(&bypass, RATE);
    px_engine_set(&bypass, &p);
    p.on[effect_block] = 1;
    p.p[effect_block][mix_param] = 0;
    px_engine_init(&effect, RATE);
    px_engine_set(&effect, &p);

    float input[BLOCK], wet[BLOCK], dry[BLOCK], error = 0.0f;
    for (int block = 0; block < 512; ++block) {
        if (block == 64 || block == 192) {
            p.p[effect_block][mix_param] = block == 64 ? 50 : 0;
            px_engine_knobs(&effect, &p);
        }
        for (int k = 0; k < BLOCK; ++k)
            input[k] = 0.15f * sinf(6.2831853f * 123.0f * (block * BLOCK + k) / RATE);
        px_engine_process(&effect, input, wet, BLOCK);
        px_engine_process(&bypass, input, dry, BLOCK);
        if (block < 64 || block >= 448)
            for (int k = 0; k < BLOCK; ++k) error = fmaxf(error, fabsf(wet[k] - dry[k]));
    }
    if (error > 1e-7f) {
        fprintf(stderr, "%s dry endpoint differs from bypass by %.8f\n", px_type_name(effect_block, type), error);
        return 1;
    }
    printf("%s dry endpoint matches bypass at startup and after a live edit\n", px_type_name(effect_block, type));
    return 0;
}

int main(void)
{
    static const int cases[][3] = {
        {PX_B_COMP, PX_CMP_STUDIO, 3},
        {PX_B_COMP, PX_CMP_OPTO, 2},
        {PX_B_PITCH, PX_PIT_DETUNE, 1},
        {PX_B_SFX, PX_SFX_RING, 1},
        {PX_B_SFX, PX_SFX_CRUSH, 2},
        {PX_B_SFX, PX_SFX_LOFI, 2},
        {PX_B_SFX, PX_SFX_SLICER, 1},
        {PX_B_SYN, PX_SYN_SQUARE, 3},
    };
    int failures = 0;
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i)
        failures += check_dry_endpoint(cases[i][0], cases[i][1], cases[i][2]);
    return failures != 0;
}
