/* WP5: host-side relative profile of the engine's block path on a preset (factory index = slot - 1), for the fixed per-block cost.
 * Not a pedal cycle count (register 4.6): it only ranks where a block spends its work.
 *   cc -O2 -g -fno-builtin -ffp-contract=off -Iengine tools/research/wp5/fixedcost.c firmware/px_math.c -lm -o build/fixedcost && build/fixedcost SLOT [BLOCKS]  */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "px_dsp.c"
static px_engine e;
int main(int argc, char **argv)
{
    const int slot = argc > 1 ? atoi(argv[1]) : 2, blocks = argc > 2 ? atoi(argv[2]) : 200000;
    px_preset_t p; px_preset_factory(&p, slot - 1);
    px_engine_init(&e, 44100.0f); px_engine_set(&e, &p);
    static float in[64], out[64]; uint32_t r = 1;
    for (int i = 0; i < 64; i++) { r = r * 1664525u + 1013904223u; in[i] = 0.1f * ((float)(r >> 8) / 8388608.0f - 1.0f); }
    struct timespec a, b; clock_gettime(CLOCK_MONOTONIC, &a);
    double s = 0;
    for (int k = 0; k < blocks; k++) { px_engine_process(&e, in, out, 64); s += out[3]; }
    clock_gettime(CLOCK_MONOTONIC, &b);
    printf("slot %d: %.1f ns per 64-frame call (%.3f)\n", slot, ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / blocks, s);
    return 0;
}
