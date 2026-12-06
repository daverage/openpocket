/* WP5 PL-2 proxy: is the band-outer ERB bank (WP4's kernel, engine/px_erb_par.h) run SERIALLY on one core faster than the sample-outer bank?
 * The WP4 kernel does exactly PL-2's restructure (each band's resonator over all of the block's bank samples, the cross-band terms in a second
 * pass, bit-exact). Mode 0 = the original loop (px_wp4_on = 0); mode 1 = the same kernel with no helper (px_wp4_fork = 0, m = 0: every pass on
 * the master). Host ns per 64-frame call, minimum over repeats. A host number is a proxy only (register 4.6); the plan's stop rule is < 10 %.
 *   cc -O2 -fno-builtin -ffp-contract=off -DPX_WP4_ERB=1 -Iengine tools/research/wp5/pl2_proxy.c firmware/px_math.c -lm -o build/pl2_proxy && build/pl2_proxy */
#include "px_dsp.c"
#include <stdio.h>
#include <time.h>
static px_engine e;
static float in[64], out[64];
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec; }
static double run(int mode, int dry, int dn, int up, int range, int dn2, uint64_t *hash)
{
    px_preset_t p; px_preset_base(&p);
    p.on[PX_B_GATE] = 1; p.on[PX_B_PITCH] = 1; p.type[PX_B_PITCH] = PX_PIT_POLYOCT_HQ;
    p.p[PX_B_PITCH][0] = (uint8_t)dry; p.p[PX_B_PITCH][1] = (uint8_t)dn; p.p[PX_B_PITCH][2] = (uint8_t)up; p.p[PX_B_PITCH][3] = (uint8_t)range; p.p[PX_B_PITCH][4] = (uint8_t)dn2;
    px_engine_init(&e, 44100.0f); px_engine_set(&e, &p);
    px_wp4_on = mode; px_wp4_fork = 0; px_wp4_join = 0; px_wp4_m = 0;
    uint32_t r = 7; double best = 1e18; uint64_t h = 1469598103934665603ull;
    for (int rep = 0; rep < 7; rep++) {
        double t0 = now(); const int N = 4000;
        for (int k = 0; k < N; k++) {
            for (int i = 0; i < 64; i++) { r = r * 1664525u + 1013904223u; in[i] = 0.2f * ((float)(r >> 8) / 8388608.0f - 1.0f); }
            px_engine_process(&e, in, out, 64);
            if (rep == 0) for (int i = 0; i < 64; i++) { uint32_t u; memcpy(&u, &out[i], 4); h = (h ^ u) * 1099511628211ull; }
        }
        double t = (now() - t0) / N; if (t < best) best = t;
    }
    *hash = h; return best;
}
int main(void)
{
    static const int cfg[][5] = {{55, 60, 45, 100, 40}, {55, 60, 45, 50, 40}, {0, 100, 0, 100, 0}, {55, 0, 100, 100, 0}, {100, 100, 100, 1, 100}};
    for (unsigned c = 0; c < sizeof cfg / sizeof cfg[0]; c++) {
        uint64_t h0, h1; double a = run(0, cfg[c][0], cfg[c][1], cfg[c][2], cfg[c][3], cfg[c][4], &h0), b = run(1, cfg[c][0], cfg[c][1], cfg[c][2], cfg[c][3], cfg[c][4], &h1);
        printf("dry %3d -1 %3d +1 %3d RANGE %3d -2 %3d: original %8.0f ns, band-outer serial %8.0f ns (%+.1f %%), outputs %s\n", cfg[c][0], cfg[c][1], cfg[c][2], cfg[c][3], cfg[c][4], a, b, (b / a - 1.0) * 100.0, h0 == h1 ? "identical" : "DIFFER");
    }
    return 0;
}
