/* SPDX-License-Identifier: GPL-3.0-only
 * v107 leveller (px_global_t.lvl): off changes nothing; on, the chain's own gain is corrected to the target and the player's level controls stay.
 *   cc -O2 -Iengine tests/engine/leveller_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/leveller_test && build/leveller_test */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "px_dsp.h"
#define SR 44100
#define SECS 6
static float in[SR * SECS], out[SR * SECS];
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); } else { printf("ok: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void guitar(void)                               /* a plucked note every half second: decaying harmonics of 110 .. 330 Hz */
{
    static const float F[4] = {110.0f, 147.0f, 196.0f, 330.0f};
    for (int i = 0; i < SR * SECS; i++) {
        const int note = i / (SR / 2), t = i % (SR / 2); const float f = F[note & 3], env = 0.25f * expf(-(float)t / (0.25f * SR));
        float s = 0; for (int h = 1; h <= 6; h++) s += sinf(2.0f * 3.14159265f * f * h * (float)t / SR) / (float)h;
        in[i] = env * s;
    }
}
static double rms_db(const float *x, int a, int b) { double s = 0; for (int i = a; i < b; i++) s += (double)x[i] * x[i]; return 10 * log10(s / (b - a) + 1e-30); }
static px_engine e;
static double run(const px_preset_t *p, int lvl)       /* the output against the input over the last two seconds, dB */
{
    px_global_t g; px_global_default(&g); g.lvl = (uint8_t)lvl;
    px_engine_init(&e, SR); px_engine_globals(&e, &g); px_engine_set(&e, p);
    for (int at = 0; at < SR * SECS; at += 64) px_engine_process(&e, in + at, out + at, 64);
    return rms_db(out, SR * (SECS - 2), SR * SECS) - rms_db(in, SR * (SECS - 2), SR * SECS);
}
static void plain(px_preset_t *p) { px_preset_base(p); p->on[PX_B_GATE] = 0; }
static void with(px_preset_t *p, int b, int t) { plain(p); p->on[b] = 1; p->type[b] = (uint8_t)t; px_type_defaults(b, t, p->p[b]); }

int main(void)
{
    guitar();
    px_preset_t p; double a, b;

    plain(&p); a = run(&p, 0);
    CHECK(fabs(a) < 0.5, "nothing on, leveller off: as loud as the guitar (%+.2f dB)", a);
    { static float ref[SR * SECS]; px_global_t g; px_global_default(&g);   /* off is the engine as it was: no globals call at all */
      px_engine_init(&e, SR); px_engine_set(&e, &p); for (int at = 0; at < SR * SECS; at += 64) px_engine_process(&e, in + at, ref + at, 64);
      run(&p, 0); CHECK(!memcmp(ref, out, sizeof out), "leveller off: bit-identical to the engine without it"); (void)g; }

    with(&p, PX_B_EQ, PX_EQ_5BAND); for (int k = 0; k < 5; k++) p.p[PX_B_EQ][k] = 85;
    a = run(&p, 0); b = run(&p, 1);
    CHECK(a > 5.0 && fabs(b) < 1.5, "EQ every band up (a tone, not a level control): %+.1f dB off, %+.1f dB levelled", a, b);

    with(&p, PX_B_BST, PX_BST_SIGNATURE); p.p[PX_B_BST][4] = 75;   /* LEVEL +6 dB: the player's own */
    a = run(&p, 1);
    with(&p, PX_B_BST, PX_BST_SIGNATURE); b = run(&p, 1);
    CHECK(fabs(a - b - 6.0) < 1.0, "SIGNATURE LEVEL +6 dB stays +6 dB with the leveller (%+.1f dB over its default)", a - b);

    plain(&p); a = run(&p, 7);
    CHECK(fabs(a - 6.0) < 1.0, "target +6 dB: the guitar alone comes out 6 dB louder (%+.1f dB)", a);

    plain(&p); p.patch_volume = 60;   /* +3 dB after the leveller */
    a = run(&p, 7);
    CHECK(fabs(a - 9.0) < 1.0, "patch volume +3 dB over the target stays (%+.1f dB)", a);

    with(&p, PX_B_SYN, PX_SYN_BS_STRINGS);
    a = run(&p, 1);
    CHECK(fabs(a) < 2.0, "STRINGS at its defaults, levelled to the guitar (%+.1f dB)", a);

    memset(in, 0, sizeof in); plain(&p); run(&p, 7);
    int bad = 0; for (int i = 0; i < SR * SECS; i++) bad |= !isfinite(out[i]) || fabsf(out[i]) > 1e-3f;
    CHECK(!bad && fabs(px_engine_leveller_db(&e) - 6.0) < 0.01, "silence: nothing measured, the correction stays at its start (%.2f dB)", px_engine_leveller_db(&e));

    printf(fails ? "leveller_test: %d FAILED\n" : "leveller_test: all passed\n", fails);
    return fails != 0;
}
