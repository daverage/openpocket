/* SPDX-License-Identifier: GPL-3.0-only */
#include <math.h>
#include <stdio.h>
#include "px_dsp.c"

static px_engine engine;

static float center(const px_preset_t *p, float peak)
{
    px_engine_init(&engine, 44100.0f);
    px_engine_set(&engine, p);
    float input[64], output[64], sum = 0.0f;
    for (int block = 0; block < 720; block++) {
        for (int k = 0; k < 64; ++k)
            input[k] = peak * sinf(6.2831853f * 196.0f * (block * 64 + k) / 44100.0f);
        px_engine_process(&engine, input, output, 64);
        for (int k = 0; k < 64; ++k)
            if (!isfinite(output[k])) return NAN;
        if (block >= 656) sum += env_wah_center(&engine.flt);
    }
    return sum / 64.0f;
}

int main(void)
{
    px_preset_t p = {0};
    px_order_default(p.order);
    p.patch_volume = 50;
    p.on[PX_B_FILTER] = 1;
    p.type[PX_B_FILTER] = PX_FLT_ENVWAH;
    uint8_t *q = p.p[PX_B_FILTER];
    px_type_defaults(PX_B_FILTER, PX_FLT_ENVWAH, q);
    const float quiet = center(&p, 0.01f), normal = center(&p, 0.075f);
    const float hot = center(&p, 0.35f), hotter = center(&p, 0.5f);
    printf("Envelope Wah centers: quiet %.0f, normal %.0f, hot %.0f, hotter %.0f Hz\n",
           quiet, normal, hot, hotter);
    if (!(quiet > 350.0f && normal > quiet + 250.0f && hot > normal + 250.0f
          && hot < 1900.0f && hotter > hot + 70.0f)) return 1;
    q[0] = 0;
    const float low_sens = center(&p, 0.075f);
    q[0] = 100;
    const float high_sens = center(&p, 0.075f);
    q[2] = 100;
    return !(low_sens < normal && high_sens > normal && center(&p, 0.075f) > high_sens);
}
