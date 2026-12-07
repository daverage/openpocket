/* WP9: render raw float32 mono 44.1 kHz through LOWEST OCTAVE HQ, wet only (DRY 0, OCT -1 100, +1 0), as tools/research/pitch_qa.c's lowest_hq.
 *   cc -O2 -w -fno-builtin -ffp-contract=off -DPX_RUNS=1 [-DPX_LOW_LAYOUT=1 ...] -Iengine tools/research/ln_render.c firmware/px_math.c -lm -o build/ln_render
 *   ln_render RANGE IN.f32 OUT.f32 [IN2.f32 OUT2.f32 ...]      (the engine is re-initialised for every file) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "px_dsp.c"
static px_engine E;
int main(int argc, char **argv)
{
    if (argc < 4 || (argc - 2) % 2) { fprintf(stderr, "usage: ln_render RANGE IN OUT [IN OUT ...]\n"); return 2; }
    const int range = atoi(argv[1]);
    for (int a = 2; a + 1 < argc; a += 2) {
        FILE *f = fopen(argv[a], "rb"); if (!f) { perror(argv[a]); return 1; }
        fseek(f, 0, SEEK_END); const long n = ftell(f) / 4; fseek(f, 0, SEEK_SET);
        float *x = malloc(sizeof(float) * (size_t)n), *y = malloc(sizeof(float) * (size_t)n);
        if (fread(x, 4, (size_t)n, f) != (size_t)n) return 1; fclose(f);
        px_preset_t p; px_preset_base(&p); memset(p.on, 0, sizeof p.on); p.valve_on = 0;
        p.on[PX_B_PITCH] = 1; p.type[PX_B_PITCH] = PX_PIT_LOWEST_HQ;
        const uint8_t q[5] = {0, 100, 0, (uint8_t)range, 0}; memcpy(p.p[PX_B_PITCH], q, 5);
        px_engine_init(&E, 44100.0f); px_engine_set(&E, &p);
        for (long i = 0; i < n; i += 64) px_engine_process(&E, x + i, y + i, n - i < 64 ? (int)(n - i) : 64);
        f = fopen(argv[a + 1], "wb"); fwrite(y, 4, (size_t)n, f); fclose(f);
        free(x); free(y);
    }
    return 0;
}
