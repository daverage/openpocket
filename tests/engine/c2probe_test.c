/* SPDX-License-Identifier: GPL-3.0-only
 * WP4 contention probe, the workloads' side (engine/px_dsp.c px_c2p_*, OP_C2PROBE): they must not touch anything the engine's job owns.
 *   - the engine's px_os_* scratch and the ERB tables keep their bytes through any number of chunks;
 *   - the guard words around the private blocks hold, and fail when a word is overwritten;
 *   - the engine's OUTPUT and its whole STATE are bit for bit the same with the workloads running beside it on another thread
 *     as without them, for the three presets the experiment uses (Poly Fuzz, Poly Octaves, Ziggy: ERB bank, DRIVE oversampling, triode);
 *   - the workloads' own results are finite and move (a bank at zero would be a free ride).
 * cc -O2 -fno-builtin -ffp-contract=off -DOP_C2PROBE=1 -Iengine -pthread tests/engine/c2probe_test.c firmware/px_math.c -lm
 * It includes the engine's source so the file's statics (px_os_*, the ERB tables) are in reach.
 */
#include "../../engine/px_dsp.c"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); fails++; } } while (0)

typedef struct { const char *name; uint8_t on[10], type[10], p[10][5], order[10]; } P;
static const P PRE[3] = {
  { "POLY FUZZ", {1,0,0,0,0,0,0,1,0,0}, {0,0,0,34,2,0,0,1,0,0},
    {{40,20,0,0,0},{50,30,50,100,0},{70,50,0,0,40},{50,50,50,50,50},{50,50,50,50,50},{50,50,50,50,50},{30,40,40,30,50},{60,50,60,50,100},{50,50,0,50,50},{50,0,0,0,0}}, {0,9,1,2,3,8,7,4,5,6} },
  { "POLY OCTAVES", {1,0,1,0,0,0,0,0,0,0}, {0,0,4,34,2,0,0,0,0,0},
    {{40,20,0,0,0},{50,30,50,100,0},{55,60,45,100,40},{50,50,50,50,50},{50,50,50,50,50},{50,50,50,50,50},{30,40,40,30,50},{65,50,50,50,0},{50,50,0,50,50},{50,0,0,0,0}}, {0,9,1,2,3,8,7,4,5,6} },
  { "Ziggy", {1,0,0,0,0,0,0,1,1,1}, {1,0,8,34,2,0,0,1,0,7},
    {{40,20,89,100,0},{50,30,50,100,0},{100,0,20,20,100},{10,50,25,50,50},{50,50,50,50,50},{50,50,50,50,50},{22,40,30,0,0},{0,39,59,74,74},{55,55,0,50,50},{55,50,0,50,50}}, {0,1,9,2,3,8,7,4,5,6} },
};
#define NBLOCKS 700            /* 64 samples each: 1 s */
static float sig[NBLOCKS * 64];
static px_engine ea, eb;
static void setp(px_engine *e, const P *s, int valve)
{
    px_preset_t p; px_preset_base(&p);
    memcpy(p.on, s->on, 10); memcpy(p.type, s->type, 10); memcpy(p.p, s->p, 50); memcpy(p.order, s->order, 10);
    p.valve_on = (uint8_t)valve;
    px_engine_init(e, 44100.0f); px_engine_set(e, &p);
}
static uint64_t run(px_engine *e, volatile int *live)
{
    uint64_t h = 1469598103934665603ull; float out[64];
    for (int b = 0; b < NBLOCKS; b++) {
        px_engine_process(e, sig + b * 64, out, 64);
        for (int i = 0; i < 64; i++) { uint32_t u; memcpy(&u, &out[i], 4); h = (h ^ u) * 1099511628211ull; }
        if (live) (void)*live;
    }
    return h;
}
static volatile int stop;
static void *hammer(void *arg)
{
    px_engine *e = arg;
    while (!stop) { for (int i = 0; i < 4; i++) px_c2p_erb_chunk(e); for (int i = 0; i < 4; i++) px_c2p_drive_chunk(); }
    return 0;
}

int main(void)
{
    unsigned s = 12345u;
    for (int i = 0; i < NBLOCKS * 64; i++) { s = s * 1664525u + 1013904223u; sig[i] = 0.3f * ((float)(int32_t)s / 2147483648.0f) + (i % 5000 < 3000 ? 0.2f * sinf(0.03f * (float)i) : 0.0f); }

    /* ownership: the file's shared scratch and tables untouched by any number of chunks */
    setp(&ea, &PRE[0], 0);
    px_c2p_init(&ea);
    CHECK(px_c2p_guard_ok(), "guards intact after init");
    for (int i = 0; i < 4 * PX_MAX_BLOCK; i++) px_os_d[i] = (float)(i + 1);
    for (int i = 0; i < 2 * PX_MAX_BLOCK; i++) px_os_m[i] = (float)(-i - 1);
    for (int i = 0; i < PX_OVERSAMPLE * PX_MAX_BLOCK; i++) { px_os_t[i] = 3.0f + (float)i; px_os_u[i] = 5.0f + (float)i; }
    static px_erb_band ob[ERB_O_BANDS], pb[ERB_P_BANDS], b0[PX_ERB_BANDS];
    memcpy(ob, erb_oband, sizeof ob); memcpy(pb, erb_pband, sizeof pb); memcpy(b0, erb_band, sizeof b0);
    static px_engine snap; memcpy(&snap, &ea, sizeof ea);
    float acc = 0;
    for (int i = 0; i < 20000; i++) { px_c2p_erb_chunk(&ea); px_c2p_drive_chunk(); acc += c2p_D.x[0] + c2p_D.x[7]; }
    CHECK(isfinite(acc), "workload output finite");
    int same = 1;
    for (int i = 0; i < 4 * PX_MAX_BLOCK; i++) same &= px_os_d[i] == (float)(i + 1);
    for (int i = 0; i < 2 * PX_MAX_BLOCK; i++) same &= px_os_m[i] == (float)(-i - 1);
    for (int i = 0; i < PX_OVERSAMPLE * PX_MAX_BLOCK; i++) same &= px_os_t[i] == 3.0f + (float)i && px_os_u[i] == 5.0f + (float)i;
    CHECK(same, "px_os_* scratch untouched");
    CHECK(!memcmp(ob, erb_oband, sizeof ob) && !memcmp(pb, erb_pband, sizeof pb) && !memcmp(b0, erb_band, sizeof b0), "ERB tables untouched");
    CHECK(!memcmp(&snap, &ea, sizeof ea), "engine bytes untouched (it is only an address to W0)");
    CHECK(px_c2p_guard_ok(), "guards intact after 20,000 chunks");
    double e0 = 0; for (int i = 0; i < 32; i++) e0 += fabs(c2p_E.st.z1[i % PX_ERB_OBANDS].r) + fabs(c2p_E.st.up2[i]);
    CHECK(e0 > 0.0, "the private bank moves (not a free ride)");
    CHECK(c2p_D.d.dcs != 0.0f || c2p_D.hb[0].x[0] != 0.0f, "the private clipper moves");
    c2p_E.g1[3] ^= 1u; CHECK(!px_c2p_guard_ok(), "a broken guard is seen"); c2p_E.g1[3] ^= 1u; CHECK(px_c2p_guard_ok(), "and cleared");

    /* parity: the engine beside the hammering thread against the engine alone, output and whole state */
    for (int k = 0; k < 3; k++) {
        for (int valve = 0; valve < 2; valve++) {
            setp(&ea, &PRE[k], valve); setp(&eb, &PRE[k], valve);
            px_c2p_init(&ea);
            const uint64_t h0 = run(&ea, 0);
            stop = 0; pthread_t th; pthread_create(&th, 0, hammer, &eb);
            const uint64_t h1 = run(&eb, 0);
            stop = 1; pthread_join(th, 0);
            char w[96];
            snprintf(w, sizeof w, "%s valve %d: output bit for bit with the workloads beside it", PRE[k].name, valve);
            CHECK(h0 == h1, w);
            snprintf(w, sizeof w, "%s valve %d: engine state bit for bit", PRE[k].name, valve);
            CHECK(!memcmp(&ea, &eb, sizeof ea), w);
            printf("  %-13s valve %d  %016llx %s\n", PRE[k].name, valve, (unsigned long long)h1, h0 == h1 ? "same" : "DIFFERENT");
        }
    }
    CHECK(px_c2p_guard_ok(), "guards intact after the parity runs");
    printf(fails ? "c2probe engine: %d FAILED\n" : "c2probe engine: all passed\n", fails);
    return fails != 0;
}
