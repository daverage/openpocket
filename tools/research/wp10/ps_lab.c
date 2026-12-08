/* WP10 pitch-shifter lab (host only). One binary renders any pitch-shifting engine on a raw mono float32 file at 44.1 kHz in 64-frame blocks,
 * the pedal's block size, and times every block (per-block minimum over passes, as tools/research/pitch_qa.c does: scheduler noise only adds).
 *   cc -O2 -w -fno-builtin -ffp-contract=off -DPX_RUNS=1 -Iengine tools/research/wp10/ps_lab.c firmware/px_math.c -lm -o build/ps_lab
 *   build/ps_lab ENGINE SEMITONES in.f32 out.f32 [--passes N] [key=value ...]  -> one JSON line on stdout (timing, state size, options)
 * Engines: poly (POLY SHIFTER as shipped, MIX 100, WINDOW 100), whammy (WHAMMY, SHIFT is a whole multiple of 12), and the WP10 prototypes
 * registered in engine/wp10 headers (td, sp). The input high-pass and any other input condition are applied by the caller (ps_bench.py). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <time.h>
#include "px_dsp.c"
#define LAB_OPT 1
#define SR 44100
#define BLK 64
static px_engine E;
static double now_ns(void)
{
#ifdef __APPLE__
    return (double)clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
#else
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e9 + t.tv_nsec;
#endif
}
static int dcmp(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static uint8_t knob_for(int st) { return (uint8_t)((st + 12) * 100 / 24 + ((st + 12) * 100 % 24 ? 1 : 0)); }

typedef struct { int kind; double st; const char *opts[32]; int nopt; } cfg_t;
double lab_opt(const cfg_t *c, const char *k, double d);
#ifdef WP10_TD
#include "wp10/px_tdshift.h"
#endif
#ifdef WP10_SP
#include "wp10/px_spshift.h"
#endif
#ifdef WP10_SPRO
#include "wp10/px_spro.h"
static spr_t SPR; static float SPR_RING[SPR_N];
static size_t spro_lab_init(const cfg_t *c) { spr_init(&SPR, SPR_RING); spr_set_ratio(&SPR, (float)pow(2.0, c->st / 12.0)); return sizeof(spr_t) + sizeof SPR_RING; }
#endif
static void px_setup(const cfg_t *c)
{
    px_preset_t p; px_preset_base(&p); memset(p.on, 0, sizeof p.on); p.valve_on = 0;
    p.on[PX_B_PITCH] = 1;
    if (c->kind == 0) { p.type[PX_B_PITCH] = PX_PIT_POLYSHIFT; const uint8_t q[5] = {knob_for((int)lround(c->st)), 50, 100, 100, 0}; memcpy(p.p[PX_B_PITCH], q, 5); }
    else { p.type[PX_B_PITCH] = PX_PIT_WHAMMY; const uint8_t q[5] = {(uint8_t)lround((c->st / 48.0 + 0.5) * 100.0), 100, 0, 0, 0}; memcpy(p.p[PX_B_PITCH], q, 5); }
    px_engine_init(&E, (float)SR); px_engine_set(&E, &p);
}
static const char *optv(const cfg_t *c, const char *k, const char *d)
{
    size_t n = strlen(k);
    for (int i = 0; i < c->nopt; i++) if (!strncmp(c->opts[i], k, n) && c->opts[i][n] == '=') return c->opts[i] + n + 1;
    return d;
}
double lab_opt(const cfg_t *c, const char *k, double d) { const char *v = optv(c, k, 0); return v ? atof(v) : d; }
static size_t state_bytes;
static void eng_init(const cfg_t *c)
{
    switch (c->kind) {
    case 0: case 1: px_setup(c); state_bytes = sizeof(px_engine); break;
    case 4: { px_preset_t p; px_preset_base(&p); memset(p.on, 0, sizeof p.on); p.valve_on = 0; px_engine_init(&E, (float)SR); px_engine_set(&E, &p); state_bytes = 0; break; }
#ifdef WP10_TD
    case 2: state_bytes = td_lab_init(c); break;
#endif
#ifdef WP10_SP
    case 3: state_bytes = sp_lab_init(c); break;
#endif
#ifdef WP10_SPRO
    case 5: state_bytes = spro_lab_init(c); break;
#endif
    }
}
static void eng_run(const cfg_t *c, const float *x, float *y, int n)
{
    switch (c->kind) {
    case 0: case 1: case 4: px_engine_process(&E, x, y, n); break;
#ifdef WP10_TD
    case 2: td_lab_run(x, y, n); break;
#endif
#ifdef WP10_SP
    case 3: sp_lab_run(x, y, n); break;
#endif
#ifdef WP10_SPRO
    case 5: spr_process(&SPR, x, y, n); break;
#endif
    }
}
int main(int argc, char **argv)
{
    if (argc < 5) { fprintf(stderr, "usage: ps_lab ENGINE SEMITONES in.f32 out.f32 [--passes N] [key=value ...]\n"); return 2; }
    cfg_t c; memset(&c, 0, sizeof c);
    const char *en = argv[1]; c.st = atof(argv[2]);
    c.kind = !strcmp(en, "idle") ? 4 : !strcmp(en, "poly") ? 0 : !strcmp(en, "whammy") ? 1 : !strcmp(en, "td") ? 2 : !strcmp(en, "sp") ? 3 : !strcmp(en, "spro") ? 5 : -1;
    if (c.kind < 0) { fprintf(stderr, "unknown engine %s\n", en); return 2; }
    int passes = 3;
    for (int i = 5; i < argc; i++) { if (!strcmp(argv[i], "--passes") && i + 1 < argc) passes = atoi(argv[++i]); else if (c.nopt < 32) c.opts[c.nopt++] = argv[i]; }
    FILE *f = fopen(argv[3], "rb"); if (!f) { perror("in"); return 2; }
    fseek(f, 0, SEEK_END); long nb = ftell(f); fseek(f, 0, SEEK_SET); const int N = (int)(nb / 4);
    float *x = malloc(4 * (size_t)N), *y = calloc(N, 4); if (fread(x, 4, N, f) != (size_t)N) return 2; fclose(f);
    const int nblk = (N + BLK - 1) / BLK; double *tm = malloc(sizeof(double) * nblk), *ts = malloc(sizeof(double) * nblk);
    for (int ps = 0; ps < passes; ps++) {
        eng_init(&c);
        for (int a = 0, k = 0; a < N; a += BLK, k++) {
            const int n = N - a < BLK ? N - a : BLK; const double t0 = now_ns();
            eng_run(&c, x + a, y + a, n); const double dt = now_ns() - t0;
            if (ps == 0 || dt < tm[k]) tm[k] = dt;
        }
        if (ps == 0) { FILE *o = fopen(argv[4], "wb"); fwrite(y, 4, N, o); fclose(o); }
    }
    double s = 0, mx = 0; for (int k = 0; k < nblk; k++) { s += tm[k]; if (tm[k] > mx) mx = tm[k]; ts[k] = tm[k]; }
    qsort(ts, nblk, sizeof *ts, dcmp);
    printf("{\"engine\":\"%s\",\"st\":%g,\"blocks\":%d,\"ns_mean\":%.0f,\"ns_p99\":%.0f,\"ns_max\":%.0f,\"state_bytes\":%zu}\n", en, c.st, nblk, s / nblk, ts[(int)(nblk * 0.99)], mx, state_bytes);
#ifdef WP10_SPRO
    if (c.kind == 5) fprintf(stderr, "spro frames %d skipped %d late %d\n", SPR.frames, SPR.skipped, SPR.late);
#endif
#ifdef WP10_TD
    if (c.kind == 2) fprintf(stderr, "td events: resets %d spawns %d sync %d full %d maxMAC/block %d\n", TD.ev_resets, TD.ev_spawns, TD.job.nsync, TD.job.nfull, TD.macs_max);
#endif
    return 0;
}
