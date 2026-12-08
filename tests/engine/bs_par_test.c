/* SPDX-License-Identifier: GPL-3.0-only
 * v107: the bank synths' bank (engine/px_banksyn.h bs_chain_par) run in two ranges of bands must be BIT FOR BIT the single-core bs_chain,
 * for every split, on one thread and on two, and when the helper dies part way:
 *   - outputs and the bank's state (erb_syn) hashed after every 64-sample block, against px_wp4_on = 0 (the original per-sample chain);
 *   - STRINGS, CHOIR (formants), BRASS, PIPE ORGAN, the OCT pads, ARCADE without ARP; knobs moved mid-run;
 *   - ARCADE with ARP and the SQUARE voices: not taken (same output, not "wanted").
 * cc -O2 -fno-builtin -ffp-contract=off -DPX_WP4_ERB=1 -Iengine -pthread tests/engine/bs_par_test.c firmware/px_math.c -lm
 */
#include "../../engine/px_dsp.c"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); fails++; } } while (0)
#define NBLOCKS 420
static float sig[NBLOCKS * 64];
static uint64_t mix(uint64_t h, const void *d, size_t n)
{
    const unsigned char *c = d;
    for (size_t i = 0; i < n; i++) h = (h ^ c[i]) * 1099511628211ull;
    return h;
}
static int mode; static unsigned kill_after;
static void (*volatile jobfn)(uint32_t); static volatile uint32_t jobarg;
static atomic_int req, ack, quit;
static void *helper(void *arg)
{
    (void)arg; int seen = 0;
    while (!atomic_load_explicit(&quit, memory_order_acquire))
        if (atomic_load_explicit(&req, memory_order_acquire) != seen) {
            seen = atomic_load_explicit(&req, memory_order_acquire);
            jobfn(jobarg);
            atomic_store_explicit(&ack, seen, memory_order_release);
        }
    return 0;
}
static int h_fork(void (*fn)(uint32_t), uint32_t arg)
{
    if (mode == 1 || mode == 3) {
        volatile uint32_t *lo = fn == px_bs_lane_b ? &px_bs_job.lo : &px_eo_job.lo, *hi = fn == px_bs_lane_b ? &px_bs_job.hi : &px_eo_job.hi;
        if (mode == 3) *hi = *lo + (kill_after < *hi - *lo ? kill_after : *hi - *lo);
        fn(arg); return 1;
    }
    jobfn = fn; jobarg = arg;
    atomic_store_explicit(&req, atomic_load(&req) + 1, memory_order_release);
    return 1;
}
static int h_join(void)
{
    if (mode == 1) return 0;
    if (mode == 3) return -1;
    const int want = atomic_load(&req);
    while (atomic_load_explicit(&ack, memory_order_acquire) != want) { }
    return 0;
}
static uint64_t run(int blk, int type, const uint8_t q[5], int on, int *wants)
{
    static px_engine e;
    px_preset_t p; px_preset_base(&p);
    for (int b = 0; b < PX_NBLK; b++) p.on[b] = 0;
    p.on[blk] = 1; p.type[blk] = (uint8_t)type; memcpy(p.p[blk], q, 5);
    px_engine_init(&e, 44100.0f); px_engine_set(&e, &p);
    px_wp4_on = on;
    uint64_t h = 1469598103934665603ull; float out[64];
    for (int b = 0; b < NBLOCKS; b++) {
        if (b == 200) { px_preset_t r = e.run; r.p[blk][0] = (uint8_t)(100 - q[0]); r.p[blk][2] = (uint8_t)(100 - q[2]); px_engine_knobs(&e, &r); }
        if (wants && b == 100) *wants = px_engine_wp4_wants(&e);
        px_engine_process(&e, sig + b * 64, out, 64);
        h = mix(h, out, sizeof out);
        h = mix(h, &e.erb_syn, sizeof e.erb_syn); h = mix(h, &e.ofz.erb, sizeof e.ofz.erb);
    }
    return h;
}
int main(void)
{
    unsigned s = 777u;
    for (int i = 0; i < NBLOCKS * 64; i++) { s = s * 1664525u + 1013904223u; sig[i] = 0.2f * ((float)(int32_t)s / 2147483648.0f) * (i % 7000 < 300 ? 1.0f : 0.05f) + 0.25f * sinf(0.0313f * (float)i) * (i % 7000 < 5000 ? 1.0f : 0.0f) + 0.1f * sinf(0.0911f * (float)i); }
    for (int i = 330 * 64; i < 380 * 64; i++) sig[i] = 0.0f;
    px_clock = 0;
    pthread_t th; pthread_create(&th, 0, helper, 0);
    struct { const char *name; int type; uint8_t q[5]; int eligible; int blk; } T[] = {
        {"STRINGS", PX_SYN_BS_STRINGS, {50, 50, 50, 50, 50}, 1}, {"CHOIR", PX_SYN_BS_CHOIR, {30, 70, 60, 40, 50}, 1},
        {"BRASS", PX_SYN_BS_BRASS, {80, 20, 50, 60, 50}, 1}, {"PIPE ORGAN", PX_SYN_BS_PIPE, {0, 50, 100, 50, 50}, 1},
        {"PIPE ORGAN stops 3", PX_SYN_BS_PIPE, {90, 50, 30, 50, 50}, 1}, {"STRINGS OCT", PX_SYN_BS_STRINGS_OCT, {50, 50, 50, 50, 50}, 1},
        {"CHOIR OCT", PX_SYN_BS_CHOIR_OCT, {50, 50, 50, 50, 50}, 1}, {"ARCADE", PX_SYN_BS_ARCADE, {40, 0, 30, 50, 50}, 1},
        {"ARCADE ARP", PX_SYN_BS_ARCADE, {40, 60, 30, 50, 50}, 0}, {"SQ BRASS", PX_SYN_SQ_BRASS, {50, 50, 50, 50, 50}, 0},
        {"OCT FUZZ", PX_DRV_OCTFUZZ, {50, 50, 50, 50, 50}, 1, PX_B_DRIVE}, {"OCT FUZZ down only", PX_DRV_OCTFUZZ, {80, 0, 70, 30, 50}, 1, PX_B_DRIVE},
        {"OCT FUZZ up only", PX_DRV_OCTFUZZ, {0, 90, 20, 70, 50}, 1, PX_B_DRIVE}, {"OCT FUZZ no octaves, then DOWN up (taken from then on)", PX_DRV_OCTFUZZ, {0, 0, 50, 50, 50}, 0, PX_B_DRIVE},
    };
    for (unsigned a = 0; a < sizeof T / sizeof T[0]; a++) if (!T[a].blk) T[a].blk = PX_B_SYN;
    const unsigned splits[] = {0, 1, 7, 18, 30, 35, 36, 40};
    char w[160];
    for (unsigned a = 0; a < sizeof T / sizeof T[0]; a++) {
        int wants = -1;
        mode = 0; px_wp4_fork = 0; px_wp4_join = 0;
        const uint64_t ref = run(T[a].blk, T[a].type, T[a].q, 0, &wants);
        snprintf(w, sizeof w, "%s: px_engine_wp4_wants %d", T[a].name, T[a].eligible);
        CHECK(wants == T[a].eligible, w);
        for (unsigned si = 0; si < sizeof splits / sizeof splits[0]; si++) {
            px_bs_m = px_eo_m = splits[si];
            for (int md = 0; md <= 2; md++) {
                mode = md; px_wp4_fork = md ? h_fork : 0; px_wp4_join = md ? h_join : 0;
                snprintf(w, sizeof w, "%s m %u mode %d == single core", T[a].name, splits[si], md);
                px_bs_job.e = 0; px_eo_job.st = 0;
                CHECK(run(T[a].blk, T[a].type, T[a].q, 1, 0) == ref, w);
                snprintf(w, sizeof w, "%s: the split path is %s", T[a].name, T[a].eligible ? "taken" : "not taken");
                CHECK(((T[a].blk == PX_B_SYN ? (void *)px_bs_job.e : (void *)px_eo_job.st) != 0) == (T[a].eligible || strstr(T[a].name, "then DOWN up") != 0), w);
            }
            for (unsigned k = 0; k <= 2; k++) {
                mode = 3; kill_after = k * 5u; px_wp4_fork = h_fork; px_wp4_join = h_join;
                snprintf(w, sizeof w, "%s m %u helper dies after %u bands == single core", T[a].name, splits[si], kill_after);
                CHECK(run(T[a].blk, T[a].type, T[a].q, 1, 0) == ref, w);
            }
        }
    }
    atomic_store(&quit, 1); pthread_join(th, 0);
    if (fails) { printf("bank synth + OCT FUZZ split: %d FAILED\n", fails); return 1; }
    printf("bank synth + OCT FUZZ split: all passed (bit-identical for every split, two threads, helper death)\n");
    return 0;
}
