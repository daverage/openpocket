/* WP5: the engine's phases (PX_PHASES) on the host, ns per call, for a factory preset (slot = index + 1). Relative only (register 4.6).
 *   cc -O2 -fno-builtin -ffp-contract=off -DPX_PHASES=1 -Iengine tools/research/wp5/phases_host.c firmware/px_math.c -lm -o build/phases_host && build/phases_host SLOT... */
#include "px_dsp.c"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static uint32_t ns_clock(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint32_t)(t.tv_sec * 1000000000ull + t.tv_nsec); }
static px_engine e;
int main(int argc, char **argv)
{
    px_clock = ns_clock;
    for (int a = 1; a < argc; a++) {
        const int slot = atoi(argv[a]), N = 100000;
        px_preset_t p; px_preset_factory(&p, slot - 1);
        px_engine_init(&e, 44100.0f); px_engine_set(&e, &p);
        static float in[64], out[64]; uint32_t r = 1;
        for (int i = 0; i < 64; i++) { r = r * 1664525u + 1013904223u; in[i] = 0.1f * ((float)(r >> 8) / 8388608.0f - 1.0f); }
        for (int k = 0; k < 2000; k++) px_engine_process(&e, in, out, 64);
        for (int k = 0; k < PX_PH_N; k++) px_ph[k] = 0;
        const uint32_t t0 = ns_clock();
        for (int k = 0; k < N; k++) px_engine_process(&e, in, out, 64);
        const double tot = (double)(ns_clock() - t0) / N, ph[4] = { (double)px_ph[0] / N, (double)px_ph[1] / N, (double)px_ph[2] / N, (double)px_ph[3] / N };
        printf("slot %2d %-16.16s total %7.0f ns/call (clock reads included): pre %5.0f in %5.0f blocks %6.0f post %5.0f\n", slot, p.name, tot, ph[0], ph[1], ph[2], ph[3]);
    }
    return 0;
}
