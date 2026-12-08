/* SPDX-License-Identifier: GPL-3.0-only
 * WP4 design B (engine/px_erb_par.h, PX_WP4_ERB): the ERB bank of POLY OCTAVE HQ run in two ranges of bands must be BIT FOR BIT the
 * single-core bank, for every split, on one thread and on two, and when the helper dies part way:
 *   - outputs and the bank's whole state (erb_pitch) hashed after every 64-sample block, against px_wp4_on = 0 (the original loop);
 *   - splits m = 0 (all on the helper) .. 26 (all on the master), the helper run inline, then on a second thread, then killed after
 *     k whole bands (the master finishes the range: the firmware's retirement path);
 *   - POLY OCTAVE HQ's settings: +1 and -1 and -24, only one of them, the RANGE taper (100, 50, 1), the plain +1 (up_stab 0), a bank
 *     at rest, voices switched on and off mid-run, and presets the path must not touch (Poly Fuzz, Ziggy: unchanged, not "wanted").
 * cc -O2 -fno-builtin -ffp-contract=off -DPX_WP4_ERB=1 -Iengine -pthread tests/engine/wp4_erb_test.c firmware/px_math.c -lm
 * (the pedal's arithmetic: no fused multiply-add, firmware/px_math.c as libm; also built with -fsanitize=thread by tests/run_tests.sh)
 */
#include "../../engine/px_dsp.c"
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

static int fails;
static unsigned chk_ok, chk_bad, chk_discard;   /* PX_WP4_CHECK: the on-device parity check's verdicts */
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); fails++; } } while (0)

typedef struct { const char *name; uint8_t on[10], type[10], p[10][5], order[10]; } P;
/* PITCH is block 2 in these: type 4 (POLY OCTAVE HQ); p = {dry, -1, +1, RANGE, -2} as the engine reads q[0..4] */
static P mk(const char *name, int dry, int dn, int up, int range, int dn2)
{
    P s = { name, {1,0,1,0,0,0,0,0,0,0}, {0,0,4,34,2,0,0,0,0,0},
      {{40,20,0,0,0},{50,30,50,100,0},{50,60,45,100,40},{50,50,50,50,50},{50,50,50,50,50},{50,50,50,50,50},{30,40,40,30,50},{65,50,50,50,0},{50,50,0,50,50},{50,0,0,0,0}}, {0,9,1,2,3,8,7,4,5,6} };
    s.p[2][0] = (uint8_t)dry; s.p[2][1] = (uint8_t)dn; s.p[2][2] = (uint8_t)up; s.p[2][3] = (uint8_t)range; s.p[2][4] = (uint8_t)dn2;
    return s;
}
static const P FUZZ = { "POLY FUZZ", {1,0,0,0,0,0,0,1,0,0}, {0,0,0,34,2,0,0,1,0,0},
    {{40,20,0,0,0},{50,30,50,100,0},{70,50,0,0,40},{50,50,50,50,50},{50,50,50,50,50},{50,50,50,50,50},{30,40,40,30,50},{60,50,60,50,100},{50,50,0,50,50},{50,0,0,0,0}}, {0,9,1,2,3,8,7,4,5,6} };
static const P ZIGGY = { "Ziggy", {1,0,0,0,0,0,0,1,1,1}, {1,0,8,34,2,0,0,1,0,7},
    {{40,20,89,100,0},{50,30,50,100,0},{100,0,20,20,100},{10,50,25,50,50},{50,50,50,50,50},{50,50,50,50,50},{22,40,30,0,0},{0,39,59,74,74},{55,55,0,50,50},{55,50,0,50,50}}, {0,1,9,2,3,8,7,4,5,6} };

#define NBLOCKS 420            /* 64 samples each: 0.6 s */
static float sig[NBLOCKS * 64];
static void setp(px_engine *e, const P *s)
{
    px_preset_t p; px_preset_base(&p);
    memcpy(p.on, s->on, 10); memcpy(p.type, s->type, 10); memcpy(p.p, s->p, 50); memcpy(p.order, s->order, 10);
    px_engine_init(e, 44100.0f); px_engine_set(e, &p);
}
static uint64_t mix(uint64_t h, const void *d, size_t n)
{
    const unsigned char *c = d;
    for (size_t i = 0; i < n; i++) h = (h ^ c[i]) * 1099511628211ull;
    return h;
}
static int h_join(void);
/* one run: the hash of every block's output and of the bank's state after it; `gate` switches the voices at blocks 140 and 280 */
static uint64_t run(const P *s, int on, int gate, int *wants, int *used)
{
    static px_engine e;
    uint64_t h = 1469598103934665603ull; float out[64];
    setp(&e, s);
    px_wp4_on = on;
    px_wp4_stat.calls = px_wp4_stat.posted = px_wp4_stat.fell = 0;
    for (int b = 0; b < NBLOCKS; b++) {
        if (gate && (b == 140 || b == 280)) {
            px_preset_t q = e.run; q.p[2][1] = b == 140 ? 0 : 60; q.p[2][2] = b == 140 ? 0 : 45;   /* both voices off, then on again */
            px_engine_knobs(&e, &q);
        }
        if (wants && b == 100) *wants = px_engine_wp4_wants(&e);
#if PX_WP4_CHECK
        if (px_wp4_chk_pending()) h_join();                        /* (as the firmware does at the start of a block: CPU1 idle) */
#endif
        px_engine_process(&e, sig + b * 64, out, 64);
#if PX_WP4_CHECK
        if (px_wp4_chk_pending()) h_join();
        for (uint32_t r; px_wp4_chk_take(&r);) { if (r == 0xFFFFFFFFu) chk_discard++; else if (r) chk_bad++; else chk_ok++; }
#endif
        h = mix(h, out, sizeof out);
        h = mix(h, &e.erb_pitch, sizeof e.erb_pitch);
    }
    if (used) *used = (int)px_wp4_stat.calls;
    return h;
}

/* ---- the helper: inline, a thread, or one that dies after `kill` whole bands ---- */
static int mode;                 /* 0 none, 1 inline, 2 thread, 3 inline + dies */
static unsigned kill_after;
static void (*volatile jobfn)(uint32_t);
static volatile uint32_t jobarg;
static atomic_int req, ack, quit;
static void *helper(void *arg)
{
    (void)arg;
    int seen = 0;
    while (!atomic_load_explicit(&quit, memory_order_acquire)) {
        if (atomic_load_explicit(&req, memory_order_acquire) != seen) {
            seen = atomic_load_explicit(&req, memory_order_acquire);
            jobfn(jobarg);
            atomic_store_explicit(&ack, seen, memory_order_release);
        }
    }
    return 0;
}
static int h_fork(void (*fn)(uint32_t), uint32_t arg)
{
    if (mode == 1 || mode == 3) {
        erb_l_job *j = &px_wp4_job;
        if (mode == 3) j->hi = j->lo + (kill_after < j->hi - j->lo ? kill_after : j->hi - j->lo);   /* it does that many whole bands and stops */
        fn(arg);
        return 1;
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

int main(void)
{
    unsigned s = 12345u;
    for (int i = 0; i < NBLOCKS * 64; i++) { s = s * 1664525u + 1013904223u; sig[i] = 0.25f * ((float)(int32_t)s / 2147483648.0f) + 0.2f * sinf(0.0373f * (float)i) + 0.15f * sinf(0.0149f * (float)i + 1.0f) * (i % 9000 < 6000 ? 1.0f : 0.1f); }
    for (int i = 300 * 64; i < 360 * 64; i++) sig[i] = 0.0f;       /* digital silence: the tails decay to exact zeros (sign of zero, denormals) */
    px_clock = 0;
    pthread_t th; pthread_create(&th, 0, helper, 0);

    const P sets[] = {
        mk("POLY OCTAVES", 40, 60, 45, 100, 40), mk("no -24", 40, 60, 45, 100, 0), mk("+1 only", 40, 0, 70, 100, 0), mk("-1 only", 40, 80, 0, 100, 0),
        mk("-24 only", 40, 0, 0, 100, 60), mk("RANGE 0 (gate off)", 40, 60, 45, 0, 40), mk("RANGE 50", 40, 60, 45, 50, 40), mk("RANGE 1", 40, 60, 45, 1, 40), mk("dry only (bank at rest)", 100, 0, 0, 100, 0),
    };
    const unsigned splits[] = { 0, 1, 4, 10, 13, 20, 25, 26, 40 };
    for (unsigned a = 0; a < sizeof sets / sizeof sets[0]; a++) {
        const P *p = &sets[a];
        for (int gate = 0; gate < 2; gate++) {
            int wants = -1, used = 0;
            mode = 0; px_wp4_fork = 0; px_wp4_join = 0;
            const uint64_t ref = run(p, 0, gate, &wants, &used);
            char w[160];
            CHECK(used == 0, "the single-core run does not touch the lanes");
            for (unsigned si = 0; si < sizeof splits / sizeof splits[0]; si++) {
                px_wp4_m = splits[si];
                mode = 0; px_wp4_fork = 0; px_wp4_join = 0;                       /* serial: both ranges on the master */
                snprintf(w, sizeof w, "%s gate %d m %u: serial two ranges == single core", p->name, gate, splits[si]);
                CHECK(run(p, 1, gate, 0, &used) == ref, w);
                if (a == 0 && !gate && si == 0) CHECK(used > 0, "the lane path is taken for POLY OCTAVES");
                mode = 1; px_wp4_fork = h_fork; px_wp4_join = h_join;             /* the helper run inline */
                snprintf(w, sizeof w, "%s gate %d m %u: helper inline == single core", p->name, gate, splits[si]);
                CHECK(run(p, 1, gate, 0, &used) == ref, w);
                mode = 2;                                                          /* the helper on another thread */
                snprintf(w, sizeof w, "%s gate %d m %u: two threads == single core", p->name, gate, splits[si]);
                CHECK(run(p, 1, gate, 0, &used) == ref, w);
                for (unsigned k = 0; k <= 3; k++) {                                /* the helper dies after k whole bands: the master finishes */
                    mode = 3; kill_after = k * 4u; if (k == 3) kill_after = 0;
                    snprintf(w, sizeof w, "%s gate %d m %u: helper dies after %u bands == single core", p->name, gate, splits[si], kill_after);
                    CHECK(run(p, 1, gate, 0, &used) == ref, w);
                }
            }
            CHECK(wants == (a != 8), "px_engine_wp4_wants: yes while a voice plays, no for a bank at rest");
        }
    }
    /* presets POLY OCTAVE's path must leave alone: the flag on changes nothing (v107: they are "wanted" for OCT FUZZ's own split) */
    {
        int wants = -1, used = 0;
        mode = 2; px_wp4_fork = h_fork; px_wp4_join = h_join; px_wp4_m = 10;
        const P *others[2] = { &FUZZ, &ZIGGY };
        for (int i = 0; i < 2; i++) {
            mode = 0; px_wp4_fork = 0; px_wp4_join = 0;
            const uint64_t ref = run(others[i], 0, 0, &wants, &used);
            CHECK(wants == 1, "Poly Fuzz and Ziggy are wanted (v107: OCT FUZZ's bank, px_erb_par.h eo_octaves_par)");
            mode = 2; px_wp4_fork = h_fork; px_wp4_join = h_join;
            CHECK(run(others[i], 1, 0, 0, &used) == ref && used == 0, "Poly Fuzz and Ziggy: no lane call, same output");
        }
    }
    /* the steady-state cost of the lane path's bookkeeping on the host: how many calls and posts a second */
#if PX_WP4_CHECK
#ifdef PX_WP4_TEST_TAMPER
    CHECK(chk_ok == 0 && chk_bad > 100, "the parity check sees a tampered output (negative control)");
#else
    CHECK(chk_ok > 1000 && chk_bad == 0, "the on-device parity check: every sampled call matches the single-core bank, bit for bit");
#endif
    printf("parity check: %u calls compared, %u mismatching, %u without a verdict\n", chk_ok + chk_bad, chk_bad, chk_discard);
#endif
    atomic_store(&quit, 1);
    pthread_join(th, 0);
    if (fails) { printf("wp4 erb: %d FAILED\n", fails); return 1; }
    printf("wp4 erb: all passed (bit-identical for every split, two threads, helper death)\n");
    return 0;
}
