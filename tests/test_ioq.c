/* WP7: the audio quantum (OP_IOQ, firmware/px_audio.h): the engine's output through the firmware's own dsp_out() with 128-frame blocks (the release)
 * against 64-frame blocks (the research flag), bit for bit.
 *   cc ... -DT_FR=128|64 tests/test_ioq.c px_math.c  ->  prints one line per preset: "<preset> <fnv of every 24-bit output word>"; tests/run_tests.sh builds both
 *   and compares the two outputs. The engine is called with 64 frames either way (PX_MAX_BLOCK), so only dsp_out()'s per-block handling can differ:
 *   the steady output must be identical; the transitions (tuner mute, change fade) are compared by their largest difference (the ramp's end is
 *   checked once a block: up to 64 frames apart).
 * dsp_out() is the real one, cut out of firmware/px_audio.h (tests/dsp_out_extract.sh); nothing is copied. Host only: numerical parity of the C. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "px_dsp.c"
#ifndef T_FR
#define T_FR 128
#endif
#define T_U_(x) x##u
#define T_U(x) T_U_(x)
#define A_FR T_U(T_FR)
static uint32_t fake_ticks;
static uint32_t fm1_ticks(void) { return fake_ticks; }
static float a_out[A_FR];
static int32_t a_res[A_FR];
static volatile float a_gain = 0.64f;
static volatile uint32_t a_clip, a_sw1;
static volatile uint8_t a_mute, a_tmute, a_swin, a_xft = 1, a_nan;
static float a_mg = 1.0f, a_gv = 0.64f;
static volatile float a_xf = 1.0f;
#include "../firmware/px_knee.h"         /* (dsp_out's soft knee, from the real header too) */
#include "dsp_out_new.inc"

static float testsig(uint32_t n)                         /* a plucked saw and its fifth, walking notes (px_audio.h OP_TESTSIG), at -12 dBFS */
{
    static const float HZ[8] = {82.4f, 110.0f, 146.8f, 196.0f, 246.9f, 329.6f, 196.0f, 110.0f};
    static float ph[2], env;
    static uint32_t k;
    if (n == 0) { ph[0] = ph[1] = 0.0f; env = 0.25f; k = 0; }
    if (n && n % 17640u == 0) { k = (k + 1u) & 7u; env = 0.25f; }
    const float f = HZ[k] / 44100.0f;
    ph[0] += f; if (ph[0] >= 1.0f) ph[0] -= 1.0f;
    ph[1] += f * 1.4983f; if (ph[1] >= 1.0f) ph[1] -= 1.0f;
    env *= 0.99995f;
    return env * ((2.0f * ph[0] - 1.0f) + 0.6f * (2.0f * ph[1] - 1.0f));
}
/* one pass of the pedal's dsp_block() at this quantum (px_audio.h): the engine in 64-frame calls, then dsp_out() */
static px_engine e;
static float in[A_FR];
static void block(void)
{
    for (uint32_t o = 0; o < A_FR; o += PX_MAX_BLOCK) px_engine_process(&e, in + o, a_out + o, PX_MAX_BLOCK);
    dsp_out();
}
static uint32_t fnv(uint32_t h, int32_t v) { return (h ^ (uint32_t)v) * 16777619u; }
int main(int argc, char **argv)
{
    const int dump = argc > 1;                           /* a file of the transition scenario's output words, for the comparison */
    FILE *df = dump ? fopen(argv[1], "wb") : 0;
    static const int presets[] = {2, 8, 18, 6, 19, 22, 23, 3, 11, 12};   /* clean, Poly Fuzz, Poly Octaves, a fuzz, pitch, organ, strings ... */
    for (unsigned pi = 0; pi < sizeof presets / sizeof *presets; pi++) {
        px_preset_t p; px_preset_factory(&p, presets[pi] - 1);
        px_engine_init(&e, 44100.0f); px_engine_set(&e, &p);
        a_gv = 0.64f; a_xf = 1.0f; a_mg = 1.0f; a_tmute = 0; a_xft = 1; a_nan = 0; a_mute = 0;
        uint32_t h = 2166136261u, n = 0, nb = 1033u * 128u / A_FR;       /* 3 s, a whole number of 128-frame blocks */
        for (uint32_t b = 0; b < nb; b++) {
            for (uint32_t i = 0; i < A_FR; i++) in[i] = testsig(n++);
            block();
            for (uint32_t i = 0; i < A_FR; i++) h = fnv(h, a_res[i]);
        }
        printf("preset %2d %-14s %08x\n", presets[pi], p.name, h);
    }
    /* transitions: the tuner mute fades out and in, the change fade out and in, the volume knob, at the same sample in both quanta */
    {
        px_preset_t p; px_preset_factory(&p, 8 - 1);
        px_engine_init(&e, 44100.0f); px_engine_set(&e, &p);
        a_gv = 0.64f; a_xf = 1.0f; a_mg = 1.0f; a_tmute = 0; a_xft = 1; a_nan = 0; a_mute = 0;
        uint32_t n = 0; double worst = 0.0;
        const uint32_t total = 344u * 128u, ev[4] = {5120u, 10240u, 20480u, 30720u};   /* all multiples of 128 frames */
        for (uint32_t b = 0; b < total / A_FR; b++) {
            const uint32_t at = b * A_FR;
            if (at == ev[0]) a_tmute = 1;
            if (at == ev[1]) a_tmute = 0;
            if (at == ev[2]) a_xft = 0;
            if (at == ev[3]) a_xft = 1;
            if (at == 15360u) a_gain = 0.3f;
            for (uint32_t i = 0; i < A_FR; i++) in[i] = testsig(n++);
            block();
            for (uint32_t i = 0; i < A_FR; i++) { const int32_t w = a_res[i]; if (df) fwrite(&w, 4, 1, df); }
        }
        (void)worst;
    }
    if (df) fclose(df);
    return 0;
}
