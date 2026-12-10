/* O2 parity: firmware/px_audio.h's dsp_out() (mute / fade bypass on steady blocks) against the function as it was before O2 (commit b5706c5,
 * frozen below), bit for bit: output floats, 24-bit PCM, and every piece of state, over randomised blocks that cover steady output, tuner
 * mute (ramp and hold), change fade (both directions, mid-ramp), NaN / Inf / overload input, clipping and volume glides.
 * The function under test is cut out of the real header by tests/run_tests.sh (build/dsp_out_new.inc); nothing is copied. Host only: this is
 * numerical parity of the C, not a target test. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#ifndef T_FR
#define T_FR 128                                 /* WP7: -DT_FR=64 runs it with the 64-frame quantum (OP_IOQ 64) */
#endif
#define T_U_(x) x##u
#define T_U(x) T_U_(x)
#define A_FR T_U(T_FR)
static uint32_t fake_ticks;
static uint32_t fm1_ticks(void) { return fake_ticks; }   /* pinned per run: a_sw1 stamps it, and the two runs must see the same time */
static float a_in_unused[A_FR], a_out[A_FR];
static int32_t a_res[A_FR];
static volatile float a_gain = 0.64f;
static volatile uint32_t a_clip, a_sw1;
static volatile uint8_t a_mute, a_tmute, a_swin, a_xft = 1, a_nan;
static float a_mg = 1.0f, a_gv = 0.64f;
static volatile float a_xf = 1.0f;

/* ---- the function before O2 (b5706c5), renamed ---- */
static void dsp_out_ref(void)                              /* a_out -> a_res: safety net, mutes, volume */
{
    /* safety net: a NaN/Inf would poison the filters forever (silence). Output silence and
     * the main loop resets the engine (audio_poll). */
    for (uint32_t i = 0; i < A_FR; i++) {
        float v = a_out[i];
        if (v != v || v > 1.0e6f || v < -1.0e6f) { a_nan = 1; break; }
    }
    /* v98: the mutes, the tuner ramp, the change fade, the volume and the soft knee in one pass (each sample's
     * operations in the order the separate passes had) */
    const int zero = a_nan || a_mute;
    const float mtg = a_tmute ? 0.0f : 1.0f, xtg = a_xft ? 1.0f : 0.0f;
    float mg = a_mg, xf = a_xf;
    const int mramp = mg != mtg, mzero = !mramp && mtg == 0.0f;
    const int xramp = xf != xtg, xzero = !xramp && xtg == 0.0f;
    const float st = xtg > xf ? 1.0f / 256.0f : -1.0f / 256.0f;
    const float g = a_gain;                            /* v38: the volume glides there (~3 ms), no zipper */
    float gv = a_gv;
    int clip = 0;
    for (uint32_t i = 0; i < A_FR; i++) {
        float o = zero ? 0.0f : a_out[i];
        if (mramp) { mg += (mtg - mg) * 0.005f; o *= mg; }       /* tuner mute, with a short ramp both ways (no click) */
        else if (mzero) o = 0.0f;
        if (xramp) {                                   /* v38: the change fade, linear, 256 samples (5.8 ms) each way */
            xf += st;
            if (st > 0.0f ? xf > 1.0f : xf < 0.0f) xf = xtg;
            o *= xf;
        } else if (xzero) o = 0.0f;
        a_out[i] = o;                                  /* (px_uaudio.h sends this to the computer: after the mutes and the fade, before MASTER) */
        /* the output: a soft knee from 0.8 of full scale (the same slope there, then bending towards full scale, which
         * it never reaches) instead of a hard clip, whose corners crackle on the loudest notes */
        gv += (g - gv) * 0.008f;
        float v = o * gv, m = v < 0.0f ? -v : v;
        if (m > 0.8f) {
            float t = (m - 0.8f) * 5.0f;
            m = 0.8f + 0.2f * t / (1.0f + t);
            v = v < 0.0f ? -m : m;
            clip = 1;
        }
        a_res[i] = (int32_t)(v * 8388607.0f);
    }
    if (mramp) { if (mtg > 0.5f ? mg > 0.999f : mg < 0.0005f) mg = mtg; a_mg = mg; }
    if (xramp) {
        a_xf = xf;
        if (xf == 1.0f && a_swin) { a_sw1 = fm1_ticks(); a_swin = 0; }
    }
    a_gv = gv;
    if (clip) a_clip++;
}
/* ---- the function under test ---- */
#include "../firmware/px_knee.h"         /* (dsp_out's soft knee, from the real header too) */
#include "dsp_out_new.inc"

typedef struct { float out[A_FR]; int32_t res[A_FR]; float gain, mg, gv, xf; uint32_t clip, sw1; uint8_t mute, tmute, swin, xft, nan; } st_t;
static void save(st_t *s) { memcpy(s->out, a_out, sizeof a_out); memcpy(s->res, a_res, sizeof a_res); s->gain = a_gain; s->mg = a_mg; s->gv = a_gv; s->xf = a_xf; s->clip = a_clip; s->sw1 = a_sw1; s->mute = a_mute; s->tmute = a_tmute; s->swin = a_swin; s->xft = a_xft; s->nan = a_nan; }
static void load(const st_t *s) { memcpy(a_out, s->out, sizeof a_out); memcpy(a_res, s->res, sizeof a_res); a_gain = s->gain; a_mg = s->mg; a_gv = s->gv; a_xf = s->xf; a_clip = s->clip; a_sw1 = s->sw1; a_mute = s->mute; a_tmute = s->tmute; a_swin = s->swin; a_xft = s->xft; a_nan = s->nan; }
static int same(const st_t *a, const st_t *b) { return !memcmp(a, b, sizeof *a); }
static uint32_t rs = 12345; static uint32_t rnd(void) { rs = rs * 1664525u + 1013904223u; return rs >> 8; }
static float frnd(void) { return (float)(rnd() & 0xFFFF) / 32768.0f - 1.0f; }

int main(void)
{
    static st_t in, r, n; long blocks = 0, active = 0, steady = 0, bad = 0;
    for (int b = 0; b < 12000; b++) {
        /* a new situation every few blocks, so steady runs, ramps and endpoints all occur */
        if (b % 7 == 0) {
            const uint32_t k = (rnd() & 1) ? 15u : rnd() % 15;     /* half the situations are steady output (no mute, no fade): the case O2 skips */
            a_mute = k == 0; a_tmute = (k == 1 || k == 2); a_xft = k != 3 && k != 4;
            a_mg = k == 15 ? 1.0f : (k % 4 == 1) ? 0.001f * (float)(rnd() % 1000) : (rnd() & 1 ? 1.0f : 0.0f);
            a_xf = k == 15 ? 1.0f : (k % 5 == 2) ? (float)(rnd() % 1001) / 1000.0f : (rnd() & 1 ? 1.0f : 0.0f);
            a_gain = (float)(rnd() % 2000) / 1000.0f; a_swin = rnd() & 1;
        }
        const float amp = (b % 11 == 0) ? 3.0f : (b % 5 == 0 ? 1.0f : 0.3f);
        for (uint32_t i = 0; i < A_FR; i++) a_out[i] = amp * frnd();
        if (b % 97 == 0) a_out[rnd() % A_FR] = 0.0f / 0.0f;   /* NaN, a huge value: the safety net */
        if (b % 211 == 0) a_out[rnd() % A_FR] = 2.0e6f;
        a_nan = 0;                                   /* sticky in the firmware (the main loop resets the engine); here only the injected blocks have it */
        fake_ticks = 1000u + (uint32_t)b;
        save(&in);
        dsp_out_ref(); save(&r);
        load(&in); dsp_out(); save(&n);
        blocks++;
        const int is_steady = !(in.nan || in.mute) && in.mg == (in.tmute ? 0.0f : 1.0f) && !(in.tmute) && in.xf == (in.xft ? 1.0f : 0.0f) && in.xft;
        if (is_steady) steady++; else active++;
        if (!same(&r, &n)) { if (bad++ < 3) printf("dsp_out: DIFFERS at block %d (mute %d tmute %d xft %d mg %g xf %g)\n", b, in.mute, in.tmute, in.xft, in.mg, in.xf); }
        load(&r);    /* carry on from the reference's state (identical when the two agree) */
    }
    if (bad) { printf("dsp_out: %ld of %ld blocks differ\n", bad, blocks); return 1; }
    printf("dsp_out: O2 identical to the pre-O2 function over %ld blocks (%ld steady, %ld with a mute / fade / NaN active): output, PCM and state bit for bit\n", blocks, steady, active);
    return 0;
}
