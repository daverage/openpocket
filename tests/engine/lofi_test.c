/* SPDX-License-Identifier: GPL-3.0-only */
#include <math.h>
#include <stdio.h>
#include "px_dsp.h"

static px_engine engine;

static float gain(const px_preset_t *p, float hz, float amplitude)
{
    px_engine_init(&engine, 44100.0f);
    px_engine_set(&engine, p);
    float input[64], output[64], in_square = 0, out_square = 0;
    for (int block = 0; block < 256; block++) {
        for (int k = 0; k < 64; k++)
            input[k] = amplitude * sinf(6.2831853f * hz * (block * 64 + k) / 44100.0f);
        px_engine_process(&engine, input, output, 64);
        if (block >= 128) for (int k = 0; k < 64; k++) {
            in_square += input[k] * input[k];
            out_square += output[k] * output[k];
        }
    }
    return sqrtf(out_square / in_square);
}

int main(void)
{
    px_preset_t p = {0};
    px_order_default(p.order);
    p.patch_volume = 50;
    p.on[PX_B_SFX] = 1;
    p.type[PX_B_SFX] = PX_SFX_LOFI;
    uint8_t *q = p.p[PX_B_SFX];
    px_type_defaults(PX_B_SFX, PX_SFX_LOFI, q);
    const float stock = gain(&p, 1000.0f, 0.025f);
    q[2] = 100;
    const float mid = gain(&p, 1000.0f, 0.025f);
    const float low = gain(&p, 100.0f, 0.025f);
    const float high = gain(&p, 10000.0f, 0.025f);
    printf("Lo-Fi Radio: stock %.2fx, full wet at 1 kHz %.2fx, lows %.2fx, highs %.2fx\n",
           stock, mid, low, high);
    return !(stock > 0.85f && stock < 1.35f && mid > 1.0f && mid < 2.25f
             && low < mid * 0.15f && high < mid * 0.15f);
}
