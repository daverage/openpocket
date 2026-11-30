/* SIGNATURE through the engine: tone, harmonics, transient lift and clean gain. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "px_dsp.h"

enum { RATE = 44100, BLOCK = 64, SAMPLES = 512 * BLOCK };
static float input[SAMPLES], output[SAMPLES];
static px_engine engine;
static int failures;
#define CHECK(result, message) do { if (!(result)) { puts("FAIL " message); ++failures; } } while (0)

static float amplitude = 0.12f;
static void render(const px_preset_t *preset, float hz, int onset)
{
    px_engine_init(&engine, RATE);
    px_engine_set(&engine, preset);
    for (int i = 0; i < SAMPLES; i++)
        input[i] = i < onset ? 0.0f : amplitude * sinf(6.2831853f * hz * (i - onset) / RATE);
    for (int i = 0; i < SAMPLES; i += BLOCK)
        px_engine_process(&engine, input + i, output + i, BLOCK);
}

static float magnitude(float hz, int start, int count)
{
    double real = 0.0, imag = 0.0;
    for (int i = start; i < start + count; i++) {
        const double phase = 6.283185307179586 * hz * i / RATE;
        real += output[i] * cos(phase);
        imag += output[i] * sin(phase);
    }
    return (float)(2.0 * sqrt(real * real + imag * imag) / count);
}

static float sustained(const px_preset_t *preset, float hz)
{
    render(preset, hz, 0);
    return magnitude(hz, SAMPLES - RATE / 5, RATE / 5);
}

int main(void)
{
    px_preset_t preset;
    px_preset_base(&preset);
    memset(preset.on, 0, sizeof preset.on);
    preset.on[PX_B_BST] = 1;
    preset.type[PX_B_BST] = PX_BST_SIGNATURE;
    uint8_t *q = preset.p[PX_B_BST];
    px_type_defaults(PX_B_BST, PX_BST_SIGNATURE, q);
    const uint8_t defaults[] = {60, 55, 25, 30, 50};
    CHECK(memcmp(q, defaults, sizeof defaults) == 0, "voicing defaults");

    q[0] = 0; q[1] = 0; q[2] = 0; q[3] = 0;
    const float lean = sustained(&preset, 350.0f);
    q[0] = 100;
    CHECK(sustained(&preset, 350.0f) > lean * 2.4f, "BODY raises the low mids");
    q[0] = 50;
    const float low = sustained(&preset, 100.0f);
    const float high = sustained(&preset, 4800.0f);
    const float mid = sustained(&preset, 700.0f);
    q[1] = 100;
    CHECK(sustained(&preset, 700.0f) > mid * 1.4f, "FOCUS pushes the mids (v99: the Rangemaster's hump)");
    CHECK(sustained(&preset, 100.0f) < low * 0.65f, "FOCUS tightens the bass");
    CHECK(sustained(&preset, 4800.0f) > high * 1.2f, "FOCUS adds definition");

    q[1] = 0;
    const float clean = sustained(&preset, 440.0f);
    const float clean_second = magnitude(880.0f, SAMPLES - RATE / 5, RATE / 5);
    q[2] = 100;
    const float colored = sustained(&preset, 440.0f);
    const float second = magnitude(880.0f, SAMPLES - RATE / 5, RATE / 5);
    CHECK(second > clean_second * 10.0f && second / colored > 0.02f &&
          second / colored < 0.17f && fabsf(colored / clean - 1.0f) < 0.03f,   /* v99: the EP V2 core, -17 dB of 2nd at 100; the fundamental within 0.25 dB (the stage's own compression) */
          "RICHNESS adds second harmonic while preserving the fundamental");
    q[4] = 100;
    const float boosted = sustained(&preset, 440.0f);
    const float boosted_second = magnitude(880.0f, SAMPLES - RATE / 5, RATE / 5);
    CHECK(fabsf(boosted / colored - 3.9811f) < 0.04f &&
          fabsf(boosted_second / second - boosted / colored) < 0.04f,
          "LEVEL adds 12 dB independently of harmonic balance");

    q[2] = 0; q[4] = 50;
    const int onset = 4096, attack_window = RATE / 100;
    render(&preset, 900.0f, onset);
    const float attack = magnitude(900.0f, onset, attack_window);
    const float tail = magnitude(900.0f, SAMPLES - RATE / 5, RATE / 5);
    q[3] = 100;
    render(&preset, 900.0f, onset);
    CHECK(magnitude(900.0f, onset, attack_window) > attack * 1.15f, "PUNCH lifts the attack");
    CHECK(fabsf(magnitude(900.0f, SAMPLES - RATE / 5, RATE / 5) / tail - 1.0f) < 0.001f,
          "PUNCH returns to unity on sustain");

    /* v99: the same strength on a quiet input (0.0015: about -60 dBFS RMS, a quiet re-amp on the pedal) */
    q[2] = 100; q[3] = 0;
    float ratio[2];
    for (int k = 0; k < 2; k++) {
        amplitude = k ? 0.0015f : 0.12f;
        const float f = sustained(&preset, 440.0f);
        ratio[k] = magnitude(880.0f, SAMPLES - RATE / 5, RATE / 5) / f;
    }
    CHECK(ratio[1] > ratio[0] * 0.7f, "RICHNESS keeps its strength on a quiet input");
    q[2] = 0;
    float lift[2];
    for (int k = 0; k < 2; k++) {
        amplitude = k ? 0.0015f : 0.12f;
        q[3] = 0; render(&preset, 900.0f, onset); const float a0 = magnitude(900.0f, onset, attack_window);
        q[3] = 100; render(&preset, 900.0f, onset); lift[k] = magnitude(900.0f, onset, attack_window) / a0;
    }
    CHECK(logf(lift[1]) > 0.5f * logf(lift[0]), "PUNCH keeps at least half its lift (in dB) on a quiet input");   /* v99: +4.6 of +8.8 dB; v99: about +2 */
    amplitude = 0.12f;

    /* v99: the EP Booster V2 core: RICHNESS 0 is clean, 2nd harmonic rises with RICHNESS, and a hot pick reaches the circuit's one-sided clipping (3rd harmonic) */
    q[1] = 0; q[3] = 0; q[4] = 50;
    float h2[3];
    const uint8_t rv[3] = {0, 50, 100};
    for (int k = 0; k < 3; k++) { q[2] = rv[k]; const float f = sustained(&preset, 440.0f); h2[k] = magnitude(880.0f, SAMPLES - RATE / 5, RATE / 5) / f; }
    CHECK(h2[0] < 1e-4f && h2[1] > 0.03f && h2[2] > h2[1] * 1.5f, "RICHNESS: clean at 0, more 2nd harmonic as it rises");
    q[2] = 100;
    amplitude = 0.12f; float f1 = sustained(&preset, 440.0f); const float soft3 = magnitude(1320.0f, SAMPLES - RATE / 5, RATE / 5) / f1;
    amplitude = 0.5f;  f1 = sustained(&preset, 440.0f);       const float hot3 = magnitude(1320.0f, SAMPLES - RATE / 5, RATE / 5) / f1;
    CHECK(soft3 < 0.01f && hot3 > 0.1f, "RICHNESS: odd harmonics only when the stage clips on a hot input");
    amplitude = 0.12f;

    if (!failures) puts("signature_test: ok");
    return failures != 0;
}
