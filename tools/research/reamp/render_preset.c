/* SPDX-License-Identifier: GPL-3.0-only
 * A raw float32 file through the engine with the preset (and the global high-pass) that usb_reamp.mjs read from the pedal.
 *   cc -O2 -Iengine tools/research/reamp/render_preset.c engine/px_dsp.c firmware/px_math.c -lm -fno-builtin -ffp-contract=off \
 *      -DPX_SR=44100.0f -DPX_OVERSAMPLE=4 -o build/render_preset
 *   build/render_preset preset.txt in.f32 out.f32 44100 gain    (gain 0.5: the pedal's ADC full scale is 0.5 in the engine) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "px_dsp.h"
int main(int argc, char **argv)   /* render_preset preset.txt in.f32 out.f32 rate gain */
{
    FILE *f = fopen(argv[1], "r"); int n, v; px_preset_t p; px_preset_base(&p);
    fscanf(f, "%d", &n);
    for (int i = 0; i < n; i++) { fscanf(f, "%d", &v); p.on[i] = (uint8_t)v; }
    for (int i = 0; i < n; i++) { fscanf(f, "%d", &v); p.type[i] = (uint8_t)v; }
    for (int i = 0; i < n; i++) for (int k = 0; k < 5; k++) { fscanf(f, "%d", &v); p.p[i][k] = (uint8_t)v; }
    for (int i = 0; i < n; i++) { fscanf(f, "%d", &v); p.order[i] = (uint8_t)v; }
    for (int i = n; i < PX_NBLK; i++) p.order[i] = (uint8_t)i;
    fscanf(f, "%d", &v); p.valve_on = (uint8_t)v; fscanf(f, "%d", &v); p.valve_drive = (uint8_t)v;
    fscanf(f, "%d", &v); p.valve_level = (uint8_t)v; fscanf(f, "%d", &v); p.patch_volume = (uint8_t)v;
    int hpf = 0; if (fscanf(f, "%d", &hpf) != 1) hpf = 0;
    fclose(f);
    FILE *g = fopen(argv[2], "rb"); fseek(g, 0, SEEK_END); long m = ftell(g) / 4; fseek(g, 0, SEEK_SET);
    float *in = malloc(m * 4), *out = malloc(m * 4); fread(in, 4, m, g); fclose(g);
    float gain = (float)atof(argv[5]); for (long i = 0; i < m; i++) in[i] *= gain;
    static px_engine e; px_engine_init(&e, (float)atof(argv[4])); px_engine_set(&e, &p);
    { px_global_t g; px_global_default(&g); g.hpf = (uint8_t)hpf; px_engine_globals(&e, &g); }
    for (long i = 0; i < m; i += 64) { long b = m - i > 64 ? 64 : m - i; px_engine_process(&e, in + i, out + i, (int)b); }
    g = fopen(argv[3], "wb"); fwrite(out, 4, m, g); fclose(g);
    return 0;
}
