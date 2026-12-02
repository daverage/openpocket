// SPDX-License-Identifier: GPL-3.0-only
#include <math.h>
#include <stdio.h>
#include "px_dsp.h"

#define RATE 44100.0f
#define BLOCK 64

static px_engine control, changed;

static px_preset_t boost(int type)
{
    px_preset_t preset = {0};
    px_order_default(preset.order);
    preset.patch_volume = 50;
    preset.on[PX_B_BST] = 1;
    preset.type[PX_B_BST] = type;
    px_type_defaults(PX_B_BST, type, preset.p[PX_B_BST]);
    return preset;
}

static int quiet_ep(void)
{
    const int voices[] = {0, 50, 100};
    const float silence[BLOCK] = {0};
    for (unsigned j = 0; j < sizeof voices / sizeof *voices; ++j) {
        px_preset_t preset = boost(PX_BST_EPBOOST);
        preset.p[PX_B_BST][1] = voices[j];
        px_engine_init(&changed, RATE);
        px_engine_set(&changed, &preset);
        for (int n = 0; n < 64; ++n) {
            float out[BLOCK];
            px_engine_process(&changed, silence, out, BLOCK);
            for (int k = 0; k < BLOCK; ++k) {
                if (!(fabsf(out[k]) < 0.00001f)) {
                    fprintf(stderr, "EP VOICE %d emits %.6f into silence at sample %d\n",
                            voices[j], out[k], n * BLOCK + k);
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int smooth_jump(int type, int knob, int from, int to, float frequency)
{
    px_preset_t preset = boost(type);
    preset.p[PX_B_BST][knob] = from;
    px_engine_init(&control, RATE);
    px_engine_set(&control, &preset);
    float samples[BLOCK], dry[BLOCK], wet[BLOCK];
    for (int b = 0; b < 128; ++b) {
        for (int k = 0; k < BLOCK; ++k)
            samples[k] = 0.1f * sinf(6.283185307f * frequency * (b * BLOCK + k) / RATE);
        px_engine_process(&control, samples, dry, BLOCK);
    }
    changed = control;
    preset.p[PX_B_BST][knob] = to;
    px_engine_knobs(&changed, &preset);
    for (int n = 0; n < 32; ++n) {
        for (int k = 0; k < BLOCK; ++k)
            samples[k] = 0.1f * sinf(6.283185307f * frequency * ((128 + n) * BLOCK + k) / RATE);
        px_engine_process(&control, samples, dry, BLOCK);
        px_engine_process(&changed, samples, wet, BLOCK);
        if (n == 0 && !(fabsf(wet[0] - dry[0]) < 0.0001f)) {
            fprintf(stderr, "BST type %d knob %d %d→%d jumps %.6f\n", type, knob, from, to, wet[0] - dry[0]);
            return 1;
        }
    }
    float difference = 0.0f;
    for (int k = 0; k < BLOCK; ++k) difference += fabsf(wet[k] - dry[k]);
    if (difference < 0.002f) {
        fprintf(stderr, "BST type %d knob %d does not reach a distinct sound\n", type, knob);
        return 1;
    }
    return 0;
}

static int latest_edit_wins(void)
{
    px_preset_t preset = boost(PX_BST_SIGNATURE);
    const float silence[BLOCK] = {0};
    float out[BLOCK];
    px_engine_init(&changed, RATE);
    px_engine_set(&changed, &preset);
    preset.p[PX_B_BST][2] = 50;
    px_engine_knobs(&changed, &preset);
    px_engine_process(&changed, silence, out, BLOCK);
    preset.p[PX_B_BST][2] = 75;
    px_engine_knobs(&changed, &preset);
    preset.p[PX_B_BST][2] = 100;
    px_engine_knobs(&changed, &preset);
    for (int n = 0; n < 32; ++n) px_engine_process(&changed, silence, out, BLOCK);
    if (changed.signature.ep_q == 100 && !changed.bst_fade && !changed.bst_edit_pending) return 0;
    fputs("BST did not finish the latest queued edit\n", stderr);
    return 1;
}

int main(void)
{
    int failed = quiet_ep();
    failed |= smooth_jump(PX_BST_ACOUSTIC, 2, 0, 100, 330.0f);
    failed |= smooth_jump(PX_BST_ACOUSTIC, 3, 25, 0, 212.7f);
    failed |= smooth_jump(PX_BST_SIGNATURE, 1, 0, 100, 330.0f);
    failed |= smooth_jump(PX_BST_SIGNATURE, 2, 10, 100, 330.0f);
    failed |= smooth_jump(PX_BST_EPBOOST, 1, 0, 100, 330.0f);
    failed |= latest_edit_wins();
    if (!failed) puts("Boost startup and live transitions are quiet");
    return failed;
}
