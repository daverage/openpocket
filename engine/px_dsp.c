/* OpenPocket — guitar sound engine v3 (see px_dsp.h)
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Engine rules (learned on the pedal):
 *  - single precision everywhere (AC791N float FPU), never double;
 *  - coefficients are computed in px_engine_set (outside real time); processing is only + and x;
 *  - no modulo in hot loops; anti-denormal offset at the input;
 *  - ALWAYS verify with firmware/px_math.c (the pedal's libm), never the PC libm.
 *
 * Voicing sources (circuit analyses, datasheets, manuals): ElectroSmash (TS808, RAT, DS-1, Big Muff, Fuzz Face,
 * Klon, Distortion+, Bluesbreaker), Electric Druid, R.G. Keen / GEOFEX, Rob Robinette & Duncan's TSC (amp tone
 * stacks), Celestion / Jensen / EV / JBL speaker curves, Roland/Boss/Ampeg/Electro-Harmonix manuals.
 */
#include "px_dsp.h"
#include "px_triode_table.h"
/* v40: on the pedal the audio path runs from RAM, as the stock firmware's does: firmware/build.sh compiles this file with
 * -ffunction-sections and tools/ramcode.py moves the per-block functions (px_engine_part, the delay and reverb loops,
 * the NAM network, the oversampling, the IR...) and the hand-written routines into the RAM code window, which sits
 * within call range of the flash (firmware/app.ld). Nothing to mark here: the code is the compiler's, unchanged. */
#define PX_HOT
#define PX_INL
#define PX_AINL __attribute__((always_inline))
#ifndef PX_RUNS
#define PX_RUNS 1                                      /* v40.4: 0 = every block sample by sample, as before ("blocks over a run of
                                                          samples", below): the Bluetooth test image, whose flash is full
                                                          (firmware/build.sh). The same output, more DSP time */
#endif
#include <math.h>
#include <stddef.h>
#include <string.h>
#ifdef __PI32V2__   /* on the pedal: a buffer out of the 96 KB RAM. v40.4: in the 24 KB below it (firmware/app.ld .bss_lo); it was in
                     * the free end of the RAM code window (.bss_hi), which the audio path's code now needs */
#define PX_LO(name) __attribute__((section(".bss.lo." #name)))
#define PX_POOL_TAIL(name) __attribute__((section(".pool.tail." #name)))   /* after the pool's own buffers (app.ld) */
#else
#define PX_LO(name)
#define PX_POOL_TAIL(name)
#endif

#define PI_F 3.14159265f
/* v49: the octave voices kept at v48's level (the mean over the bundled chords, lead and riff loops, through POLY
 * OCTAVE HQ: tools/sim/px_engine.wasm of v48 against v49) */
#define ERB_GAIN_UP   0.631f                           /* v62: the 26-band bank at the 29-band one's wet level (loops) */
#define ERB_GAIN_DOWN 1.451f
#ifndef PX_SUB2_LEVEL
#define PX_SUB2_LEVEL 1.79f                            /* v64: OCT -2 at OCT -1's wet level, same setting (loops) */
#endif
#ifndef ERB_GAIN_DOWN2
#define ERB_GAIN_DOWN2 1.0f                            /* v64: the -24 voice (calibrated in rc_pitch's level) */
#endif
#ifndef ERB_GAIN_UP2
#define ERB_GAIN_UP2  0.46f                            /* v49: the 2' at CHURCH ORGAN's level (its shifter's, -6.7 dB) */
#endif

/* ================================================================ tools ===== */
static inline float px_tanh(float x)                   /* rational, err < 1e-3 on [-3,3] */
{
    if (x < -3.0f) return -1.0f;
    if (x >  3.0f) return  1.0f;
    float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}
static inline float px_abs(float x) { return x < 0.0f ? -x : x; }
static inline float lfo_sin(float ph)                  /* parabolic sine, ph in [0,1) -> -1..1 */
{
    if (ph < 0.5f) return 16.0f * ph * (0.5f - ph);
    ph -= 0.5f;
    return -16.0f * ph * (0.5f - ph);
}
static inline float sin_hq(float ph)                   /* refined parabola (0.1 % error): audio-rate carrier */
{
    float y = lfo_sin(ph);
    return 0.225f * (y * px_abs(y) - y) + y;
}
static inline float lfo_tri(float ph) { return 4.0f * px_abs(ph - 0.5f) - 1.0f; }
static inline float f01(uint8_t v) { return (float)(v > 100 ? 100 : v) * 0.01f; }
static inline float db2lin(float db) { return powf(10.0f, db / 20.0f); }
static inline float wrap1(float ph) { if (ph >= 1.0f) ph -= 1.0f; else if (ph < 0.0f) ph += 1.0f; return ph; }
static float onepole_k(float sr, float sec) { return 1.0f - expf(-1.0f / (sec * sr)); }

#include "px_erb.h"                          /* v98: the ERB octave bank (POLY OCTAVE HQ, OCT FUZZ, ORGAN) */
/* Match the HQ bank's voices to the delay-line Poly Octave at the same settings. */
static float octave_down_level(float level, int hq) { return (level * 1.2f) * (hq ? 1.50f : 1.0f); }
static float octave_up_level(float level, int hq) { return level * (hq ? 3.02f : 1.0f); }

static void bq_reset(px_bq *b) { b->z1 = b->z2 = 0.0f; }
static inline float bq_run(px_bq *b, float x)
{
    float y = b->b0 * x + b->z1;
    b->z1 = b->b1 * x - b->a1 * y + b->z2;
    b->z2 = b->b2 * x - b->a2 * y;
    return y;
}
/* the same over a buffer, in place: the coefficients and state in registers through the loop (same operations, same
 * result as bq_run sample by sample) */
static void bq_block(px_bq *q, float *b, int n)
{
    const float b0 = q->b0, b1 = q->b1, b2 = q->b2, a1 = q->a1, a2 = q->a2;
    float z1 = q->z1, z2 = q->z2;
    for (int k = 0; k < n; k++) {
        const float x = b[k], y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        b[k] = y;
    }
    q->z1 = z1;
    q->z2 = z2;
}
/* two filters in series over a buffer, interleaved: the first on sample k while the second does sample k-1, so that
 * their two feedback loops overlap in the FPU instead of waiting for each other (same operations per filter, same
 * result as bq_block twice) */
static void bq_block2(px_bq *p, px_bq *q, float *b, int n)
{
    if (n <= 0) return;
    const float pb0 = p->b0, pb1 = p->b1, pb2 = p->b2, pa1 = p->a1, pa2 = p->a2;
    const float qb0 = q->b0, qb1 = q->b1, qb2 = q->b2, qa1 = q->a1, qa2 = q->a2;
    float pz1 = p->z1, pz2 = p->z2, qz1 = q->z1, qz2 = q->z2;
    float x = b[0], pend = pb0 * x + pz1;
    pz1 = pb1 * x - pa1 * pend + pz2;
    pz2 = pb2 * x - pa2 * pend;
    for (int k = 1; k < n; k++) {
        const float xp = b[k], yp = pb0 * xp + pz1;
        pz1 = pb1 * xp - pa1 * yp + pz2;
        pz2 = pb2 * xp - pa2 * yp;
        const float u = pend, yq = qb0 * u + qz1;
        qz1 = qb1 * u - qa1 * yq + qz2;
        qz2 = qb2 * u - qa2 * yq;
        b[k - 1] = yq;
        pend = yp;
    }
    {
        const float u = pend, yq = qb0 * u + qz1;
        qz1 = qb1 * u - qa1 * yq + qz2;
        qz2 = qb2 * u - qa2 * yq;
        b[n - 1] = yq;
    }
    p->z1 = pz1; p->z2 = pz2; q->z1 = qz1; q->z2 = qz2;
}
uint32_t (*px_clock)(void);                            /* v38: a clock for the per-block times (px_engine.pf), or none */
/* a chain of filters over a buffer, two at a time */
static void bq_chain(px_bq *f, int nf, float *b, int n)
{
    int c = 0;
    for (; c + 1 < nf; c += 2) bq_block2(&f[c], &f[c + 1], b, n);
    if (c < nf) bq_block(&f[c], b, n);
}
static void bq_set(px_bq *b, float b0, float b1, float b2, float a0, float a1, float a2)
{
    float z1 = b->z1, z2 = b->z2;                      /* keep state: no click on change */
    b->b0 = b0 / a0; b->b1 = b1 / a0; b->b2 = b2 / a0; b->a1 = a1 / a0; b->a2 = a2 / a0;
    b->z1 = z1; b->z2 = z2;
}
/* Normalized biquad denominators have a convex stability region. Keep
 * the filter memories while moving their coefficients along this line. */
static inline void bq_glide(px_bq *b, const px_bq *target, float k)
{
    if (k == 1.0f) {
        bq_set(b, target->b0, target->b1, target->b2, 1.0f, target->a1, target->a2);
        return;
    }
    b->b0 += (target->b0 - b->b0) * k;
    b->b1 += (target->b1 - b->b1) * k;
    b->b2 += (target->b2 - b->b2) * k;
    b->a1 += (target->a1 - b->a1) * k;
    b->a2 += (target->a2 - b->a2) * k;
}
static float clampf_hz(float fs, float f) { if (f > fs * 0.45f) f = fs * 0.45f; if (f < 5.0f) f = 5.0f; return f; }
static void bq_lowpass(px_bq *b, float fs, float f, float q)
{
    f = clampf_hz(fs, f);
    float w = 2.0f * PI_F * f / fs, c = cosf(w), s = sinf(w), al = s / (2.0f * q);
    bq_set(b, (1 - c) * 0.5f, 1 - c, (1 - c) * 0.5f, 1 + al, -2 * c, 1 - al);
}
static void bq_highpass(px_bq *b, float fs, float f, float q)
{
    f = clampf_hz(fs, f);
    float w = 2.0f * PI_F * f / fs, c = cosf(w), s = sinf(w), al = s / (2.0f * q);
    bq_set(b, (1 + c) * 0.5f, -(1 + c), (1 + c) * 0.5f, 1 + al, -2 * c, 1 - al);
}
static void bq_bandpass(px_bq *b, float fs, float f, float q)
{
    f = clampf_hz(fs, f);
    float w = 2.0f * PI_F * f / fs, c = cosf(w), s = sinf(w), al = s / (2.0f * q);
    bq_set(b, al, 0, -al, 1 + al, -2 * c, 1 - al);
}
/* a notch with its own width and depth: (s^2 + 2 zz s + 1) / (s^2 + 2 zp s + 1) at the notch frequency, by the bilinear transform with the frequency prewarped;
 * zp = width / (2 f) sets the -3 dB width in hertz (the skirts stay out of the notes next to the hum), zz = zp * 10^(-depth/20) the depth at the centre
 * (a peaking filter's skirts are as wide as its depth: a 27 dB cut of "4 Hz" took 3 dB off an A at 110 Hz against a 100 Hz notch) */
static void bq_notch(px_bq *b, float fs, float f, float width, float depth_db)
{
    const float w = PI_F * f / fs, K = sinf(w) / cosf(w), zp = 0.5f * width / f, zz = zp * db2lin(-depth_db), K2 = K * K;
    bq_set(b, 1.0f + 2.0f * zz * K + K2, 2.0f * K2 - 2.0f, 1.0f - 2.0f * zz * K + K2, 1.0f + 2.0f * zp * K + K2, 2.0f * K2 - 2.0f, 1.0f - 2.0f * zp * K + K2);
}
static void bq_peak(px_bq *b, float fs, float f, float q, float db)
{
    f = clampf_hz(fs, f);
    float A = powf(10.0f, db / 40.0f);
    float w = 2.0f * PI_F * f / fs, c = cosf(w), s = sinf(w), al = s / (2.0f * q);
    bq_set(b, 1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
}
static void bq_lowshelf(px_bq *b, float fs, float f, float db)
{
    f = clampf_hz(fs, f);
    float A = powf(10.0f, db / 40.0f);
    float w = 2.0f * PI_F * f / fs, c = cosf(w), s = sinf(w);
    float al = s / 2.0f * 1.4142135f, ap = A + 1, am = A - 1, tsa = 2.0f * sqrtf(A) * al;
    bq_set(b, A * (ap - am * c + tsa), 2 * A * (am - ap * c), A * (ap - am * c - tsa),
           ap + am * c + tsa, -2 * (am + ap * c), ap + am * c - tsa);
}
static void bq_highshelf(px_bq *b, float fs, float f, float db)
{
    f = clampf_hz(fs, f);
    float A = powf(10.0f, db / 40.0f);
    float w = 2.0f * PI_F * f / fs, c = cosf(w), s = sinf(w);
    float al = s / 2.0f * 1.4142135f, ap = A + 1, am = A - 1, tsa = 2.0f * sqrtf(A) * al;
    bq_set(b, A * (ap + am * c + tsa), -2 * A * (am + ap * c), A * (ap + am * c - tsa),
           ap - am * c + tsa, 2 * (am - ap * c), ap - am * c - tsa);
}
static float tan_pi(float fs, float f) { float w = PI_F * clampf_hz(fs, f) / fs; return sinf(w) / cosf(w); }
static void bq_hp1(px_bq *b, float fs, float f)          /* first order (RC coupling, like the real circuits) */
{
    float K = tan_pi(fs, f);
    bq_set(b, 1.0f, -1.0f, 0.0f, 1.0f + K, K - 1.0f, 0.0f);
}

/* ============================================================ catalog ===== */
static const char *const BLK_LABEL[PX_NBLK] = {"GT", "DYN", "PIT", "SYN", "SFX", "EQ", "MOD", "DRV", "FLT", "BST"};
static const char *const BLK_NAME[PX_NBLK] = {"NOISE GATE", "DYNAMICS", "PITCH", "SYNTH", "SPECIAL FX", "EQUALIZER",
                                              "MODULATION", "DRIVE / FUZZ", "FILTER", "BOOST / PREAMP"};   /* (v99: DRV, FLT where DLY, REV were) */
/* default processing order (v29: each preset carries its own): the enum's, the signal order */
static const uint8_t ORDER_DEF[PX_NBLK] = {PX_B_GATE, PX_B_BST, PX_B_COMP, PX_B_PITCH, PX_B_SYN, PX_B_FILTER, PX_B_DRIVE, PX_B_SFX,
                                           PX_B_EQ, PX_B_MOD};   /* (v75: BST right after the gate; v99: the wahs, then the fuzz, after the clean-input pitch and synth blocks) */
void px_order_default(uint8_t *o) { for (int i = 0; i < PX_NBLK; i++) o[i] = ORDER_DEF[i]; }
int px_order_valid(const uint8_t *o)
{
    unsigned seen = 0;
    for (int i = 0; i < PX_NBLK; i++) { if (o[i] >= PX_NBLK || (seen >> o[i]) & 1u) return 0; seen |= 1u << o[i]; }
    return 1;
}
typedef struct { const char *name; uint8_t np; const char *const *pn; } tdef;

static const char *const PN_GATE[] = {"THRESH", "RELEASE"};
static const char *const PN_SUPPRESSOR[] = {"THRESH", "RELEASE", "HUM", "HUSH"};
static const tdef T_GATE[] = {{"NOISE GATE", 2, PN_GATE}, {"NOISE SUPPRESSOR", 4, PN_SUPPRESSOR}};

static const char *const PN_CMP[] = {"SUSTAIN", "ATTACK", "LEVEL", "MIX"};
static const char *const PN_OPTO[] = {"COMPRESS", "LEVEL", "MIX"};
static const char *const PN_SWELL[] = {"RISE", "SENS", "LEVEL"};
static float valve_drive_db(float control) { return 24.0f * control * control; }  /* +6 dB at noon, +24 dB at full */
int px_valve_drive_db(int control) { return (int)(valve_drive_db((float)control * 0.01f) + 0.5f); }
static float valve_output_gain(uint8_t level)
{
    return 1.05074736f * db2lin(0.5f * ((int)level - (int)PX_VALVE_LEVEL_UNITY));  /* +0.43 dB calibration before Level */
}
static const tdef T_COMP[PX_CMP_COUNT] = {
    {"SQUASH", 3, PN_CMP}, {"STUDIO", 4, PN_CMP}, {"OPTO LA-2", 3, PN_OPTO}, {"SLOW SWELL", 3, PN_SWELL},
    {"", 0, 0}};   /* old VALVE type ID, migrated into the preset's input settings */
static int cmp_type(uint8_t t) { return t % PX_CMP_VALVE; }

static const char *const PN_OCT[] = {"DRY", "SUB -1", "SUB -2", "UP +1", "TONE"};
static const char *const PN_POLY_HQ[] = {"DRY", "OCT -1", "OCT +1", "RANGE", "OCT -2"};   /* v64: OCT -2 (PX_SUB2_TEST) */
static const char *const PN_WHAM[] = {"SHIFT", "MIX", "GLIDE"};
static const char *const PN_HARM[] = {"INTERVAL", "MIX"};
static const char *const PN_DET[] = {"CENTS", "MIX"};
static const char *const PN_PSH[] = {"SHIFT", "FINE", "MIX", "WINDOW"};   /* v75 POLY SHIFTER (v104: WINDOW replaces ATTACK) */
#ifdef PX_DROPTUNE
static const char *const PN_DROP[] = {"SHIFT", "FINE", "MIX"};   /* WP10 DOWN TUNE: SHIFT -12..+12 semitones, FINE -50..+50 cents, MIX (100 = fully wet) */
#endif
#ifdef PX_PROPITCH
static const char *const PN_PROP[] = {"SHIFT", "FINE", "MIX"};   /* WP10 PRO PITCH SHIFT: SHIFT -12..+12 semitones, FINE -50..+50 cents, MIX (100 = fully wet) */
#endif
static const char *const PN_POG[] = {"DRY", "OCT -1", "OCT +1", "OCT +2", "CHARACTER"};   /* v98 POG OCTAVE HQ */
static const tdef T_PITCH[PX_PIT_COUNT] = {
    {"OCTAVER", 5, PN_OCT},
    {"WHAMMY", 3, PN_WHAM}, {"HARMONIZER", 2, PN_HARM},
    {"DETUNE", 2, PN_DET}, {"POLY OCTAVE 2", 5, PN_POLY_HQ},   /* v105: type 4 now runs the POLY OCTAVE 2 voicing (POG's +1/-1, RANGE note gate, OCT -2); the v73..v104 POLY OCTAVE HQ is gone */
    {"LOWEST OCTAVE HQ", 4, PN_POLY_HQ},   /* DRY, OCT -1, OCT +1, RANGE (the same note cut as POLY OCTAVE HQ) */
#ifdef PX_PROPITCH
    {"", 0, 0},                            /* WP10: POLY SHIFTER is retired (PRO PITCH SHIFT replaces it; the id stays for saved presets) */
#else
    {"POLY SHIFTER", 4, PN_PSH},           /* v75: SHIFT -12..+12 semitones, FINE -50..+50 cents, MIX, WINDOW (v104: the delay-line grain: short = less delay, more warble; long = smoother, more delay; 100 = 1400 samples) */
#endif
    {"", 0, 0},                          /* retired Drop Tune ID */
    {"POG OCTAVE HQ", 5, PN_POG},          /* v98: POLY OCTAVE HQ with a POG-inspired CHARACTER (0: POLY OCTAVE HQ itself) */
    {"", 0, 0},                            /* v104 POLY OCTAVE 2's own id: retired in v105 (px_block_canonical moves it to type 4, same controls) */
#ifdef PX_DROPTUNE
#ifdef PX_PROPITCH
    {"", 0, 0},                            /* WP10: DOWN TUNE is retired in the PRO PITCH build (its engine runs PRO PITCH SHIFT and WHAMMY; the id stays) */
#else
    {"DOWN TUNE", 3, PN_DROP},             /* WP10: low-latency whole-signal drop, new id */
#endif
#endif
#ifdef PX_PROPITCH
    {"PRO PITCH SHIFT", 3, PN_PROP},       /* WP10: polyphonic spectral shift, new id */
#endif
};

static const char *const PN_AWAH[] = {"SENS", "RESO", "RANGE", "DECAY"};
static const char *const PN_LWAH[] = {"RATE", "DEPTH", "RESO", "CENTER"};
static const char *const PN_RING[] = {"FREQ", "MIX", "WOBBLE"};
static const char *const PN_CRUSH[] = {"BITS", "SR DIV", "MIX"};
static const char *const PN_SLICE[] = {"RATE", "DEPTH", "PATTERN"};
static const char *const PN_LOFI[] = {"TONE", "DRIVE", "MIX"};
static const char *const PN_SYN[] = {"SWEEP", "RESO", "SUB", "MIX"};
static const char *const PN_RM[] = {"VOLUME", "PICKUP", "BODY"};   /* RANGEMASTER: VOLUME (unity at 50), PICKUP is the source (single coil 0 .. humbucker 100), BODY the input capacitor (5 nF treble booster .. 100 nF full range): engine/px_pedals.h */
static const char *const PN_EP[] = {"GAIN", "VOICE"};   /* EP BOOST: the 500k log volume pot; VOICE is the source bypass (EARLY .. LATE .. FAT): engine/px_pedals.h */
static const char *const PN_BBE[] = {"LO CONTOUR", "PROCESS"};   /* MAXIMIZER: the BBE process, fitted to the real unit: engine/px_pedals.h */
static const char *const PN_VW[] = {"POSITION", "PEAK", "LEVEL"};   /* BST VOX FIXED WAH: the parked pedal's position (heel .. toe, shown in Hz), the peak's Q and height (R7), the boost 0..+12 dB: engine/px_pedals.h */
static const char *const PN_FF[] = {"FUZZ", "VOLUME", "PICKUP", "BIAS", "TRANSISTOR"};   /* BST FUZZ FACE: the 1k fuzz pot, the 500k volume, the source (single coil .. humbucker), the Q2 collector load (the bias trim), germanium or silicon */
static const char *const PN_AP[] = {"LOW CUT", "DEQUACK", "BODY", "NOTCH", "LEVEL"};   /* BST ACOUSTIC PREAMP (v76): the high-pass (Hz), the piezo de-quack (dip + shelf + attack dip), the body (below 50 cuts the box, above adds low and air), the feedback notch (0 = off, else Hz), -12..+12 dB */
static const char *const PN_SIGNATURE[] = {"BODY", "FOCUS", "RICHNESS", "PUNCH", "LEVEL"};
static const char *const PN_AD[] = {"DRIVE", "BLEND", "PIEZO", "TONE", "LEVEL"};   /* SFX ACOUSTIC DRIVE (v76): the clipper, the dry blend, the pre-clip shaping for a piezo (high-pass, low-pass, dip), the post low-pass, -12..+12 dB */
static const char *const PN_ENH[] = {"BETTER", "LOUDER"};
static const char *const PN_ASIM[] = {"BLEND", "MODEL", "BODY", "TOP", "LEVEL"};   /* v101 SFX ACOUSTIC SIM: PIEZO .. MIC, DREAD / ORCH / JUMBO, the body's share, attack and air, -12..+12 dB */   /* ENHANCE v4: amount (harmonics + compression), clean boost 0..+12 dB: engine/px_enhance.h */
static const tdef T_SFX[PX_SFX_COUNT] = {
    {"", 0, 0}, {"", 0, 0}, {"RING MOD", 3, PN_RING}, {"BITCRUSHER", 3, PN_CRUSH},   /* (v99: the wahs in FILTER) */
    {"SLICER", 3, PN_SLICE}, {"LO-FI RADIO", 3, PN_LOFI}, {"", 0, 0},              /* (v99: SQUARE SYNTH in SYNTH) */
    {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0},   /* (v99: ACOUSTIC DRIVE in DRIVE) */ {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0}, {"", 0, 0},   /* CROSS OSC: retired 2026-11-27 (the owner prefers SQUARE) */
    {"ACOUSTIC SIM", 5, PN_ASIM}};   /* v101 */

/* SYNTH block (Synth2): POLY OCT FUZZ, and the tombstones of every retired v29..v73 type ("" name: the UI skips it, the
 * engine bypasses it, its stored settings are kept; px_dsp.h) */
static const char *const PN_OCT_FUZZ[] = {"DOWN", "UP", "FUZZ", "TONE", "LEVEL"};
static const char *const PN_ORGAN[] = {"REGISTER", "PERC", "SUSTAIN", "TONE", "LEVEL"};
static const char *const PN_BS_PAD[] = {"TONE", "ATTACK", "RELEASE", "CHORUS", "LEVEL"};
static const char *const PN_BS_CHOIR[] = {"VOWEL", "ATTACK", "RELEASE", "CHORUS", "LEVEL"};
static const char *const PN_BS_PAD_OCT[] = {"TONE", "ATTACK", "RELEASE", "OCTAVE MIX", "LEVEL"};
static const char *const PN_BS_CHOIR_OCT[] = {"VOWEL", "ATTACK", "RELEASE", "OCTAVE MIX", "LEVEL"};
static const char *const PN_BS_BRASS[] = {"TONE", "BITE", "RELEASE", "WIDTH", "LEVEL"};
static const char *const PN_BS_PIPE[] = {"STOPS", "SWELL", "RELEASE", "TONE", "LEVEL"};
static const char *const PN_BS_ARCADE[] = {"WAVE", "ARP", "CRUSH", "RELEASE", "LEVEL"};   /* v98 */
static const char *const PN_HAMMOND[] = {"REGISTER", "PERC", "DRIVE", "LESLIE", "LEVEL"};   /* v98 */
static const char *const PN_BS_LEAD[] = {"CUTOFF", "RESONANCE", "ENVELOPE", "SUB", "LEVEL"};
#define SYN_TOMB {"", 0, 0}
static const tdef T_SYN[PX_SYN_COUNT] = {
    SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB,
    SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB,
    SYN_TOMB,                                          /* POLY OCT FUZZ (v99: in DRIVE) */
    SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB,
    SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB,   /* ANALOG .. CHOIR (mono tracker): retired 2026-11-27 */
    {"BANK ORGAN", 5, PN_ORGAN},
    {"STRINGS", 5, PN_BS_PAD}, {"CHOIR PAD", 5, PN_BS_CHOIR}, {"BRASS", 5, PN_BS_BRASS}, {"PIPE ORGAN", 5, PN_BS_PIPE},
    SYN_TOMB, SYN_TOMB,                                /* 12-STRING, BELL PAD: retired 2026-11-28 */
    SYN_TOMB, SYN_TOMB, SYN_TOMB, SYN_TOMB,            /* SAW, PULSE, SUB BASS, ANALOG LEAD: retired 2026-11-28 */
    {"SQ BRASS", 5, PN_BS_LEAD}, {"SQ BASS", 5, PN_BS_LEAD}, {"SQ FLUTE", 5, PN_BS_LEAD},
    {"STRINGS OCTAVE", 5, PN_BS_PAD_OCT}, {"CHOIR OCTAVE", 5, PN_BS_CHOIR_OCT},
    {"ARCADE", 5, PN_BS_ARCADE}, {"HAMMOND", 5, PN_HAMMOND},
    {"SQUARE SYNTH", 4, PN_SYN},                       /* v99 (was SPECIAL FX) */
};
static const tdef T_BST[PX_BST_COUNT] = {{"RANGEMASTER", 3, PN_RM}, {"EP BOOST", 2, PN_EP}, {"MAXIMIZER", 2, PN_BBE}, {"", 0, 0}, {"ENHANCE", 2, PN_ENH}, {"", 0, 0}, {"ACOUSTIC PRE", 5, PN_AP}, {"SIGNATURE", 5, PN_SIGNATURE}};   /* (v99: FIXED WAH in FILTER, FUZZ FACE in DRIVE) */
static const tdef T_DRV[PX_DRV_COUNT] = {{"FUZZ FACE", 5, PN_FF}, {"POLY OCT FUZZ", 5, PN_OCT_FUZZ}, {"ACOUSTIC DRIVE", 5, PN_AD}};   /* v99 */
static const tdef T_FLT[PX_FLT_COUNT] = {{"FIXED WAH", 3, PN_VW}, {"ENVELOPE WAH", 4, PN_AWAH}, {"AUTO WAH", 4, PN_LWAH}};   /* v99 */
/* v75: the SFX types that moved to the BST block and the BST type each became (-1: still an SFX type). The one place that lists them
 * (docs/pxedit.js MOVED is the browser's copy). */
static int px_sfx_to_bst(int t)
{
    switch (t) {
    case PX_SFX_RANGEMASTER: return PX_BST_RANGEMASTER;
    case PX_SFX_EPBOOST:     return PX_BST_EPBOOST;
    case PX_SFX_MAXIMIZER:   return PX_BST_MAXIMIZER;
    case PX_SFX_ENHANCE:     return PX_BST_ENHANCE;
    default:                 return -1;
    }
}
/* a tombstone is a type id with no name: kept so saved presets keep their numbers, bypassed by the engine, skipped by the UI and MIDI */
int px_type_retired(int b, int t) { return t < 0 || t >= px_ntypes(b) || px_type_name(b, t)[0] == 0; }   /* (an id beyond the catalogue too) */
int px_nlive(int b) { int n = 0; for (int t = 0; t < px_ntypes(b); t++) n += !px_type_retired(b, t); return n; }
int px_live_type(int b, int i)
{
    for (int t = 0, n = 0; t < px_ntypes(b); t++) if (!px_type_retired(b, t) && n++ == i) return t;
    return 0;
}
int px_live_index(int b, int type)
{
    for (int t = 0, n = 0; t < px_ntypes(b); t++) { if (t == type) return n; n += !px_type_retired(b, t); }
    return 0;
}

/* ============================================================== drives ===== */
enum { CL_SOFT, CL_ASYM, CL_HARD, CL_GE, CL_LED, CL_MOS, CL_MUFF, CL_FUZZ, CL_OCTA, CL_BOOST, CL_FUZZ_FACE };
enum { TM_LP, TM_MUFF, TM_HM2, TM_MT2 };
typedef struct {
    float hp, shelf, lp, mid, mid_db, mid_q10;                       /* pre-clip (base rate) */
    float g0, g1;                                                    /* gain range, dB */
    uint8_t clip, tm; float t0, t1;                                  /* clipper, post tone (oversampled) */
    float p2, p2db;                                                  /* fixed post filter (0 dB = low-pass) */
    float blend, bias, gate;                                         /* /100 */
} drv_v;          /* (floats: fitted to a capture in v34, the fitting tool since removed) */
/* the Fuzz Face voicing (v34 fit): POLY OCT FUZZ's clipper */
static const drv_v FUZZ_FACE = {28.0f, 0.0f, 7200.0f, 0.0f, 0.0f, 7.0f, 12.0f, 44.0f, CL_FUZZ_FACE, TM_LP, 6100.0f, 6100.0f,
                                0.0f, 0.0f, 0.0f, 0.0f, 0.0f};

static float drive_gain(const drv_v *drive, float setting)
{
    return db2lin(drive->g0 + (drive->g1 - drive->g0) * setting);
}

/* ================================================================== EQ ===== */
static const char *const PN_EQ5[] = {"100 HZ", "400 HZ", "1 KHZ", "2.5 KHZ", "6 KHZ"};
static const char *const PN_GEQ[] = {"80 HZ", "240 HZ", "750 HZ", "2.2 KHZ", "6.6 KHZ"};
static const char *const PN_PEQ[] = {"LOW", "MID FREQ", "MID GAIN", "MID Q", "HIGH"};
static const tdef T_EQ[PX_EQ_COUNT] = {{"5 BAND", 5, PN_EQ5}, {"GRAPHIC 5", 5, PN_GEQ}, {"PARAMETRIC", 5, PN_PEQ}};

/* ========================================================== modulation ===== */
static const char *const PN_RDM[] = {"RATE", "DEPTH", "MIX"};
static const char *const PN_DIM[] = {"MODE", "MIX"};
static const char *const PN_FLG[] = {"RATE", "DEPTH", "MANUAL", "FDBK", "MIX"};
static const char *const PN_P90[] = {"SPEED", "DEPTH"};
static const char *const PN_STN[] = {"RATE", "COLOR", "DEPTH"};
static const char *const PN_UVB[] = {"SPEED", "INTENS", "MIX"};
static const char *const PN_RD[] = {"RATE", "DEPTH"};
static const char *const PN_BTR[] = {"RATE", "DEPTH", "SHAPE"};
static const char *const PN_HTR[] = {"RATE", "DEPTH", "TONE"};
static const char *const PN_ROT[] = {"SPEED", "DEPTH", "BALANCE"};
static const tdef T_MOD[PX_MOD_COUNT] = {
    {"CE CHORUS", 3, PN_RDM}, {"DIMENSION", 2, PN_DIM}, {"FLANGER", 5, PN_FLG}, {"PHASE 90", 2, PN_P90},
    {"SMALL STONE", 3, PN_STN}, {"UNI-VIBE", 3, PN_UVB}, {"OPTO TREMOLO", 2, PN_RD}, {"BIAS TREMOLO", 3, PN_BTR},
    {"HARMONIC TREM", 3, PN_HTR}, {"ROTARY", 3, PN_ROT}, {"VIBRATO", 2, PN_RD}};

/* ------------------------------------------------------------ catalog API --- */
const char *px_block_label(int b) { return (b >= 0 && b < PX_NBLK) ? BLK_LABEL[b] : "?"; }
const char *px_block_name(int b)  { return (b >= 0 && b < PX_NBLK) ? BLK_NAME[b] : "?"; }
int px_ntypes(int b)
{
    static const uint8_t N[PX_NBLK] = {PX_GATE_COUNT, PX_CMP_COUNT, PX_PIT_COUNT, PX_SYN_COUNT, PX_SFX_COUNT,
                                       PX_EQ_COUNT, PX_MOD_COUNT, PX_DRV_COUNT, PX_FLT_COUNT, PX_BST_COUNT};
    return (b >= 0 && b < PX_NBLK) ? N[b] : 1;
}
/* v70: the retired types (v63/64: BASS SYNTH, PWM SYNTH HQ, TRUMPET MODEL, the delay-line POLY OCTAVE) are removed, so
 * every type is its own; kept for the callers (the store, MIDI, the screen) */
int px_type_canonical(int b, int t) { return b == PX_B_PITCH && t == PX_PIT_POLY2_HQ ? PX_PIT_POLYOCT_HQ : t; }   /* v105: the v104 id of POLY OCTAVE 2 is type 4 now */
void px_block_canonical(int b, uint8_t *type, uint8_t *p) { (void)p; if (b == PX_B_PITCH && *type == PX_PIT_POLY2_HQ) *type = PX_PIT_POLYOCT_HQ; }
/* v75: ENHANCE (SFX type 9), RANGEMASTER, EP BOOST and MAXIMIZER (SFX types 10..12, test builds 929..931); they live in the BST block now. A preset that still holds one has it
 * moved (type, on/off and settings) when the BST block is still as the factory and the older formats leave it (RANGEMASTER, off, default settings); the SFX
 * block is then an ENVELOPE WAH, off, with its default settings. With BST already used (on, or another type or settings), the old SFX pedal stays as a
 * tombstone (off; the engine bypasses it) and BST is never overwritten. Idempotent. */
static int bst_untouched(const px_preset_t *p)   /* BST as a format 6 slot, an older editor file or the factory has it: RANGEMASTER, off, its defaults */
{
    static const uint8_t DEF[PX_NPAR] = {50, 0, 0, 0, 0};
    return !p->on[PX_B_BST] && p->type[PX_B_BST] == PX_BST_RANGEMASTER && !memcmp(p->p[PX_B_BST], DEF, PX_NPAR);
}
void px_preset_canonical(px_preset_t *p)
{
    if (p->type[PX_B_COMP] == PX_CMP_VALVE) {
        p->valve_on = p->on[PX_B_COMP];
        p->valve_drive = p->p[PX_B_COMP][0];
        p->valve_level = PX_VALVE_LEVEL_UNITY;
        p->on[PX_B_COMP] = 0;
        p->type[PX_B_COMP] = PX_CMP_SQUASH;
        px_type_defaults(PX_B_COMP, PX_CMP_SQUASH, p->p[PX_B_COMP]);
    }
    for (int b = 0; b < PX_NBLK; b++) px_block_canonical(b, &p->type[b], p->p[b]);
    const int to = px_sfx_to_bst(p->type[PX_B_SFX]);
    if (to >= 0 && bst_untouched(p)) {
        p->type[PX_B_BST] = (uint8_t)to;
        p->on[PX_B_BST] = p->on[PX_B_SFX];
        memcpy(p->p[PX_B_BST], p->p[PX_B_SFX], PX_NPAR);
        p->on[PX_B_SFX] = 0; p->type[PX_B_SFX] = PX_SFX_RING;
        static const uint8_t DEF[PX_NPAR] = {60, 60, 60, 40, 0};
        memcpy(p->p[PX_B_SFX], DEF, PX_NPAR);
    }
    /* v75: a retired type (the SYNTH types of v29..v73, SFX APPLAUSE and the SFX pedals that moved to BST) is never shown or kept: the block becomes the first live type of
     * its block, switched off, its settings as they were. The screen and the editor have no "retired type" any more (the engine still bypasses a tombstone it is
     * handed directly). Idempotent. */
    for (int b = 0; b < PX_NBLK; b++)
        if (px_type_retired(b, p->type[b])) { p->on[b] = 0; p->type[b] = (uint8_t)px_live_type(b, 0); }
}
/* v99: a preset of the v98 layout (DELAY at block 7, REVERB at 8). The delay and reverb are dropped (their blocks start as the new DRIVE / FUZZ and
 * FILTER, off, at their defaults). The types that moved keep their on/off and settings: FUZZ FACE (BOOST), POLY OCT FUZZ (SYNTH) and ACOUSTIC DRIVE
 * (SPECIAL FX) to DRIVE; FIXED WAH (BOOST), ENVELOPE WAH and AUTO WAH (SPECIAL FX) to FILTER; SQUARE SYNTH (SPECIAL FX) to SYNTH. When two
 * land in one block, the one that was on wins (the first in the list when both or neither were); the other is dropped. The new blocks take the
 * old blocks' places in the order: DRIVE where DELAY was, FILTER where REVERB was, unless a moved type brings it next to where it came from
 * (FILTER just before, DRIVE just after). Not idempotent: call it once, on a preset known to be of the old layout. */
typedef struct { uint8_t from, type, to, as; } px_move_t;
static const px_move_t MOVES[] = {
    {PX_B_BST, PX_BST_FUZZFACE, PX_B_DRIVE, PX_DRV_FUZZFACE}, {PX_B_SYN, PX_SYN_OCT_FUZZ, PX_B_DRIVE, PX_DRV_OCTFUZZ},
    {PX_B_SFX, PX_SFX_ACOUSTIC, PX_B_DRIVE, PX_DRV_ACOUSTIC},
    {PX_B_BST, PX_BST_VOXWAH, PX_B_FILTER, PX_FLT_VOXWAH}, {PX_B_SFX, PX_SFX_AUTOWAH, PX_B_FILTER, PX_FLT_ENVWAH},
    {PX_B_SFX, PX_SFX_LFOWAH, PX_B_FILTER, PX_FLT_AUTOWAH},
    {PX_B_SFX, PX_SFX_SYNTH, PX_B_SYN, PX_SYN_SQUARE},
};
static void blank_block(px_preset_t *p, int b, int type) { p->on[b] = 0; p->type[b] = (uint8_t)type; px_type_defaults(b, type, p->p[b]); }
void px_preset_from_v98(px_preset_t *p)
{
    px_preset_t o = *p;                                /* the old layout */
    int src[PX_NBLK];                                  /* the block a moved type came from, per target (-1: none) */
    for (int b = 0; b < PX_NBLK; b++) src[b] = -1;
    blank_block(p, PX_B_DRIVE, PX_DRV_FUZZFACE);
    blank_block(p, PX_B_FILTER, PX_FLT_VOXWAH);
    for (int pass = 0; pass < 2; pass++)              /* the ones that are on first, then the others */
        for (unsigned i = 0; i < sizeof MOVES / sizeof MOVES[0]; i++) {
            const px_move_t *m = &MOVES[i];
            if (o.type[m->from] != m->type || (pass == 0) != (o.on[m->from] != 0)) continue;
            if (src[m->to] < 0 && !(m->to == PX_B_SYN && o.on[PX_B_SYN] && o.type[PX_B_SYN] != PX_SYN_OCT_FUZZ)) {   /* (a SYNTH playing keeps its place) */
                p->on[m->to] = o.on[m->from]; p->type[m->to] = m->as; memcpy(p->p[m->to], o.p[m->from], PX_NPAR);
                src[m->to] = m->from;
            }
        }
    for (unsigned i = 0; i < sizeof MOVES / sizeof MOVES[0]; i++)   /* a block whose type moved out (and took nothing in): its first type, off, at its defaults */
        if (p->type[MOVES[i].from] == MOVES[i].type) blank_block(p, MOVES[i].from, px_live_type(MOVES[i].from, 0));
    /* the order: the old one with DELAY's place (7) as DRIVE and REVERB's (8) as FILTER, then a moved type's block next to its source */
    uint8_t ord[PX_NBLK]; int n = 0;
    for (int i = 0; i < PX_NBLK; i++) ord[n++] = o.order[i];   /* (ids 7, 8 are DRIVE, FILTER now: their places stay) */
    if (!px_order_valid(ord)) px_order_default(ord);
    for (int t = 0; t < 2; t++) {
        const int b = t ? PX_B_FILTER : PX_B_DRIVE, from = src[b];
        if (from < 0 || from == b) continue;
        int k = 0, j = 0; uint8_t tmp[PX_NBLK];
        for (int i = 0; i < PX_NBLK; i++) if (ord[i] != b) tmp[k++] = ord[i];
        for (int i = 0; i < PX_NBLK - 1; i++) {
            if (t && tmp[i] == from) ord[j++] = (uint8_t)b;      /* FILTER just before its source */
            ord[j++] = tmp[i];
            if (!t && tmp[i] == from) ord[j++] = (uint8_t)b;     /* DRIVE just after */
        }
    }
    memcpy(p->order, ord, PX_NBLK);
    px_preset_canonical(p);
}
static const tdef *tdef_of(int b, int t)
{
    switch (b) {
    case PX_B_GATE: return &T_GATE[t];
    case PX_B_COMP: return &T_COMP[t];
    case PX_B_PITCH: return &T_PITCH[t];
    case PX_B_SFX: return &T_SFX[t];
    case PX_B_EQ: return &T_EQ[t];
    case PX_B_MOD: return &T_MOD[t];
    case PX_B_DRIVE: return &T_DRV[t];
    case PX_B_FILTER: return &T_FLT[t];
    case PX_B_SYN: return &T_SYN[t];
    case PX_B_BST: return &T_BST[t];
    }
    return 0;
}
const char *px_type_name(int b, int t)
{
    if (t < 0 || t >= px_ntypes(b)) t = 0;
    const tdef *d = tdef_of(b, t);
    return d ? d->name : "-";
}
int px_nparams(int b, int t)
{
    if (t < 0 || t >= px_ntypes(b)) t = 0;
    const tdef *d = tdef_of(b, t);
    return d ? d->np : 0;
}
const char *px_param_name(int b, int t, int k)
{
    if (t < 0 || t >= px_ntypes(b)) t = 0;
    if (k < 0 || k >= px_nparams(b, t)) return "";
    return tdef_of(b, t)->pn[k];
}

/* value text for knobs where a number 0..100 says little (intervals, ms, bits...) */
static const int8_t HARM_ST[10] = {-12, -7, -5, -4, -3, 3, 4, 5, 7, 12};
static const char *const HARM_TXT[10] = {"-OCT", "-5TH", "-4TH", "-3RD", "-m3", "+m3", "+3RD", "+4TH", "+5TH", "+OCT"};
static int harm_idx(int v) { int i = v * 10 / 101; return i < 0 ? 0 : (i > 9 ? 9 : i); }
static void put_int(char *b, int v, int plus)
{
    char t[8]; int n = 0, neg = v < 0;
    if (neg) v = -v;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 6);
    int i = 0;
    if (neg) b[i++] = '-'; else if (plus && n && !(n == 1 && t[0] == '0')) b[i++] = '+';
    while (n) b[i++] = t[--n];
    b[i] = 0;
}
static void put_str(char *b, const char *s) { int i = 0; while (s[i] && i < 7) { b[i] = s[i]; i++; } b[i] = 0; }
static const char *const NOTE_TXT[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
/* RANGE of POLY OCTAVE HQ, as the Boss OC-3's RANGE (restored from v72; v73 had replaced it): the octave-down is tapered out above the chosen note, B1..E5.
 * Zero preserves the full range in presets created before the control existed. */
static int erb_range_note(int value) { return 35 + (value - 1) * 42 / 100; } /* B1–E5 */

/* v104 POLY OCTAVE 2 RANGE: the note cutoff in Hz. 0 is no cut; 1 is B1 and 50 is C4 (MIDI 35 + (v-1) * 25/49, so 50 is 60 exactly) */
/* v104 POLY OCTAVE 2: the band position of a cutoff on the POG layout (the band taper's RANGE, as erb_range_band on POLY OCTAVE HQ's layout) */
static float erb_range_pos_p(float hz)
{
    if (hz >= 1e8f) return ERB_P_BANDS;
    float c = ERB_LOW, i = 0.0f;
    while (i < ERB_P_BANDS - 1.0f) { const float next = c + ERB_P_S0 + ERB_P_SC * c; if (hz < next) return i + (hz - c) / (next - c); c = next; i += 1.0f; }
    return i;
}
static float erb_range_cut_hz(int value)
{
    if (value <= 0) return 1e9f;
    if (value > 100) value = 100;
    const float midi = 35.0f + (float)(value - 1) * 25.0f / 49.0f;
    return 440.0f * powf(2.0f, (midi - 69.0f) / 12.0f);
}
static float erb_range_band(int value)
{
    if (value == 0) return ERB_FULL;
    const float hz = 440.0f * powf(2.0f, ((float)erb_range_note(value) + 0.5f - 69.0f) / 12.0f);
    /* v49: the band position of hz in the bank (fractional, between its centres) */
    float c = ERB_LOW, i = 0.0f;
    while (i < ERB_FULL - 1.0f) { const float next = c + ERB_O_S0 + ERB_O_SC * c; if (hz < next) return i + (hz - c) / (next - c); c = next; i += 1.0f; }
    return i;
}

static float syn_fuzz_level_db(float level)
{
    return (level - 0.5f) * (level < 0.5f ? 24.0f : 12.0f);
}
int px_param_text(int b, int t, int k, int v, char *buf)
{
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    float x = (float)v * 0.01f;
    switch (b) {
    case PX_B_GATE:
        if (t == PX_GATE_SUPPRESSOR && k == 2) {
            static const char *const names[] = {"OFF", "50 HZ", "60 HZ", "AUTO"};
            put_str(buf, names[v / 26]); return 1;
        }
        break;
    case PX_B_PITCH:
        if ((t == PX_PIT_POLYOCT_HQ || t == PX_PIT_LOWEST_HQ) && k == 3) {
            if (v == 0) put_str(buf, "FULL");
            else {
                const int note = t == PX_PIT_POLYOCT_HQ ? 35 + ((v > 100 ? 100 : v) - 1) * 25 / 49 : erb_range_note(v);   /* (POLY OCTAVE 2's RANGE reaches C#6, LOWEST OCTAVE HQ's E5) */
                const char *name = NOTE_TXT[note % 12];
                put_str(buf, name);
                put_int(buf + (name[1] ? 2 : 1), note / 12 - 1, 0);
            }
            return 1;
        }
        if (t == PX_PIT_POLYSHIFT && k == 0) { put_int(buf, (int)(x * 24.0f + 0.5f) - 12, 1); return 1; }              /* SHIFT in semitones */
#ifdef PX_DROPTUNE
        if (t == PX_PIT_DROPTUNE && k == 0) { put_int(buf, (int)(x * 24.0f + 0.5f) - 12, 1); return 1; }                     /* SHIFT in semitones */
        if (t == PX_PIT_DROPTUNE && k == 1) { put_int(buf, (int)((x - 0.5f) * 100.0f + (x >= 0.5f ? 0.5f : -0.5f)), 1); return 1; }
#endif
#ifdef PX_PROPITCH
        if (t == PX_PIT_PROPITCH && k == 0) { put_int(buf, (int)(x * 24.0f + 0.5f) - 12, 1); return 1; }
        if (t == PX_PIT_PROPITCH && k == 1) { put_int(buf, (int)((x - 0.5f) * 100.0f + (x >= 0.5f ? 0.5f : -0.5f)), 1); return 1; }
#endif
        if (t == PX_PIT_POLYSHIFT && k == 1) { put_int(buf, (int)((x - 0.5f) * 100.0f + (x >= 0.5f ? 0.5f : -0.5f)), 1); return 1; }   /* FINE in cents */
        if (t == PX_PIT_HARMONY && k == 0) { put_str(buf, HARM_TXT[harm_idx(v)]); return 1; }
        if (t == PX_PIT_WHAMMY && k == 0) { float st = (x - 0.5f) * 48.0f; put_int(buf, (int)(st + (st >= 0 ? 0.5f : -0.5f)), 1); return 1; }
        if (t == PX_PIT_DETUNE && k == 0) { put_int(buf, (int)(3.0f + x * 27.0f + 0.5f), 0); return 1; }
        break;
    case PX_B_SFX:
        if (t == PX_SFX_CRUSH && k == 0) { put_int(buf, 16 - (int)(x * 14.0f + 0.5f), 0); return 1; }
        if (t == PX_SFX_CRUSH && k == 1) { put_int(buf, 1 + (int)(x * 39.0f + 0.5f), 0); return 1; }
        if (t == PX_SFX_RING && k == 0) { put_int(buf, (int)(20.0f * powf(100.0f, x) + 0.5f), 0); return 1; }
        if (t == PX_SFX_SLICER && k == 2) { buf[0] = 'P'; put_int(buf + 1, 1 + (int)(x * 7.99f), 0); return 1; }
        if (t == PX_SFX_ACSIM && k == 0) { const int v2 = (int)(x * 100.0f + 0.5f); if (v2 == 0 || v2 == 100) { put_str(buf, v2 ? "MIC" : "PIEZO"); return 1; } }   /* BLEND: the ends named, a number between */
        if (t == PX_SFX_ACSIM && k == 1) { const int v2 = (int)(x * 100.0f + 0.5f); put_str(buf, v2 < 34 ? "DREAD" : v2 < 67 ? "ORCH" : "JUMBO"); return 1; }   /* MODEL */
        if (t == PX_SFX_ACSIM && k == 4) { put_int(buf, (int)((x - 0.5f) * 24.0f + (x >= 0.5f ? 0.5f : -0.5f)), 1); return 1; }   /* LEVEL in dB */
        break;
    case PX_B_BST:
        if (t == PX_BST_EPBOOST && k == 1) { const int v = (int)(x * 100.0f + 0.5f); put_str(buf, v < 34 ? "EARLY" : v < 67 ? "LATE" : "FAT"); return 1; }   /* VOICE */
        if (t == PX_BST_ACOUSTIC && k == 0) { put_int(buf, (int)(20.0f * powf(10.0f, x) + 0.5f), 0); return 1; }   /* LOW CUT in Hz */
        if (t == PX_BST_ACOUSTIC && k == 3) { if (x < 0.005f) put_str(buf, "OFF"); else put_int(buf, (int)(80.0f * powf(50.0f, x) + 0.5f), 0); return 1; }   /* NOTCH in Hz */
        if ((t == PX_BST_ACOUSTIC || t == PX_BST_SIGNATURE) && k == 4) { put_int(buf, (int)((x - 0.5f) * 24.0f + (x >= 0.5f ? 0.5f : -0.5f)), 1); return 1; }   /* LEVEL in dB */
        if (t == PX_BST_RANGEMASTER && k == 2) { const int v = (int)(x * 100.0f + 0.5f); put_str(buf, v < 34 ? "TREBLE" : v < 67 ? "MID" : "FULL"); return 1; }   /* BODY */
        if (t == PX_BST_RANGEMASTER && k == 1) { const int v = (int)(x * 100.0f + 0.5f); put_str(buf, v < 34 ? "SINGLE" : v < 67 ? "P90" : "HUMBKR"); return 1; }   /* PICKUP */
        if (t == PX_BST_ENHANCE && k == 1) { put_int(buf, (int)(x * 12.0f + 0.5f), 1); return 1; }   /* LOUDER in dB */
        break;
    case PX_B_DRIVE:
        if (t == PX_DRV_FUZZFACE && k == 2) { const int v2 = (int)(x * 100.0f + 0.5f); put_str(buf, v2 < 34 ? "SINGLE" : v2 < 67 ? "P90" : "HUMBKR"); return 1; }   /* PICKUP */
        if (t == PX_DRV_FUZZFACE && k == 4) { const int v2 = (int)(x * 100.0f + 0.5f); put_str(buf, v2 > 50 ? "SILICON" : "GERMAN"); return 1; }   /* TRANSISTOR */
        if (t == PX_DRV_ACOUSTIC && k == 4) { put_int(buf, (int)((x - 0.5f) * 24.0f + (x >= 0.5f ? 0.5f : -0.5f)), 1); return 1; }   /* LEVEL in dB */
        break;
    case PX_B_FILTER:
        if (t == PX_FLT_VOXWAH && k == 0) { put_int(buf, (int)(pxp_vw_hz(x) + 0.5f), 0); return 1; }   /* POSITION: the peak's frequency in Hz */
        if (t == PX_FLT_VOXWAH && k == 2) { put_int(buf, (int)(x * 12.0f + 0.5f), 1); return 1; }   /* LEVEL in dB */
        break;
    case PX_B_EQ:
        if (t == PX_EQ_PARAM && k == 1) { put_int(buf, (int)(150.0f * powf(33.0f, x) + 0.5f), 0); return 1; }
        if (t == PX_EQ_PARAM && k == 3) { int q = (int)((0.4f + x * 5.6f) * 10.0f + 0.5f);
            buf[0] = (char)('0' + q / 10); buf[1] = '.'; buf[2] = (char)('0' + q % 10); buf[3] = 0; return 1; }
        { float db = (x - 0.5f) * 24.0f; put_int(buf, (int)(db + (db >= 0 ? 0.5f : -0.5f)), 1); return 1; }
    case PX_B_MOD:
        if (t == PX_MOD_DIMENSION && k == 0) { put_int(buf, 1 + (int)(x * 3.99f), 0); return 1; }
        if (t == PX_MOD_ROTARY && k == 0) { put_str(buf, v < 50 ? "SLOW" : "FAST"); return 1; }
        break;
    case PX_B_SYN:
        if (t == PX_SYN_ORGAN && k == 0) { static const char *const r[] = {"JAZZ", "FULL", "GOSPEL", "CHURCH"}; put_str(buf, r[v >= 75 ? 3 : v >= 50 ? 2 : v >= 25 ? 1 : 0]); return 1; }
        if ((t == PX_SYN_BS_CHOIR || t == PX_SYN_BS_CHOIR_OCT) && k == 0) { static const char *const r[] = {"AH", "OH", "OO", "EH", "EE"}; put_str(buf, r[v * 5 / 101]); return 1; }
        if (t == PX_SYN_BS_PIPE && k == 0) { static const char *const r[] = {"FLUTES", "DIAPASON", "FULL", "MIXTURE"}; put_str(buf, r[v * 4 / 101]); return 1; }
        break;
    }
    return 0;
}

#include "px_trim.h"                                   /* each type's level at noon (calibrated on PC) */

/* ============================================================= presets ===== */
static void blk(px_preset_t *p, int b, int on, int type, int a, int c, int d, int e, int f)
{
    p->on[b] = (uint8_t)on; p->type[b] = (uint8_t)type;
    p->p[b][0] = (uint8_t)a; p->p[b][1] = (uint8_t)c; p->p[b][2] = (uint8_t)d; p->p[b][3] = (uint8_t)e; p->p[b][4] = (uint8_t)f;
}
static void base_preset(px_preset_t *p)
{
    memset(p, 0, sizeof(*p));
    p->patch_volume = 50;
    p->valve_drive = PX_VALVE_DEFAULT;
    p->valve_level = PX_VALVE_LEVEL_UNITY;
    blk(p, PX_B_GATE,   1, 0, 40, 20, 0, 0, 0);
    blk(p, PX_B_COMP,   0, PX_CMP_SQUASH, 50, 30, 50, 100, 0);
    blk(p, PX_B_PITCH,  0, PX_PIT_OCTAVER, 70, 50, 0, 0, 40);
    blk(p, PX_B_SFX,    0, PX_SFX_RING, 50, 50, 50, 50, 50);
    blk(p, PX_B_EQ,     0, PX_EQ_5BAND, 50, 50, 50, 50, 50);
    blk(p, PX_B_MOD,    0, PX_MOD_CHORUS, 30, 40, 40, 30, 50);
    blk(p, PX_B_DRIVE,  0, PX_DRV_FUZZFACE, 65, 50, 50, 50, 0);
    blk(p, PX_B_FILTER, 0, PX_FLT_VOXWAH, 50, 50, 0, 50, 50);
    blk(p, PX_B_SYN,    0, PX_SYN_ORGAN, 50, 50, 50, 50, 50);
    blk(p, PX_B_BST,    0, PX_BST_RANGEMASTER, 50, 0, 0, 0, 0);
    px_order_default(p->order);
}
static void setname(px_preset_t *p, const char *s)
{
    int i = 0;
    for (; s[i] && i < (int)sizeof(p->name) - 1; i++) p->name[i] = s[i];
    p->name[i] = 0;
}
enum { NPRESETS = 52, NFACTORY = 26 };   /* v99: slots 27..52 are user slots, blank */
int px_preset_count(void) { return NPRESETS; }
void px_preset_base(px_preset_t *p) { base_preset(p); }
/* Factory presets (v75: a bank in groups; tools/research/preset_levels.c matches their loudness). v99: 26 factory presets, one or two per common use
 * of each effect, and 26 user slots (27..52), blank (INIT NN: the gate only) until the player saves there. Each is the blank base (the gate on, everything else off)
 * with up to six blocks switched on; lvl is its PRESET LEVEL (the gate block's 3rd setting, 50 = 0 dB, 0.3 dB a step; 0 here means 50) as calibrated, so that every sound
 * plays as loud as the guitar alone at noon (the mean over the five bundled loops):
 *   01..05 clean, boost and dynamics   06..08 drive and fuzz   09..11 wah   12..17 modulation   18..20 pitch   21..24 synths   25..26 special effects and utility */
typedef struct { const char *name; uint8_t lvl; struct { int8_t b1; uint8_t type, p[5]; } b[6]; } fact_spec;   /* b1: the block + 1 (0: none) */
#define FB(blk, type, a, b, c, d, e) {(blk) + 1, type, {a, b, c, d, e}}
static const fact_spec FACT[] = {
    /* 01..05 clean, boost and dynamics */
    {"CLEAN COMP",    51, {FB(PX_B_COMP, PX_CMP_SQUASH, 35, 40, 50, 100, 0)}},
    {"STUDIO CLEAN",  49, {FB(PX_B_COMP, PX_CMP_STUDIO, 40, 35, 50, 55, 0), FB(PX_B_EQ, PX_EQ_PARAM, 52, 45, 58, 45, 55)}},
    {"TREBLE BOOST",  43, {FB(PX_B_BST, PX_BST_RANGEMASTER, 58, 25, 10, 0, 0)}},
    {"EP PUSH",       38, {FB(PX_B_BST, PX_BST_EPBOOST, 40, 30, 0, 0, 0), FB(PX_B_MOD, PX_MOD_CHORUS, 28, 45, 35, 0, 0)}},
    {"SLOW SWELL",    55, {FB(PX_B_COMP, PX_CMP_SWELL, 55, 50, 50, 0, 0)}},
    /* 06..08 drive and fuzz */
    {"FUZZ FACE",     48, {FB(PX_B_DRIVE, PX_DRV_FUZZFACE, 65, 50, 50, 50, 0)}},
    {"SILICON FUZZ",  53, {FB(PX_B_DRIVE, PX_DRV_FUZZFACE, 75, 45, 50, 50, 100)}},
    {"POLY FUZZ",     27, {FB(PX_B_DRIVE, PX_DRV_OCTFUZZ, 60, 50, 60, 50, 100)}},
    /* 09..11 wah */
    {"ENV WAH",       53, {FB(PX_B_COMP, PX_CMP_SQUASH, 40, 40, 50, 100, 0), FB(PX_B_FILTER, PX_FLT_ENVWAH, 60, 55, 60, 45, 0)}},
    {"LFO WAH",       49, {FB(PX_B_FILTER, PX_FLT_AUTOWAH, 40, 60, 55, 50, 0)}},
    {"FUZZ + WAH",    50, {FB(PX_B_FILTER, PX_FLT_ENVWAH, 60, 55, 60, 45, 0), FB(PX_B_DRIVE, PX_DRV_FUZZFACE, 65, 50, 50, 50, 0)}},
    /* 12..17 modulation */
    {"CE CHORUS",     50, {FB(PX_B_MOD, PX_MOD_CHORUS, 30, 50, 50, 0, 0)}},
    {"JET FLANGER",   51, {FB(PX_B_MOD, PX_MOD_FLANGER, 30, 60, 50, 45, 55)}},
    {"PHASE 90",      50, {FB(PX_B_MOD, PX_MOD_PHASE90, 40, 50, 0, 0, 0)}},
    {"UNI-VIBE",      49, {FB(PX_B_MOD, PX_MOD_UNIVIBE, 45, 65, 70, 0, 0)}},
    {"SURF TREM",     51, {FB(PX_B_MOD, PX_MOD_BIASTREM, 42, 55, 50, 0, 0)}},
    {"ROTARY",        51, {FB(PX_B_MOD, PX_MOD_ROTARY, 40, 60, 55, 0, 0)}},
    /* 18..20 pitch */
    {"POLY OCTAVES",  55, {FB(PX_B_PITCH, PX_PIT_POLYOCT_HQ, 55, 60, 45, 100, 40)}},
    {"WHAMMY +12",    49, {FB(PX_B_PITCH, PX_PIT_WHAMMY, 75, 50, 35, 0, 0)}},
    {"DETUNE",        50, {FB(PX_B_PITCH, PX_PIT_DETUNE, 45, 50, 0, 0, 0)}},
    /* 21..24 synths */
    {"SQUARE LEAD",   32, {FB(PX_B_SYN, PX_SYN_SQUARE, 60, 40, 55, 100, 0)}},
    {"JAZZ ORGAN",    35, {FB(PX_B_SYN, PX_SYN_ORGAN, 10, 50, 25, 50, 50), FB(PX_B_MOD, PX_MOD_ROTARY, 40, 60, 50, 0, 0)}},
    {"STRING PAD",    29, {FB(PX_B_SYN, PX_SYN_BS_STRINGS, 50, 35, 50, 50, 48)}},
    {"SQ BRASS",      33, {FB(PX_B_SYN, PX_SYN_SQ_BRASS, 50, 40, 50, 0, 50)}},
    /* 25..26 special effects and utility */
    {"SLICER",        54, {FB(PX_B_SFX, PX_SFX_SLICER, 50, 75, 30, 0, 0)}},
    {"NOISY ROOM",    51, {FB(PX_B_GATE, PX_GATE_SUPPRESSOR, 67, 20, 100, 0, 0), FB(PX_B_COMP, PX_CMP_STUDIO, 30, 35, 50, 50, 0)}},
};
typedef char fact_count_check[sizeof FACT / sizeof FACT[0] == NFACTORY ? 1 : -1];   /* the table holds exactly the factory slots */
void px_preset_factory(px_preset_t *p, int idx)
{
    base_preset(p);
    if (idx < 0 || idx >= NPRESETS) idx = 0;
    if (idx < NFACTORY) {
        setname(p, FACT[idx].name);
        for (int j = 0; j < 6; j++) {
            if (!FACT[idx].b[j].b1) continue;
            const int b = FACT[idx].b[j].b1 - 1;
            if (b != PX_B_GATE) p->on[b] = 1;
            p->type[b] = FACT[idx].b[j].type; memcpy(p->p[b], FACT[idx].b[j].p, 5);
        }
        p->patch_volume = FACT[idx].lvl ? FACT[idx].lvl : 50;
        return;
    }
    char n[14] = "INIT ";
    n[5] = (char)('0' + (idx + 1) / 10); n[6] = (char)('0' + (idx + 1) % 10); n[7] = 0;
    setname(p, n);
}

/* ============================================================ recalc ======= */
static const uint16_t SLICE_PAT[8] = {0xAAAA, 0xCCCC, 0xF0F0, 0xB6B6, 0x9249, 0xEEEE, 0xDB6D, 0x8888};

static void triode_reset(px_engine *e)
{
    memset(&e->triode.up, 0, sizeof e->triode.up);
    memset(&e->triode.down, 0, sizeof e->triode.down);
    e->triode.cathode_v = PXT_BIAS;
    e->triode.output_dc = 0.0f;
    e->triode.cathode_step = onepole_k(2.0f * e->sr, 0.0022f * PXT_CATHODE_KOHM);
    e->triode.dc_step = onepole_k(2.0f * e->sr, 0.022f);
}

static void rc_dyn(px_engine *e)
{
    const px_preset_t *p = &e->cur;
    float sr = e->sr;
    const uint8_t *q = p->p[PX_B_GATE];
    e->gate_thr = db2lin(-80.0f + f01(q[0]) * 60.0f);
    e->gate_close = e->gate_thr * 0.89125094f;  /* 1 dB of hysteresis */
    e->gate_open_step = 1.0f / (0.0005f * sr);
    e->gate_rel = expf(-1.0f / (0.001f * (5.0f + f01(q[1]) * 495.0f) * sr));

    const int active = p->type[PX_B_GATE] == PX_GATE_SUPPRESSOR;
    e->suppressor.active = active;
    e->suppressor.disabled = q[0] == 0;
    e->suppressor.hush = f01(q[3]);
    e->suppressor.peak_rel = expf(-1.0f / (0.018f * sr));
    e->suppressor.sustain_rel = expf(-1.0f / (0.080f * sr));
    e->suppressor.learn = onepole_k(sr, 8.0f);
    e->suppressor.fall = onepole_k(sr, 0.15f);
    e->suppressor.attack = onepole_k(sr, 0.00015f);
    e->suppressor.release = onepole_k(sr, 0.030f + 0.970f * f01(q[1]));
    e->suppressor.sensitivity = db2lin(-80.0f + 52.0f * f01(q[0]));
    if (e->suppressor.floor > e->suppressor.sensitivity * 0.5f) e->suppressor.floor = e->suppressor.sensitivity * 0.5f;
    e->suppressor.split_k = onepole_k(sr, 0.000053f); /* fixed 3 kHz complementary split */
    e->suppressor.hold = (unsigned)(0.035f * sr);
    /* Keep delayed pitch output alive without adding audio latency. */
    for (int i = 0; i < PX_NBLK; ++i) {
        if (p->order[i] == PX_B_GATE) break;
        if (p->order[i] == PX_B_PITCH && p->on[PX_B_PITCH]) e->suppressor.hold += (unsigned)(0.100f * sr);
    }
    e->hum_mode = active && p->on[PX_B_GATE] ? q[2] / 26 : 0;

    q = p->p[PX_B_COMP];
    const int t = cmp_type(p->type[PX_B_COMP]);
    e->cmp_rel = expf(-1.0f / (0.15f * sr));
    e->cmp_mix = 1.0f;
    switch (t) {
    case PX_CMP_SQUASH:
        e->cmp_k = f01(q[0]) * 10.0f;
        e->cmp_att = expf(-1.0f / (0.001f * (1.0f + f01(q[1]) * 49.0f) * sr));
        e->cmp_make = db2lin(-6.0f + f01(q[2]) * 18.0f) * (1.0f + e->cmp_k * 0.15f);
        break;
    case PX_CMP_STUDIO:
        e->cmp_k = f01(q[0]) * 4.0f;
        e->cmp_att = expf(-1.0f / (0.001f * (1.0f + f01(q[1]) * 49.0f) * sr));
        e->cmp_rel = expf(-1.0f / (0.2f * sr));
        e->cmp_make = db2lin(-6.0f + f01(q[2]) * 18.0f) * (1.0f + e->cmp_k * 0.15f);
        e->cmp_mix = f01(q[3]);
        break;
    case PX_CMP_OPTO:                                  /* optical cell: 10 ms attack, slow program-like release */
        e->cmp_k = f01(q[0]) * 6.0f;
        e->cmp_att = expf(-1.0f / (0.010f * sr));
        e->cmp_rel = expf(-1.0f / (0.6f * sr));
        e->cmp_make = db2lin(-6.0f + f01(q[1]) * 18.0f) * (1.0f + e->cmp_k * 0.15f);
        e->cmp_mix = f01(q[2]);
        break;
    default:                                           /* slow gear: volume swell after each pick attack */
        e->cmp_rise = onepole_k(sr, 0.05f + f01(q[0]) * f01(q[0]) * 1.95f);
        e->cmp_thr = db2lin(-30.0f - f01(q[1]) * 30.0f);
        e->cmp_make = db2lin(-6.0f + f01(q[2]) * 18.0f);
        e->cmp_att = expf(-1.0f / (0.001f * sr));
        e->cmp_rel = expf(-1.0f / (0.05f * sr));
        e->cmp_slowk = onepole_k(sr, 0.03f);
        break;
    }
}

#ifndef HAM_GAIN
#define HAM_GAIN 0.64f                                 /* (BANK ORGAN's level at the defaults, host) */
#endif
#include "px_banksyn.h"                                 /* the waveform-following synths */

#ifndef PX_UP_STAB_POLY
#define PX_UP_STAB_POLY 0                              /* v98 A/B build: POLY OCTAVE HQ (and POLY SHIFTER) with the plain +1; POG keeps PX_UP_STAB, so
                                                          POG at CHARACTER 0 is the steadied POLY OCTAVE HQ (which crackles? owner's test, 2026-11-29) */
#endif
/* v98 POG OCTAVE HQ (docs/research/POG-OCTAVE.md): the tuning at CHARACTER 100, and its setup; CHARACTER c in 0..1 scales each
 * part (the enrichment and the onset path by c, the voicing's dB and corner frequencies towards nothing), c = 0 is POLY OCTAVE HQ */
px_pog_tune_t px_pog_tune = {
    0.008f, 0.055f, 0.080f,                            /* h1, h3, h4: the 3rd and 4th ~25 dB under the octave, the 1st ~35 (sines 110..880 Hz) */
    0.35f, 2500.0f,                                    /* onset path */
    150.0f, 2600.0f, 3.0f,                             /* +1: low cut (4th order: the POGs' -50 dB under 90 Hz), presence */
    40.0f, 220.0f, 2.5f, 0.9f,                         /* -1: low cut, low-mid */
    0.5f,                                              /* -1: per-band shaping (500 Hz..2 kHz from -44 to about -24 dB of the voice) */
    1.0f,                                              /* top band's octave (8 kHz between the Micro POG's and the POG's) */
    -0.35f,                                            /* level per CHARACTER step (round 3: flat across CHARACTER with POG_BASE_DB) */
    -1.0f,                                             /* the -1's level per CHARACTER step (round 3: -2 dropped it 3 dB at 100) */
    2.5f,                                              /* CHARACTER 100: 2.5 times the measured POG */
    3.8f,                                              /* OCT +2: at 100 as loud as OCT +1 at 100 (round 3: 4.5 read 1.5 dB over once steadied and lifted) */
};
#ifndef POG_MIX_EXP
#define POG_MIX_EXP 0.4f
#endif
#ifndef POG_BASE_DB
#define POG_BASE_DB 1.5f
#endif
static void pog_coef(float *c, const px_bq *b) { c[0] = b->b0; c[1] = b->b1; c[2] = b->b2; c[3] = b->a1; c[4] = b->a2; }
static void pog_setup(px_engine *e, int is_pog, float c, float o2)
{
    const px_pog_tune_t *t = &px_pog_tune;
    e->pog.on = is_pog;                                /* v98 round 3: the 46 bands at every setting (CHARACTER 0 no longer switches
                                                          to POLY OCTAVE HQ's 26: no jump in tracking or level) */
    e->pog.o2 = o2 * t->o2_gain;
    e->erb_pitch.pog_o2 = e->pog.o2;
    if (!e->pog.on) return;
    /* CHARACTER: 0..50 brings the tuning (the POGs as measured) in, 50..100 takes it on to boost times it; the voicing's
     * dB follows, its corner frequencies stop at their values */
    const float m = c <= 0.5f ? 2.0f * c : 1.0f + (c - 0.5f) * 2.0f * (t->boost - 1.0f);
    const float mq = c <= 0.5f ? 2.0f * c : 1.0f + (c - 0.5f) * 2.0f * (t->boost - 1.0f) * 0.5f;   /* (the voicing's dB: half the boost) */
    c = c <= 0.5f ? 2.0f * c : 1.0f;                   /* (the corners) */
    const float rate = e->sr * 0.25f;                  /* the bank's rate */
    px_bq b;
    const float uf = 20.0f + c * (t->up_hp - 20.0f);  /* the +1's low cut: 4th order (Butterworth: Q 0.541, 1.307) */
    bq_highpass(&b, rate, uf, 0.5412f); pog_coef(e->pog.eq[0], &b);
    bq_highpass(&b, rate, uf, 1.3066f); pog_coef(e->pog.eq[1], &b);
    bq_peak(&b, rate, t->up_pres_f, 0.8f, mq * t->up_pres_db); pog_coef(e->pog.eq[2], &b);
    bq_highpass(&b, rate, 20.0f + c * (t->dn_hp - 20.0f), 0.7071f); pog_coef(e->pog.eq[3], &b);
    bq_peak(&b, rate, t->dn_peak_f, t->dn_peak_q, mq * t->dn_peak_db); pog_coef(e->pog.eq[4], &b);
    e->pog.hx = m * t->hx; e->pog.dsq = m * t->dn_sq;
    {   /* (the coefficients only: the state of a running filter is kept) */
        px_bq a = e->pog.hx_in, o = e->pog.hx_out;
        bq_lowpass(&e->pog.hx_in, e->sr, 5500.0f, 0.7071f); bq_lowpass(&e->pog.hx_out, e->sr, 12000.0f, 0.7071f);
        e->pog.hx_in.z1 = a.z1; e->pog.hx_in.z2 = a.z2; e->pog.hx_out.z1 = o.z1; e->pog.hx_out.z2 = o.z2;
    }
    e->pog.h1 = m * t->h1; e->pog.h3 = m * t->h3; e->pog.h4 = m * t->h4;
    e->pog.trim = powf(10.0f, (POG_BASE_DB + m * t->trim_db) * 0.05f);   /* v98 round 3: the 46 bands' +1 is 1.5 dB under POLY's */
    e->pog.dtrim = powf(10.0f, (-POG_BASE_DB + m * t->dn_trim_db) * 0.05f);   /* (the -1 where it was) */
    e->pog.tr = m * t->tr;
    e->pog.tr_k = 1.0f - expf(-2.0f * PI_F * t->tr_fc / e->sr);
}
static void rc_pitch(px_engine *e)
{
    e->up_stab = 0;                                    /* (v98: set again below for POLY / LOWEST OCTAVE HQ) */
    const px_preset_t *p = &e->cur;
    float sr = e->sr;
    const uint8_t *q = p->p[PX_B_PITCH];
    const int poggy = p->type[PX_B_PITCH] % PX_PIT_COUNT == PX_PIT_POG_HQ;
    const int neu = px_type_canonical(PX_B_PITCH, p->type[PX_B_PITCH] % PX_PIT_COUNT) == PX_PIT_POLYOCT_HQ;   /* POLY OCTAVE 2 (type 4 since v105) */
    const int pog = poggy || neu;                      /* the POG voicing path */
    uint8_t pq[PX_NPAR];
    if (pog) {                                         /* v98 POG OCTAVE HQ: set up as POLY OCTAVE HQ (RANGE full, no OCT -2), then CHARACTER */
        for (int k = 0; k < PX_NPAR; ++k) pq[k] = q[k];
        if (poggy) { pq[3] = 100; pq[4] = 0; }        /* (POLY OCTAVE 2 keeps its RANGE and OCT -2) */
        q = pq;
    }
    e->pog.ranged = (uint8_t)neu;
    e->pog.cut_hz = neu ? erb_range_cut_hz(q[3]) : 0.0f;   /* v104 POLY OCTAVE 2: RANGE's cutoff in Hz */
    const int raw = pog ? PX_PIT_POLYOCT_HQ : p->type[PX_B_PITCH] % PX_PIT_COUNT;
    int t = px_type_canonical(PX_B_PITCH, raw);
    int hq = t == PX_PIT_POLYOCT_HQ;
    hq |= t == PX_PIT_LOWEST_HQ;
    if (hq && !e->erb_pitch_active) {
        erb_prepare(e);
        memset(&e->erb_pitch, 0, sizeof e->erb_pitch);
    }
    e->erb_pitch_active = hq;
    e->ps_nv = 0; e->ps_glide = 1.0f;
    switch (t) {
    case PX_PIT_OCTAVER:                               /* analog: flip-flop divider (-1, -2) + rectifier (+1) */
        bq_lowpass(&e->oct_lp, sr, 500.0f, 0.7f);
        bq_lowpass(&e->oct_lp2, sr, 500.0f, 0.7f);
        bq_lowpass(&e->oct_sublp, sr, 150.0f + f01(q[4]) * 650.0f, 0.7f);
        bq_lowpass(&e->oct_sublp2, sr, 100.0f + f01(q[4]) * 400.0f, 0.7f);
        bq_bandpass(&e->oct_bp, sr, 900.0f, 0.7f);
        bq_highpass(&e->oct_uphp, sr, 60.0f, 0.7f);
        e->oct_dry = f01(q[0]); e->oct_s1 = f01(q[1]) * 2.5f; e->oct_s2 = f01(q[2]) * 2.5f; e->oct_up = f01(q[3]) * 2.0f;
        break;
    case PX_PIT_POLYOCT_HQ:
    case PX_PIT_LOWEST_HQ:
        e->ps_nv = hq ? 0 : 2; e->ps_dry = f01(q[0]);
        e->ps_W[0] = 1400.0f; e->ps_inc[0] = 0.5f / 1400.0f; e->ps_lvl[0] = octave_down_level(f01(q[1]), hq);
        e->ps_W[1] = 1000.0f; e->ps_inc[1] = -1.0f / 1000.0f; e->ps_lvl[1] = octave_up_level(f01(q[2]), hq);
        e->up_stab = pog ? PX_UP_STAB : PX_UP_STAB_POLY;   /* v98: the +1 steadied (erb_bank); the -1 as it was. A/B build: POLY OCTAVE HQ without */
        e->erb_pitch.down2 = t == PX_PIT_POLYOCT_HQ && raw == t ? octave_down_level(f01(q[4]), 1) * PX_SUB2_LEVEL : 0.0f;
        /* v73: RANGE (and LOWEST OCTAVE HQ) no longer cut the bank at a fixed note, which left a chord over that
         * note silent: the octave-down follows the lowest sounding band (erb_bank), RANGE 1 the lowest note
         * alone, up to 100 nearly every note; the make-up gain keeps the level (tools/research/low_bench.py) */
        e->erb_pitch.low_sel = 0.0f;
        e->erb_pitch_range = ERB_FULL;
        if (t == PX_PIT_POLYOCT_HQ) e->erb_pitch_range = neu ? erb_range_pos_p(e->pog.cut_hz) : erb_range_band(raw != t || q[3] > 100 ? (raw != t ? 0 : 100) : q[3]);   /* RANGE: the OC-3's note cut */
        else if (hq) {
            e->erb_pitch_range = erb_range_band(q[3] > 100 ? 100 : q[3]);                 /* LOWEST OCTAVE HQ has it too (FULL = 0): the octave-down follows the lowest sounding band (v73, erb_bank), with make-up gain */
            e->erb_pitch.low_sel = LOW_SEL_MIN;
            /* the more RANGE cuts, the more make-up: x1 at FULL (0) and 100, up to x1.7 (+4.6 dB) at 1 (the lowest note alone, which RANGE then thins out) */
            const int v = q[3] > 100 ? 100 : q[3];
            const float rboost = v == 0 ? 1.0f : 1.0f + LOW_RANGE_BOOST * (1.0f - (float)(v - 1) / 99.0f);
            e->ps_lvl[0] *= LOW_MAKEUP * PX_LOWEST_HQ_GAIN * rboost; e->erb_pitch.down2 *= LOW_MAKEUP;
        }
        if (t == PX_PIT_POLYOCT_HQ && raw == t && q[3] >= 1 && q[3] < 100 && !neu) {   /* (POLY OCTAVE 2: no make-up or lift: they made its OCT -1 boom at RANGE 50..90) */
            /* RANGE engaged: the -1 gets (a) the make-up for what RANGE thins out, (100 / RANGE)^0.196 (a single low E was -7 dB at RANGE 1, -2.7 dB at 25; a chord -13 dB at 1), and (b) the volume LOWEST OCTAVE HQ
             * keeps (it is about 9 dB louder than this type on a single low note; owner: "still too quiet when RANGE is engaged"): + PX_POLY_RANGE_LIFT dB, reached by RANGE 90 and fading out to nothing at 100 (no jump) */
            const float fade = (float)(100 - q[3]) * 0.1f;
            e->ps_lvl[0] *= powf(100.0f / (float)q[3], PX_POLY_RANGE_MAKEUP) * powf(10.0f, PX_POLY_RANGE_LIFT * 0.05f * (fade > 1.0f ? 1.0f : fade));
        }
        break;
    case PX_PIT_POLYSHIFT: {                           /* v104 virtual capo: the full-band delay-line voice (as WHAMMY's), the whole signal moved by SHIFT + CENTS */
        const int st = (int)(f01(q[0]) * 24.0f + 0.5f) - 12;
        const float semis = (float)st + (f01(q[1]) - 0.5f);
        e->ps_nv = 0; e->ps_dry = 0.0f; e->ps_lvl[0] = 1.0f;   /* the wet voice alone: MIX scales it (pitch_run's WHAMMY-style branch) */
        e->ps_pwt = 600.0f + 8.0f * f01(q[3]) * 100.0f;   /* WINDOW: 600 (0) .. 1400 (100) samples; glided per sample (ps_pw), not in GL_F */
        if (e->ps_pw <= 0.0f) e->ps_pw = e->ps_pwt;
        e->ps_rt = expf(semis * 0.05776227f);          /* 2^(semis/12) */
        if (e->ps_r <= 0.0f) e->ps_r = e->ps_rt;
        e->ps_glide = 0.002f;                          /* a turned SHIFT glides over ~10 ms, both ways */
        e->psh.mix = f01(q[2]);
    } break;
#ifdef PX_DROPTUNE
    case PX_PIT_DROPTUNE: {                            /* WP10: SHIFT -12..+12 st, FINE +-50 cents; one time-domain voice, MIX scales it (dry otherwise) */
        const int st = (int)(f01(q[0]) * 24.0f + 0.5f) - 12;
        const float semis = (float)st + (f01(q[1]) - 0.5f);
        e->ps_nv = 0; e->ps_dry = 0.0f; e->ps_lvl[0] = 1.0f;
        e->ps_rt = expf(semis * 0.05776227f);
        if (e->ps_r <= 0.0f) e->ps_r = e->ps_rt;
        e->ps_glide = 0.002f;
        e->psh.mix = f01(q[2]);
        if (!e->dt_on
#ifdef PX_PROPITCH
            || e->dt_type != PX_PIT_DROPTUNE
#endif
            ) {
            td_opt_t o; td_defaults(&o);               /* the measured Drop Tune configuration (docs/research/WP10-RESULTS.md) */
            o.W = 2048; o.L = 768; o.cl = 512; o.js = 4; o.omax = 1200; o.herm = 1; o.refine = 1; o.onset = 1; o.onth = 20.0f; o.mode = 2;
            td_init(&e->dt, 0.0, &o); e->dt_on = 1;
#ifdef PX_PROPITCH
            e->dt_type = PX_PIT_DROPTUNE;
#endif
        }
    } break;
#endif
#ifdef PX_PROPITCH
    case PX_PIT_PROPITCH: {                            /* WP10: SHIFT -12..+12 st, FINE +-50 cents; the same time-domain voice as DOWN TUNE (no latency), MIX scales it */
        const int st = (int)(f01(q[0]) * 24.0f + 0.5f) - 12;
        const float semis = (float)st + (f01(q[1]) - 0.5f);
        e->ps_nv = 0; e->ps_dry = 0.0f; e->ps_lvl[0] = 1.0f;
        e->ps_rt = expf(semis * 0.05776227f);
        if (e->ps_r <= 0.0f) e->ps_r = e->ps_rt;
        e->ps_glide = 0.002f;
        e->psh.mix = f01(q[2]);
        if (!e->dt_on || e->dt_type != PX_PIT_PROPITCH) {
            td_opt_t o; td_defaults(&o);               /* the Drop Tune configuration, plus the up-shift guard */
            o.W = 2048; o.L = 768; o.cl = 512; o.js = 4; o.omax = 1200; o.herm = 1; o.refine = 1; o.onset = 1; o.onth = 20.0f; o.mode = 2; o.aa = 1;
            o.dsoft = 500; o.lmin = 250; o.cthr = 0.85f; o.rehold = 128;   /* down-shifts splice early, whenever the waveform matches (mean delay 12 ms instead of 23) */
            o.ucl = 512; o.ujs = 4; o.ucs = 8; o.uomax = 1200; o.ulead = 256; o.uL = 384;   /* the up-shift's search is spread over 256 samples (a synchronous full search made late blocks on the pedal, a light one made the upper registers wobble) and its crossfade is 384 */
            td_init(&e->dt, 0.0, &o); e->dt_on = 1; e->dt_type = PX_PIT_PROPITCH;
        }
        if (e->ps_rt > 1.0f) td_lowpass(&e->dt, 0.45f / e->ps_rt);   /* nothing may fold back over fs/2 after an up-shift */
        else { for (int k = 0; k < 5; ++k) e->dt.aab[k] = 0.0f; e->dt.aaz[0] = e->dt.aaz[1] = 0.0f; }
    } break;
#endif
    case PX_PIT_WHAMMY: {
        float st = (f01(q[0]) - 0.5f) * 48.0f, m = f01(q[1]);
#ifdef PX_PROPITCH
        e->ps_nv = 0; e->ps_dry = 0.0f; e->ps_lvl[0] = m; e->psh.mix = m;   /* WP10: WHAMMY runs on PRO PITCH SHIFT's time-domain voice (same controls: SHIFT +-24, MIX, GLIDE) */
        e->ps_rt = expf(st * 0.05776227f);
        if (e->ps_r <= 0.0f) e->ps_r = e->ps_rt;
        e->ps_glide = onepole_k(sr, 0.003f + f01(q[2]) * f01(q[2]) * 0.6f);
        if (!e->dt_on || e->dt_type != PX_PIT_WHAMMY) {
            td_opt_t o; td_defaults(&o);               /* PRO PITCH SHIFT's configuration */
            o.W = 2048; o.L = 768; o.cl = 512; o.js = 4; o.omax = 1200; o.herm = 1; o.refine = 1; o.onset = 1; o.onth = 20.0f; o.mode = 2; o.aa = 1;
            o.dsoft = 500; o.lmin = 250; o.cthr = 0.85f; o.rehold = 128;
            o.ucl = 512; o.ujs = 4; o.ucs = 8; o.uomax = 1200; o.ulead = 256; o.uL = 384;
            td_init(&e->dt, 0.0, &o); td_init(&e->dt2, 0.0, &o); e->dt_on = 1; e->dt_type = PX_PIT_WHAMMY; e->dt_rm = e->dt_rm2 = 1.0f;
        }
        break;
#endif
        e->ps_nv = 1; e->ps_dry = 1.0f - m; e->ps_lvl[0] = m;
        e->ps_W[0] = 1400.0f; e->ps_invW = 1.0f / 1400.0f;
        e->ps_rt = expf(st * 0.05776227f);             /* 2^(st/12) */
        if (e->ps_r <= 0.0f) e->ps_r = e->ps_rt;
        e->ps_glide = onepole_k(sr, 0.003f + f01(q[2]) * f01(q[2]) * 0.6f);
    } break;
    case PX_PIT_HARMONY: {
        float r = expf((float)HARM_ST[harm_idx(q[0])] * 0.05776227f);
        e->ps_nv = 1; e->ps_dry = 1.0f; e->ps_lvl[0] = f01(q[1]) * 1.1f;
        e->ps_W[0] = r < 1.0f ? 1400.0f : 1100.0f; e->ps_inc[0] = (1.0f - r) / e->ps_W[0];
    } break;
    default: {                                         /* doubler: +c and -c cents */
        float c = 3.0f + f01(q[0]) * 27.0f, m = f01(q[1]);
        float r0 = expf(c * 0.000577623f), r1 = expf(-c * 0.000577623f);
        e->ps_nv = 2; e->ps_dry = 1.0f - 0.5f * m;
        e->ps_W[0] = 1200.0f; e->ps_inc[0] = (1.0f - r0) / 1200.0f; e->ps_lvl[0] = 0.6f * m;
        e->ps_W[1] = 1100.0f; e->ps_inc[1] = (1.0f - r1) / 1100.0f; e->ps_lvl[1] = 0.6f * m;
    } break;
    }
    if (e->ps_ph[1] == 0.0f && e->ps_ph[0] == 0.0f) e->ps_ph[1] = 0.37f;
    pog_setup(e, pog, poggy ? f01(p->p[PX_B_PITCH][4]) : 0.0f, poggy ? f01(p->p[PX_B_PITCH][3]) : 0.0f);   /* (POLY OCTAVE 2: CHARACTER 0, no OCT +2) */
    if (pog) {   /* v98 round 3: several voices up add up past full scale (DRY 50 and all octaves at 100 peaked 1.18 on a chord):
                    a fixed trim from the knobs, (sum of their squares)^-POG_MIX_EXP over 1, no level follower (dynamics kept) */
        const uint8_t *k = p->p[PX_B_PITCH];
        const float d = f01(k[0]), a = f01(k[1]), b = f01(k[2]), c = f01(neu ? k[4] : k[3]), sum = d * d + a * a + b * b + c * c;
        const float g = sum > 1.0f ? powf(sum, -POG_MIX_EXP) : 1.0f;
        e->ps_dry *= g; e->ps_lvl[0] *= g; e->ps_lvl[1] *= g; e->pog.o2 *= g; e->erb_pitch.pog_o2 = e->pog.o2;
    }
}

/* v76: the settings a type starts with when it is picked (the pedal's model knob, the editor, MIDI): every setting at the middle, so a mix and a level are never left at 0 from the
 * type before it, except the types where the middle is not the neutral setting (the boosts' unity points, the fuzz, the acoustic pair, the hum filter). The gate block keeps its
 * settings (its third one is the preset level). */
void px_type_defaults(int blk, int type, uint8_t *p)
{
    if (blk == PX_B_GATE) return;
    uint8_t d[PX_NPAR] = {50, 50, 50, 50, 50};
    if (blk == PX_B_BST) switch (type) {
    case PX_BST_RANGEMASTER: d[1] = 0; d[2] = 0; break;                        /* VOLUME 50 = unity, single coil, treble booster */
    case PX_BST_EPBOOST: d[0] = 0; d[1] = 0; break;                            /* near unity on guitar loops, EARLY */
    case PX_BST_ENHANCE: d[1] = 0; break;                                      /* LOUDER 0 = unity */
    case PX_BST_ACOUSTIC: d[0] = 55; d[1] = 40; d[3] = 0; break;               /* LOW CUT about 70 Hz, DEQUACK 40, BODY flat, NOTCH off, LEVEL 0 dB */
    case PX_BST_SIGNATURE: d[0] = 60; d[1] = 55; d[2] = 25; d[3] = 30; break;  /* BODY, FOCUS, RICHNESS, PUNCH, LEVEL 0 dB */
    }
#ifdef PX_DROPTUNE
    if (blk == PX_B_PITCH && type == PX_PIT_DROPTUNE) { d[0] = 42; d[1] = 50; d[2] = 100; }   /* -2 semitones (drop D), no fine, fully wet */
#endif
#ifdef PX_PROPITCH
    if (blk == PX_B_PITCH && type == PX_PIT_PROPITCH) { d[0] = 100; d[1] = 50; d[2] = 100; }  /* +12 semitones (octave up), no fine, fully wet */
#endif
    if (blk == PX_B_PITCH && type == PX_PIT_POLYSHIFT) d[3] = 100;             /* WINDOW 100 = 1400 samples, the voice as first approved */
    if (blk == PX_B_SFX && type == PX_SFX_LOFI) d[2] = 25;                    /* keep the pick present at the stock mix */
    if (blk == PX_B_COMP && type == PX_CMP_SWELL) d[2] = 16;                   /* Allow headroom on sustained guitar. */
    if (blk == PX_B_FILTER && type == PX_FLT_ENVWAH) d[2] = 45;               /* keep the stock sweep grounded on low strings */
    if (blk == PX_B_FILTER && type == PX_FLT_VOXWAH) d[2] = 0;                 /* LEVEL 0 = the guitar's loudness */
    if (blk == PX_B_DRIVE && type == PX_DRV_FUZZFACE) { d[0] = 65; d[4] = 0; } /* FUZZ, VOLUME 50, P90, BIAS 50, germanium */
    if (blk == PX_B_DRIVE && type == PX_DRV_ACOUSTIC) d[0] = 60;               /* DRIVE: breaking up */
    if (blk == PX_B_SFX && type == PX_SFX_ACSIM) { d[0] = 100; d[1] = 0; }     /* v101: all MIC, DREADNOUGHT, BODY and TOP as designed, LEVEL 0 dB */
    if (blk == PX_B_SYN) switch (type) {                                       /* the waveform-following synths */
    case PX_SYN_ORGAN: d[0] = 10; d[2] = 25; break;                            /* JAZZ, SUSTAIN low: the picks still shape it */
    case PX_SYN_BS_STRINGS: case PX_SYN_BS_CHOIR:
    case PX_SYN_BS_STRINGS_OCT: case PX_SYN_BS_CHOIR_OCT: d[1] = 35; break;
    case PX_SYN_BS_PIPE: d[0] = 40; d[1] = 30; break;
    case PX_SYN_SQ_BASS: d[0] = 30; d[1] = 30; d[3] = 30; break;
    case PX_SYN_SQ_BRASS: d[1] = 40; d[3] = 0; break;
    case PX_SYN_SQ_FLUTE: d[0] = 45; d[1] = 20; d[2] = 30; d[3] = 0; break;
    case PX_SYN_HAMMOND: d[0] = 30; d[1] = 60; d[2] = 35; d[3] = 30; break;   /* BLUES, the percussion on, a little drive, Leslie slow */
    case PX_SYN_BS_ARCADE: d[0] = 40; d[1] = 50; d[2] = 35; d[3] = 20; break;   /* pulse 25 %, a mid arpeggio, a little crush */
    }
    for (int k = 0; k < PX_NPAR; k++) p[k] = d[k];
}
/* ---- v76: ACOUSTIC PREAMP (BST) and ACOUSTIC DRIVE (SFX), for a piezo pickup into a PA or a recorder (docs/research/ACOUSTIC-BOOSTS-RESEARCH.md) ---- */
static void bq_ident(px_bq *b) { bq_set(b, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f); }
static void ap_set(px_ap *a, float sr, const uint8_t *q)
{
    const float lc = f01(q[0]), dq = f01(q[1]), body = f01(q[2]), nt = f01(q[3]);
    bq_highpass(&a->hp, sr, 20.0f * powf(10.0f, lc), 0.7071f);               /* LOW CUT 20 Hz .. 200 Hz */
    bq_peak(&a->dq1, sr, 2600.0f, 0.8f, -6.0f * dq);                          /* the quack dip */
    bq_highshelf(&a->dq2, sr, 6500.0f, -5.0f * dq);                           /* the brittle top */
    bq_peak(&a->dyn, sr, 2900.0f, 1.0f, -7.0f * dq);                          /* the extra dip on the pick attack (blended by the attack detector) */
    if (body < 0.5f) { bq_peak(&a->b1, sr, 300.0f, 0.9f, -16.0f * (0.5f - body)); bq_ident(&a->b2); }   /* BODY below noon: the box cut out of the lows-mids */
    else { bq_lowshelf(&a->b1, sr, 160.0f, 10.0f * (body - 0.5f)); bq_highshelf(&a->b2, sr, 8000.0f, 6.0f * (body - 0.5f)); }   /* above: low body and air */
    if (q[3] != a->notch) a->nt.z1 = a->nt.z2 = 0.0f;
    a->notch = q[3];
    if (a->notch) { const float f = 80.0f * powf(50.0f, nt); bq_notch(&a->nt, sr, f, f * 0.125f, 24.0f); }   /* the feedback notch, 80 Hz .. 4 kHz, Q 8, 24 dB */
    a->amt = dq;
    a->kef = onepole_k(sr, 0.003f); a->kes = onepole_k(sr, 0.06f); a->kta = onepole_k(sr, 0.002f); a->ktr = onepole_k(sr, 0.05f); a->kl = onepole_k(sr, 0.01f);
    a->lvl_t = db2lin((f01(q[4]) - 0.5f) * 24.0f + 0.8f);                    /* (+0.8 dB: the default dips cost that much loudness on the guitar loops) */
    if (a->lvl == 0.0f) a->lvl = a->lvl_t;
}
static inline float ap_tick(px_ap *a, float x)
{
    const float ax = px_abs(x);
    a->ef += (ax - a->ef) * a->kef; a->es += (ax - a->es) * a->kes;
    float y = bq_run(&a->dq2, bq_run(&a->dq1, bq_run(&a->hp, x)));
    if (a->amt > 0.01f) {                                                      /* the attack follows the fast level over the slow one; noise under -60 dB does not count */
        const float want = a->ef > 0.001f ? (a->ef / (a->es + 1e-4f) - 1.3f) * (1.0f / 1.5f) : 0.0f, w = want < 0.0f ? 0.0f : want > 1.0f ? 1.0f : want;
        a->tr += (w - a->tr) * (w > a->tr ? a->kta : a->ktr);
        const float d = bq_run(&a->dyn, y); y += a->tr * (d - y);
    }
    y = bq_run(&a->b2, bq_run(&a->b1, y));
    if (a->notch) y = bq_run(&a->nt, y);
    a->lvl += (a->lvl_t - a->lvl) * a->kl;
    return y * a->lvl;
}
#ifndef PX_AD_OS
#define PX_AD_OS 2                                     /* the clipper's rate factor: 2 (half-band in and out; the dry is delayed to match) or 1 */
#endif
static void bq_lp1(px_bq *b, float fs, float f)     /* a one-pole low-pass: a gentle slope keeps the phase near the dry signal's, so the blend does not comb */
{
    const float w = PI_F * clampf_hz(fs, f) / fs, K = sinf(w) / cosf(w);
    bq_set(b, K, K, 0.0f, 1.0f + K, K - 1.0f, 0.0f);
}
static void ad_set(px_ad *d, float sr, const uint8_t *q)
{
    const float dr = f01(q[0]), pz = f01(q[2]), tn = f01(q[3]);
    bq_highpass(&d->hp, sr, 90.0f + 170.0f * pz, 0.7071f);                     /* the piezo's lows are taken off before the clipper (woofy bass) */
    bq_lp1(&d->lp, sr, 9000.0f - 5200.0f * pz);                                /* and its top (fizz) */
    bq_peak(&d->dip, sr, 2500.0f, 0.9f, -5.0f * pz);                           /* and a little of its quack */
    bq_lp1(&d->tone, sr, 2500.0f * powf(4.0f, tn));                            /* TONE after the clipper: 2.5 .. 10 kHz */
    d->g = 1.0f + 60.0f * dr * dr; d->bias = 0.2f; d->off = px_tanh(d->bias);
    d->wet_n = 1.3f / (1.0f + 0.6f * (d->g - 1.0f));
    d->blend_t = f01(q[1]);
    d->blend_step = 1.0f / (0.010f * sr);
    d->kdc = onepole_k(sr, 0.0057f); d->kl = onepole_k(sr, 0.01f);
    d->lvl_t = db2lin((f01(q[4]) - 0.5f) * 24.0f);
    if (d->lvl == 0.0f) {
        d->lvl = d->lvl_t;
        d->blend = d->blend_t;
    }
}
static inline float ad_clip(const px_ad *d, float u) { return px_tanh(d->g * u + d->bias) - d->off; }   /* a soft clipper, a little asymmetric (even harmonics) */
static inline float ad_tick(px_ad *d, float x)
{
    float w = bq_run(&d->dip, bq_run(&d->lp, bq_run(&d->hp, x)));
#if PX_AD_OS == 2
    float u0, u1; pxp_up(&d->os, w, &u0, &u1);
    pxp_push(&d->os, ad_clip(d, u0)); pxp_push(&d->os, ad_clip(d, u1));
    w = pxp_down(&d->os);
    d->dl[d->di] = x; d->di = (d->di + 1u) % 20u;                              /* the dry waits as long as the half-band filters take (18.5 samples) */
    const float dry = 0.5f * (d->dl[d->di] + d->dl[(d->di + 1u) % 20u]);   /* the delays 19 and 18 */
#else
    w = ad_clip(d, w); const float dry = x;
#endif
    w *= d->wet_n;
    d->dc += (w - d->dc) * d->kdc; w -= d->dc;
    w = bq_run(&d->tone, w);
    d->lvl += (d->lvl_t - d->lvl) * d->kl;
    const float delta = d->blend_t - d->blend;
    d->blend = delta > d->blend_step ? d->blend + d->blend_step
             : delta < -d->blend_step ? d->blend - d->blend_step : d->blend_t;
    return (dry + (w - dry) * d->blend) * d->lvl;
}
#include "px_acsim.h"                                   /* v101 SFX ACOUSTIC SIM */
/* v99: SIGNATURE's colour core is the Xotic EP Booster V2's JFET stage (Aion FX trace, 2023: MMBF5457, VA about 8.4 V, drain 8k2, source 4k7 bypassed by
 * 10 uF through the 10k GAIN rheostat; 1k + 15k into 3n3 (3 kHz) after it). The JFET's numbers are not on the trace: IDSS 3 mA, Vp -1.5 V are typical MMBF5457
 * values (an assumption). In the audio band the 10 uF is a short, so the stage is memoryless with Rac = 4k7 || GAIN; its drain is solved per gate volt here
 * (outside the sample loop, only when RICHNESS changes) and the sample loop interpolates the table. RICHNESS 0..100 is the GAIN pot 10k .. 100 ohm (log). */
#define SIG_EP_VA 8.4f
#define SIG_EP_RD 8200.0f
#define SIG_EP_RS 4700.0f
#define SIG_EP_IDSS 3e-3f
#define SIG_EP_VP (-1.5f)
#define SIG_EP_VMAX 2.0f                                /* the table's gate range, volts (+-) */
static float sig_ep_id(float vgs, float vds)          /* square-law JFET, saturation and triode regions */
{
    const float beta = SIG_EP_IDSS / (SIG_EP_VP * SIG_EP_VP), vov = vgs - SIG_EP_VP;
    if (vov <= 0.0f) return 0.0f;
    if (vds < 0.0f) vds = 0.0f;
    return vds >= vov ? beta * vov * vov : beta * vds * (2.0f * vov - vds);
}
static float sig_ep_solve(float vg, float vs0, float id0, float rac)   /* monotonic drain-current solve, to about 1 nA */
{
    float lo = 0.0f, hi = (SIG_EP_VA - vs0 + id0 * rac) / (SIG_EP_RD + rac);
    for (int k = 0; k < 20; k++) {
        const float m = 0.5f * (lo + hi), vs = vs0 + (m - id0) * rac;
        if (m < sig_ep_id(vg - vs, SIG_EP_VA - m * SIG_EP_RD - vs)) lo = m; else hi = m;
    }
    return 0.5f * (lo + hi);
}
static void sig_ep_table(px_signature *s, int rich)
{
    float lo = 0.0f, hi = SIG_EP_IDSS;                 /* the bias: Id = f(Vgs = -Id Rs) */
    for (int k = 0; k < 20; k++) {
        const float m = 0.5f * (lo + hi);
        if (m < sig_ep_id(-m * SIG_EP_RS, SIG_EP_VA - m * (SIG_EP_RD + SIG_EP_RS))) lo = m; else hi = m;
    }
    const float id0 = 0.5f * (lo + hi), vs0 = id0 * SIG_EP_RS;
    const float rg = 10000.0f * powf(10.0f, -0.02f * (float)rich), rac = SIG_EP_RS * rg / (SIG_EP_RS + rg);
    const float gm = 2.0f * (SIG_EP_IDSS / (SIG_EP_VP * SIG_EP_VP)) * (-vs0 - SIG_EP_VP), a = SIG_EP_RD * gm / (1.0f + gm * rac);   /* the small-signal gain */
    for (int i = 0; i < PX_SIG_EP_N; i++) {
        const float vg = SIG_EP_VMAX * (2.0f * (float)i / (float)(PX_SIG_EP_N - 1) - 1.0f);
        s->ep[i] = (sig_ep_solve(vg, vs0, id0, rac) - id0) * SIG_EP_RD / a;   /* the drain's AC, un-inverted, at unity small-signal gain */
    }
    s->ep_gain = rich >= 10 ? 1.0f : 0.1f * (float)rich;
    s->ep_q = rich;
}
static void signature_set(px_signature *s, float sr, const uint8_t *q)
{
    const float body = f01(q[0]), focus = f01(q[1]);
    bq_lowshelf(&s->low, sr, 230.0f, -8.0f * focus);
    bq_peak(&s->mid, sr, 650.0f, 0.7f, 4.0f * focus);   /* v99: the Rangemaster's mid hump (our RANGEMASTER: +2 dB at 400-700 Hz re 1 kHz, the bass rolled off); FOCUS 100: -7.7 dB at 80 Hz, +3.9 at 700, +4.8 at 8 kHz */
    bq_peak(&s->body, sr, 350.0f, 0.65f, 8.0f * (body - 0.5f));
    bq_highshelf(&s->definition, sr, 2800.0f, 4.8f * focus);
    s->color_k = onepole_k(sr, 1.0f / (2.0f * PI_F * 6000.0f));   /* v99: anti-alias before the JFET curve (was 4 kHz) */
    s->post_k = onepole_k(sr, 1.0f / (2.0f * PI_F * 3000.0f));    /* v99: the V2's 16k / 3n3 RC (BRIGHT off) */
    s->dc_k = onepole_k(sr, 1.0f / (2.0f * PI_F * 20.0f));
    s->fast_k = onepole_k(sr, 0.003f);
    s->slow_k = onepole_k(sr, 0.070f);
    s->glide_k = onepole_k(sr, 0.010f);
    const int rich = q[2] > 100 ? 100 : (int)q[2];
    if (s->level == 0.0f) s->ep_q = -1;
    if (rich != s->ep_q) sig_ep_table(s, rich);
    s->richness_target = s->ep_gain;
    s->punch_target = 2.0f * f01(q[3]);                 /* v98: up to ~+8 dB on the pick (0.90: ~+5, heard as nothing) */
    s->env_k = onepole_k(sr, 0.030f);
    s->level_target = db2lin(24.0f * (f01(q[4]) - 0.5f));
    if (s->level == 0.0f) {
        s->richness = s->richness_target;
        s->punch = s->punch_target;
        s->level = s->level_target;
    }
}

static inline float signature_tick(px_signature *s, float x)
{
    float y = bq_run(&s->body, bq_run(&s->mid, bq_run(&s->low, x)));
    /* v99: the EP Booster V2's JFET stage, driven at a reference playing level: the drive follows the playing level (v98) so the stage sees a solid pick
     * (0.3 V peak of pickup EMF, mean |x| 0.0955 engine units at 2 V per unit) at any level; a pick above the running level goes further into the curve */
    s->color_lp[0] += s->color_k * (y - s->color_lp[0]);
    s->color_lp[1] += s->color_k * (s->color_lp[0] - s->color_lp[1]);
    /* v99: the floor 0.003 -> 0.0006 and the cap 12 -> 1000: a re-amp at about -55 dBFS RMS (engine units) got 15 % of the colour on the pedal
     * (docs/SIGNATURE.md); now the same from -20 to about -65 dBFS */
    const float ay = px_abs(y);
    s->env += s->env_k * (ay - s->env);
    float gn = 0.0955f / (s->env + 0.0003f); if (gn > 1000.0f) gn = 1000.0f; if (gn < 1.0f) gn = 1.0f;
    const float vg = s->color_lp[1] * gn * 2.0f;        /* gate volts (2 V of pickup EMF per engine unit, PXP_EMF_PER_UNIT) */
    float t = (vg + SIG_EP_VMAX) * ((float)(PX_SIG_EP_N - 1) / (2.0f * SIG_EP_VMAX));
    if (t < 0.0f) t = 0.0f; if (t > (float)(PX_SIG_EP_N - 1) - 0.001f) t = (float)(PX_SIG_EP_N - 1) - 0.001f;
    const int i = (int)t; const float fr = t - (float)i;
    const float drain = s->ep[i] + fr * (s->ep[i + 1] - s->ep[i]);   /* beyond +-2 V: the clipped drain stays where it is */
    const float color = (drain - vg) * (0.5f / gn);     /* what the stage adds, back in engine units at the playing level */
    s->post += s->post_k * (color - s->post);
    s->color_dc += s->dc_k * (s->post - s->color_dc);
    s->richness += s->glide_k * (s->richness_target - s->richness);
    y += s->richness * (s->post - s->color_dc);

    /* Lift the pick on a rising envelope. The floor suppresses gain
     * modulation on very quiet inputs and the slow envelope catches up on sustain. */
    const float magnitude = px_abs(y);
    s->fast += s->fast_k * (magnitude - s->fast);
    s->slow += s->slow_k * (magnitude - s->slow);
    const float rise = s->fast - 1.15f * s->slow;
    const float attack = rise > 0.0f ? rise / (s->fast + 0.001f) : 0.0f;   /* v99: floor 0.004 -> 0.001: +3.4 dB at -54 dBFS RMS (was about +2); on -80 dBFS hiss under 0.7 dB of flutter */
    s->punch += s->glide_k * (s->punch_target - s->punch);
    y *= 1.0f + s->punch * attack;

    s->level += s->glide_k * (s->level_target - s->level);
    return s->level * bq_run(&s->definition, y);
}

static void rc_bst(px_engine *e)
{
    const uint8_t *q = e->cur.p[PX_B_BST];
    memcpy(e->bst_applied, q, sizeof e->bst_applied);
    switch (e->cur.type[PX_B_BST] % PX_BST_COUNT) {
    case PX_BST_MAXIMIZER: pxp_bbe_set(&e->bbe, (float)q[0], (float)q[1]); break;   /* LO CONTOUR, PROCESS */
    case PX_BST_EPBOOST: pxp_ep_set(&e->ep, (float)q[0], (float)q[1], e->sr); break;   /* GAIN, VOICE */
    case PX_BST_RANGEMASTER: pxp_rm_set(&e->rm, (float)q[0], (float)q[1], (float)q[2]); break;   /* VOLUME, PICKUP, BODY: the state is kept on a knob move (the volume glides) */
    case PX_BST_ENHANCE: pxe_set(&e->enh, (float)q[0], (float)q[1]); break;   /* BETTER, LOUDER; the filter state is kept on a knob move (the mixes glide over 10 ms) */
    case PX_BST_ACOUSTIC: ap_set(&e->ap, e->sr, q); break;   /* LOW CUT, DEQUACK, BODY, NOTCH, LEVEL */
    case PX_BST_SIGNATURE: signature_set(&e->signature, e->sr, q); break;
    default: break;                                    /* reserved ids (v99: FIXED WAH in FILTER, FUZZ FACE in DRIVE) */
    }
}
/* Keep the previous filter/circuit alive during jumps in voicing. Queue the
 * latest edit during the ramp so fast MIDI updates never restart it abruptly. */
static void bst_edit(px_engine *e)
{
    if (e->bst_fade && e->run.on[PX_B_BST]) {
        e->bst_edit_pending = 1;
        return;
    }
    e->bst_edit_pending = 0;
    e->bst_fade = 0;
    const uint8_t *q = e->cur.p[PX_B_BST];
    if (e->run.on[PX_B_BST]) {
        switch (e->cur.type[PX_B_BST]) {
        case PX_BST_EPBOOST:
            if (q[1] != e->bst_applied[1]) {
                e->bst_previous.ep = e->ep;
                e->bst_fade = e->bst_fade_length;
            }
            break;
        case PX_BST_ACOUSTIC:
            if (memcmp(q, e->bst_applied, 4)) {         /* LEVEL already glides */
                e->bst_previous.ap = e->ap;
                e->bst_fade = e->bst_fade_length;
            }
            break;
        case PX_BST_SIGNATURE:
            if (memcmp(q, e->bst_applied, 3)) {         /* PUNCH and LEVEL already glide */
                e->bst_previous.signature = e->signature;
                e->bst_fade = e->bst_fade_length;
            }
            break;
        default: break;
        }
    }
    rc_bst(e);
}

static inline float bst_tick(px_engine *e, int type, float x)
{
    if (e->bst_fade) {
        float previous, next;
        switch (type) {
        case PX_BST_EPBOOST:
            previous = pxp_ep_tick(&e->bst_previous.ep, x);
            next = pxp_ep_tick(&e->ep, x);
            break;
        case PX_BST_ACOUSTIC:
            previous = ap_tick(&e->bst_previous.ap, x);
            next = ap_tick(&e->ap, x);
            break;
        default:                                      /* SIGNATURE */
            previous = signature_tick(&e->bst_previous.signature, x);
            next = signature_tick(&e->signature, x);
            break;
        }
        const float mix = 1.0f - (float)e->bst_fade * e->bst_fade_step;
        --e->bst_fade;
        return previous + mix * (next - previous);
    }
    switch (type) {
    case PX_BST_RANGEMASTER: return pxp_rm_tick(&e->rm, x);
    case PX_BST_EPBOOST: return pxp_ep_tick(&e->ep, x);
    case PX_BST_MAXIMIZER: return pxp_bbe_tick(&e->bbe, x);
    case PX_BST_ENHANCE: return pxe_tick(&e->enh, x);
    case PX_BST_ACOUSTIC: return ap_tick(&e->ap, x);
    case PX_BST_SIGNATURE: return signature_tick(&e->signature, x);
    default: return x;
    }
}

/* the SPECIAL FX family's sounds, on a state of their own (v99: the SPECIAL FX block's, FILTER's wahs, SYNTH's SQUARE SYNTH). t: the SFX type id */
static void fx_set(px_fxs *s, float sr, int t, const uint8_t *q)
{
    switch (t) {
    case PX_SFX_AUTOWAH:                               /* envelope filter (Mu-Tron style) */
        s->c = 1.0f + f01(q[0]) * 15.0f;           /* sensitivity */
        s->qd = 1.0f - f01(q[1]) * 0.85f;
        s->d = 800.0f + f01(q[2]) * 2700.0f;       /* range */
        s->a = onepole_k(sr, 0.008f);
        s->b = onepole_k(sr, 0.05f + f01(q[3]) * 0.45f);
        break;
    case PX_SFX_LFOWAH:
        s->inc = (0.1f + f01(q[0]) * f01(q[0]) * 7.9f) / sr;
        s->c = f01(q[1]);
        s->qd = 1.0f - f01(q[2]) * 0.85f;
        s->d = f01(q[3]);
        break;
    case PX_SFX_RING:
        s->inc = 20.0f * powf(100.0f, f01(q[0])) / sr;
        s->mix = f01(q[1]);
        s->c = f01(q[2]) * 0.5f;
        s->d = 1.3f / sr;                          /* wobble LFO */
        break;
    case PX_SFX_SLICER:
        s->inc = (2.0f + f01(q[0]) * 14.0f) / (16.0f * sr);
        s->c = f01(q[1]);
        s->pat = SLICE_PAT[(int)(f01(q[2]) * 7.99f)];
        s->a = onepole_k(sr, 0.002f);
        break;
    case PX_SFX_LOFI:
        bq_highpass(&s->f1, sr, 350.0f + f01(q[0]) * 250.0f, 0.7f);
        bq_lowpass(&s->f2, sr, 1500.0f + f01(q[0]) * 2500.0f, 1.4f);
        s->c = 1.0f + f01(q[1]) * 8.0f;
        s->mix = f01(q[2]);
        break;
    default:                                           /* square synth: square + sub through a swept low-pass */
        bq_lowpass(&s->f1, sr, 700.0f, 0.7f);
        s->c = f01(q[0]);
        s->qd = 1.0f - f01(q[1]) * 0.85f;
        s->d = f01(q[2]);
        s->mix = f01(q[3]);
        s->a = onepole_k(sr, 0.002f);
        s->b = onepole_k(sr, 0.15f);
        if (s->ff == 0.0f) s->ff = 1.0f;
        break;
    }
}

static void rc_sfx(px_engine *e)
{
    const uint8_t *q = e->cur.p[PX_B_SFX];
    const int t = e->cur.type[PX_B_SFX] % PX_SFX_COUNT;
    if (t == PX_SFX_CRUSH) {
        int bits = 16 - (int)(f01(q[0]) * 14.0f + 0.5f);
        /* The lowest settings need a guitar-scale step. Join the original
         * quantizer at seven bits and retain a zero band for decaying notes. */
        const float exponent = bits < 7 ? 5.0f + 0.2f * (float)(bits - 2) : (float)(bits - 1);
        e->crush_q = powf(2.0f, exponent);
        e->crush_k = 1 + (int)(f01(q[1]) * 39.0f + 0.5f);
        e->sfx.mix = f01(q[2]);
    } else if (t == PX_SFX_ACSIM) as_set(&e->as, e->sr, q);
    else if (!px_type_retired(PX_B_SFX, t)) fx_set(&e->sfx, e->sr, t, q);
}
/* v99 FILTER: FIXED WAH (the circuit, px_pedals.h), ENVELOPE WAH and AUTO WAH (the SFX wahs, on their own state) */
static void rc_flt(px_engine *e)
{
    const uint8_t *q = e->cur.p[PX_B_FILTER];
    switch (e->cur.type[PX_B_FILTER] % PX_FLT_COUNT) {
    case PX_FLT_ENVWAH: fx_set(&e->flt, e->sr, PX_SFX_AUTOWAH, q); break;
    case PX_FLT_AUTOWAH: fx_set(&e->flt, e->sr, PX_SFX_LFOWAH, q); break;
    default: pxp_vw_set(&e->vw, (float)q[0], (float)q[1], (float)q[2]); break;   /* POSITION, PEAK, LEVEL */
    }
}
/* POLY OCT FUZZ's clipper: the Fuzz Face voicing (FUZZ_FACE) with FUZZ 0..1, TONE and LEVEL at noon. The same
 * arithmetic as the v66 drive setup for that row, so the sound is unchanged. */
static void fuzz_setup(px_drive_state *state, float sr, int os, float fuzz)
{
    const drv_v *d = &FUZZ_FACE;
    const float osr = sr * (float)os, tone = 0.5f, level = 0.5f;
    state->gain = drive_gain(d, fuzz);
    bq_hp1(&state->hp, sr, (float)d->hp);
    state->pre = 0;
    bq_lowpass(&state->lp, sr, (float)d->lp, 0.7f); state->pre |= 2;
    state->clip = d->clip;
    state->bias = (float)d->bias * 0.01f;
    state->gate = 0.0f;
    state->off = px_tanh(state->bias);
    state->dcb = 1;
    state->dck = 2.0f * PI_F * 12.0f / osr;
    state->tm = d->tm; state->np = 1;
    bq_lowpass(&state->t1, osr, (float)d->t0 * powf((float)d->t1 / (float)d->t0, tone), 0.7f);
    state->blend = 0.0f;
    state->level = 0.07f * 2.0f * level * powf(10.0f, -3.0f * 0.05f);   /* (v36 trim of the Fuzz Face row) */
}

static void lowest_pitch_reset(px_engine *e)
{
    const float sel = e->erb_pitch.low_sel, down2 = e->erb_pitch.down2;
    memset(&e->erb_pitch, 0, sizeof e->erb_pitch);
    e->erb_pitch.low_sel = sel; e->erb_pitch.down2 = down2;
}

static __attribute__((noinline)) float lowest_pitch_run(px_engine *e, float x)
{
    /* v73: the bank's octave-down of the lowest sounding band (was px_lowest_sub.h's tracked sub) */
    return x * e->ps_dry + erb_octaves(e, &e->erb_pitch, x, e->ps_lvl[1], e->ps_lvl[0], e->erb_pitch_range);
}

/* v75 HUM FILTER, MAINS = AUTO: which mains is in the signal. Six resonators (Goertzel: 50 / 100 / 150 Hz and 60 / 120 / 180 Hz) run over the block's input
 * (before the notches); at the end of each half-second window the 60 Hz family's power is compared with the 50 Hz family's. A guitar's own notes land on
 * both families about alike, a hum lands on one, so a ratio over 4 (about 6 dB) two windows running switches the mains (about one second), and the notches
 * are re-aimed. Costs 12 multiply-adds a sample while AUTO is chosen. */
static void rc_eq(px_engine *e);
static void hum_detect(px_engine *e, const float *x, int n)
{
    for (int r = 0; r < 6; r++) {
        float s1 = e->hum_s1[r], s2 = e->hum_s2[r]; const float c = e->hum_c[r];
        for (int k = 0; k < n; k++) { const float s0 = x[k] + c * s1 - s2; s2 = s1; s1 = s0; }
        e->hum_s1[r] = s1; e->hum_s2[r] = s2;
    }
    e->hum_n += n;
    if (e->hum_n < (int)(e->sr * 0.5f)) return;
    float p[6];
    for (int r = 0; r < 6; r++) { p[r] = e->hum_s1[r] * e->hum_s1[r] + e->hum_s2[r] * e->hum_s2[r] - e->hum_c[r] * e->hum_s1[r] * e->hum_s2[r]; e->hum_s1[r] = e->hum_s2[r] = 0.0f; }
    e->hum_n = 0;
    const float p50 = p[0] + p[1] + p[2] + 1e-12f, p60 = p[3] + p[4] + p[5] + 1e-12f;
    const int want = p60 > 4.0f * p50 && p[3] > 4*p[0] && p[4] > 4*p[1] && p[5] > 4*p[2] ? 60 : p50 > 4.0f * p60 && p[0] > 4*p[3] && p[1] > 4*p[4] && p[2] > 4*p[5] ? 50 : e->hum_hz;
    if (e->suppressor.open && e->hum_hz && want != e->hum_hz) {
        const int a = want == 60 ? 3 : 0, b = want == 60 ? 0 : 3;
        for (int i = 0; i < 3; ++i) if (p[a+i] < 16.0f * p[b+i]) { e->hum_vote = 0; return; }
    }
    if (want == e->hum_hz) { e->hum_vote = 0; return; }
    if (++e->hum_vote < 2) return;
    e->hum_vote = 0; e->hum_hz = want;
    /* The input stage crossfades to the newly selected bank. */
}

#define PX_EQ_GLIDE_STRIDE 4
static int eq_setup(const px_engine *e, px_bq *filters)
{
    const px_preset_t *p = &e->cur;
    float sr = e->sr;
    const uint8_t *q = p->p[PX_B_EQ];
    int t = p->type[PX_B_EQ] % PX_EQ_COUNT;
#define EQDB(k) ((f01(q[k]) - 0.5f) * 24.0f)
    if (t == PX_EQ_5BAND) {
        bq_lowshelf(&filters[0], sr, 100.0f, EQDB(0));
        bq_peak(&filters[1], sr, 400.0f, 1.0f, EQDB(1));
        bq_peak(&filters[2], sr, 1000.0f, 1.0f, EQDB(2));
        bq_peak(&filters[3], sr, 2500.0f, 1.0f, EQDB(3));
        bq_highshelf(&filters[4], sr, 6000.0f, EQDB(4));
        return 5;
    } else if (t == PX_EQ_GEQ) {                       /* the 5-band graphic of the Californian lead amps */
        bq_peak(&filters[0], sr, 80.0f, 1.4f, EQDB(0));
        bq_peak(&filters[1], sr, 240.0f, 1.4f, EQDB(1));
        bq_peak(&filters[2], sr, 750.0f, 1.4f, EQDB(2));
        bq_peak(&filters[3], sr, 2200.0f, 1.4f, EQDB(3));
        bq_peak(&filters[4], sr, 6600.0f, 1.4f, EQDB(4));
        return 5;
    } else {
        bq_lowshelf(&filters[0], sr, 100.0f, EQDB(0));
        bq_peak(&filters[1], sr, 150.0f * powf(33.0f, f01(q[1])), 0.4f + f01(q[3]) * 5.6f, EQDB(2));
        bq_highshelf(&filters[2], sr, 5000.0f, EQDB(4));
        return 3;
    }
#undef EQDB
}

static void rc_eq(px_engine *e)
{
    e->eq_n = eq_setup(e, e->eq);
    e->eq_left = e->eq_wait = 0;
}

static void eq_edit(px_engine *e)
{
    eq_setup(e, e->eq_target);
    e->eq_left = (int)(0.012f * e->sr / PX_EQ_GLIDE_STRIDE + 0.5f);
    e->eq_wait = 0;
}

static inline void eq_advance(px_engine *e)
{
    const float k = 1.0f / (float)e->eq_left--;
    for (int i = 0; i < e->eq_n; i++) bq_glide(&e->eq[i], &e->eq_target[i], k);
    e->eq_wait = PX_EQ_GLIDE_STRIDE;
}

static void rc_mod(px_engine *e)
{
    const px_preset_t *p = &e->cur;
    float sr = e->sr;
    const uint8_t *q = p->p[PX_B_MOD];
    int t = p->type[PX_B_MOD] % PX_MOD_COUNT;
    float r = f01(q[0]);
    e->mod_fb = 0.0f; e->mod_mix = 1.0f;
    switch (t) {
    case PX_MOD_CHORUS:                                /* bucket-brigade chorus: triangle LFO, dark wet path */
        e->mod_inc = (0.1f + r * r * 6.0f) / sr;
        e->mod_base = 0.006f * sr; e->mod_sweep = (0.0005f + 0.0055f * f01(q[1])) * sr;
        e->mod_mix = f01(q[2]);
        bq_lowpass(&e->mod_lp, sr, 6600.0f, 0.7f);
        break;
    case PX_MOD_DIMENSION: {
        static const float RATE[4] = {0.25f, 0.25f, 0.5f, 0.5f}, DEP[4] = {0.0005f, 0.0009f, 0.0007f, 0.0012f};
        int m = (int)(r * 3.99f);
        e->mod_inc = RATE[m] / sr; e->mod_base = 0.006f * sr; e->mod_sweep = DEP[m] * sr;
        e->mod_mix = f01(q[1]);
        bq_lowpass(&e->mod_lp, sr, 8000.0f, 0.7f);
    } break;
    case PX_MOD_FLANGER:
        e->mod_inc = (0.05f + r * r * 4.95f) / sr;
        e->mod_sweep = f01(q[1]) * 0.008f * sr;
        e->mod_base = (0.0003f + f01(q[2]) * 0.0047f) * sr;
        e->mod_fb = f01(q[3]) * 0.92f;
        e->mod_mix = f01(q[4]);
        break;
    case PX_MOD_PHASE90: {
        e->mod_inc = (0.1f + r * r * 7.9f) / sr;
        /* Giampiccolo et al., DAFx 2024, Fig. 2, Eq. 11 and Table 1.
         * Normalize the conductances by the trapezoidal capacitor conductance. */
        const float cap = 2.0f * sr * 47e-9f;
        e->ph_lo = (1.0f / 24000.0f) / cap;
        e->ph_hi = (2.0f * 0.005367f / (2.021f * 2.021f)) / cap;
        e->mod_base = 3.25f - 5.1f + 2.021f;
        e->mod_sweep = 0.30f * f01(q[1]);
        const float input_pole = 1.0f / (2.0f * sr * 480000.0f * 10e-9f);
        const float output_pole = PI_F * 22.0f / sr;
        e->ph_in_k = input_pole / (1.0f + input_pole);
        e->ph_out_k = output_pole / (1.0f + output_pole);
        e->mod_fb = 0.0f;
        break;
    }
    case PX_MOD_STONE:
        e->mod_inc = (0.05f + r * r * 7.0f) / sr;
        e->mod_fb = f01(q[1]) * 0.7f;
        e->ph_lo = 100.0f; e->ph_hi = 400.0f + f01(q[2]) * 3100.0f;
        break;
    case PX_MOD_UNIVIBE:                               /* 4 stages with staggered caps, light-bulb LFO */
        e->mod_inc = (0.5f + r * r * 11.5f) / sr;
        e->mod_depth = f01(q[1]);
        e->mod_mix = f01(q[2]);
        e->uv_k[0] = 1.0f; e->uv_k[1] = 0.068f; e->uv_k[2] = 31.9f; e->uv_k[3] = 3.19f;
        e->uv_up = onepole_k(sr, 0.006f); e->uv_dn = onepole_k(sr, 0.03f);
        break;
    case PX_MOD_OPTOTREM: {
        float hz = 1.0f + r * r * 9.0f;
        e->mod_inc = hz / sr; e->mod_depth = f01(q[1]);
        e->trem_att = onepole_k(sr, 0.005f);
        e->trem_rel = onepole_k(sr, 0.2f - (hz - 1.0f) * 0.0167f);
    } break;
    case PX_MOD_BIASTREM:
        e->mod_inc = (1.0f + r * r * 11.0f) / sr; e->mod_depth = f01(q[1]); e->mod_shape = f01(q[2]);
        break;
    case PX_MOD_HARMTREM:
        e->mod_inc = (1.0f + r * r * 9.0f) / sr; e->mod_depth = f01(q[1]);
        bq_lowpass(&e->mod_lp, sr, 300.0f + f01(q[2]) * 900.0f, 0.6f);
        break;
    case PX_MOD_ROTARY:
        e->rot_ht = (q[0] < 50) ? 0.83f : 6.7f;
        e->rot_dt = (q[0] < 50) ? 0.67f : 5.7f;
        if (e->rot_hs <= 0.0f) { e->rot_hs = e->rot_ht; e->rot_ds = e->rot_dt; }
        e->rot_hk = onepole_k(sr, 1.0f); e->rot_dk = onepole_k(sr, 4.0f);
        e->mod_depth = f01(q[1]); e->rot_bal = f01(q[2]);
        bq_lowpass(&e->mod_lp, sr, 800.0f, 0.7f);
        break;
    default:                                           /* vibrato: wet only */
        e->mod_inc = (2.0f + r * r * 12.0f) / sr;
        e->mod_base = 0.005f * sr; e->mod_sweep = f01(q[1]) * 0.004f * sr;
        break;
    }
}

/* ---- v99 DRIVE / FUZZ: FUZZ FACE (the circuit, px_pedals.h), POLY OCT FUZZ (the octave bank into the Fuzz Face clipper), ACOUSTIC DRIVE ---- */
static void ofz_reset(px_engine *e)
{
    memset(&e->ofz.erb, 0, sizeof e->ofz.erb);
    memset(e->ofz.os, 0, sizeof e->ofz.os);
    bq_reset(&e->ofz.fuzz.hp);
    bq_reset(&e->ofz.fuzz.lp);
    bq_reset(&e->ofz.fuzz.t1);
    e->ofz.fuzz.dcs = e->ofz.lp = 0.0f;
}
static void rc_drv(px_engine *e)
{
    const uint8_t *q = e->cur.p[PX_B_DRIVE];
    const float sr = e->sr;
    const int t = e->cur.type[PX_B_DRIVE] % PX_DRV_COUNT;
    if (t != e->ofz.type) { if (t == PX_DRV_OCTFUZZ) ofz_reset(e); e->ofz.type = t; }
    switch (t) {
    case PX_DRV_OCTFUZZ: {                             /* DOWN, UP, FUZZ, TONE, LEVEL */
        const float a = f01(q[0]), b = f01(q[1]), d = f01(q[3]), f = f01(q[4]);
        erb_prepare(e);
        fuzz_setup(&e->ofz.fuzz, sr, PX_OVERSAMPLE, f01(q[2]));   /* Fuzz Face at noon LEVEL */
        e->ofz.lvl[0] = octave_up_level(b, 1);
        e->ofz.lvl[1] = octave_down_level(a, 1);
        e->ofz.tone = d - 0.5f;
        e->ofz.lpk = onepole_k(sr, 1.0f / (2.0f * PI_F * 1500.0f));
        /* v66: LEVEL 0..100 as the owner asked: 0 silent, rising as the square to 0 dB at noon, then up to +6 dB */
        e->ofz.out = f < 0.5f ? 4.0f * f * f : db2lin(syn_fuzz_level_db(f));
    } break;
    case PX_DRV_ACOUSTIC: ad_set(&e->ad, sr, q); break;   /* v76: DRIVE, BLEND, PIEZO, TONE, LEVEL */
    default: pxp_ff_set(&e->ff, (float)q[0], (float)q[1], (float)q[2], (float)q[3], (float)q[4]); break;   /* FUZZ, VOLUME, PICKUP, BIAS, TRANSISTOR */
    }
}

/* ---- SYN: the SYNTH block ---- */
static void rc_syn(px_engine *e)
{
    const px_preset_t *p = &e->cur;
    float sr = e->sr;
    const uint8_t *q = p->p[PX_B_SYN];
    const int t = p->type[PX_B_SYN];
    float a = f01(q[0]), b = f01(q[1]), d = f01(q[3]), f = f01(q[4]);
    if (t != e->syn_type) {                            /* new instrument: start from a quiet state */
        if (t == PX_SYN_ORGAN || t == PX_SYN_HAMMOND) { memset(&e->erb_syn, 0, sizeof e->erb_syn); e->syn_lp = 0.0f; }
        if (px_syn_bs(t)) bs_reset(e);
        if (t == PX_SYN_ORGAN || t == PX_SYN_HAMMOND) e->org_since = 1 << 20;   /* (the first pick counts) */
        e->syn_type = t;
    }
    if (!px_syn_runs(t)) return;                       /* a tombstone: nothing to set up, the block is bypassed */
    if (px_syn_bs(t)) { bs_setup(e, t, q); return; }
    if (t == PX_SYN_HAMMOND) {                         /* v98: REGISTER, PERC, DRIVE, LESLIE, LEVEL */
        static const float R[4][5] = { {0.9f, 1.0f, 0.0f, 0.0f, 0.0f},      /* JIMMY: 88 8000 000, the percussion does the rest */
                                       {0.9f, 1.0f, 0.9f, 0.0f, 0.0f},      /* BLUES: 888 800 000 */
                                       {0.6f, 1.0f, 0.8f, 0.6f, 0.7f},      /* ROCK */
                                       {0.9f, 1.0f, 0.9f, 0.8f, 0.8f} };    /* GOSPEL: every bar out */
        const int r = q[0] >= 75 ? 3 : q[0] >= 50 ? 2 : q[0] >= 25 ? 1 : 0;
        memcpy(e->org_bar, R[r], sizeof e->org_bar);
        e->org_perc_lvl = 1.6f * b;                    /* PERC: the 2 2/3' struck on each pick */
        e->org_sus = 0.75f; e->org_swk = 0.05f;        /* a held tone, gated with the guitar */
        e->ham_on = 1;
        e->ham_drive = 1.0f + 7.0f * f01(q[2]) * f01(q[2]);
        e->ham_mk = 1.35f * powf(e->ham_drive, -0.75f);   /* (DRIVE's make-up: louder as it breaks up, not by 6 dB) */
        const int les = q[3] == 0 ? 0 : q[3] < 50 ? 1 : 2;   /* LESLIE: off, CHORALE (slow), TREMOLO (fast); the rotors ramp between */
        e->ham_les = les;
        e->ham_ht = les == 2 ? 6.7f : 0.83f; e->ham_dt = les == 2 ? 5.7f : 0.67f;
        if (e->ham_hs <= 0.0f) { e->ham_hs = e->ham_ht; e->ham_ds = e->ham_dt; }
        bq_lowpass(&e->ham_x, sr, 800.0f, 0.7f);
        erb_prepare(e);
        e->syn_lpk = onepole_k(sr, 1.0f / (2.0f * PI_F * 6000.0f));
        e->syn_out = HAM_GAIN * (f < 0.5f ? 4.0f * f * f : db2lin(12.0f * (f - 0.5f)));
        return;
    }
    if (t == PX_SYN_ORGAN) {                           /* drawbars 16' 8' 4' 2 2/3' 2' per REGISTER (tests/experiments/organ_bank) */
        static const float R[4][5] = { {0.8f, 1.0f, 0.6f, 0.0f, 0.0f},      /* JAZZ */
                                       {0.8f, 1.0f, 0.8f, 0.6f, 0.6f},      /* FULL */
                                       {0.0f, 1.0f, 0.7f, 0.6f, 0.0f},      /* GOSPEL: no 16' */
                                       {0.9f, 0.8f, 0.7f, 0.0f, 0.5f} };    /* CHURCH: slow swell */
        const int r = q[0] >= 75 ? 3 : q[0] >= 50 ? 2 : q[0] >= 25 ? 1 : 0;
        memcpy(e->org_bar, R[r], sizeof e->org_bar);
        e->ham_on = 0;
        e->org_perc_lvl = r == 3 ? 0.0f : 1.2f * b;
        e->org_sus = f01(q[2]);
        e->org_swk = r == 3 ? 0.00025f : 0.05f;
        erb_prepare(e);
        e->syn_lpk = onepole_k(sr, 1.0f / (2.0f * PI_F * (800.0f + 5200.0f * d)));
        e->syn_out = 2.0f * (f < 0.5f ? 4.0f * f * f : db2lin(12.0f * (f - 0.5f)));   /* +6 dB: the owner found it quiet on 990 */
        return;
    }
    if (t == PX_SYN_SQUARE) fx_set(&e->sqs, sr, PX_SFX_SYNTH, q);   /* v99: SWEEP, RESO, SUB, MIX */
    (void)a; (void)b;
}

/* ORGAN over a block: the bank's drawbars (the percussion restarts the 2 2/3' on a pick), then the organ's hold: the
 * wet levelled by a slow follower (SUSTAIN: a guitar's decay becomes a held tone), gated with the guitar */
static void organ_run(px_engine *e, float *xb, int n, float strim)
{
    px_erb_octave *s = &e->erb_syn;
    const float *bar = e->org_bar;
    s->mid8 = bar[1];
    for (int k = 0; k < n; ++k) {
        const float x = xb[k], a = x < 0.0f ? -x : x;
        e->org_fast += (a - e->org_fast) * 0.0224f;   /* (the gate's follower) */
        /* v99: the pick detector follows a peak envelope (~45 ms release) against its own slow average, and re-arms only when
         * the envelope has come back near that average. The fast follower it used before rode a real guitar's waveform peaks,
         * so it fired again every 60 ms through a held note: HAMMOND's key click (v99: removed) and the percussion restarting each time. */
        e->org_pk = a > e->org_pk ? a : e->org_pk * 0.9995f;
        e->org_slow += (e->org_pk - e->org_slow) * 0.0011f;
        if (e->org_pk < 1.3f * e->org_slow || e->org_pk < 1e-3f) e->org_arm = 1;
        if (e->org_arm && e->org_pk > 1.8f * e->org_slow && e->org_pk > 2e-3f && e->org_since > 2646) { e->org_perc = 1.0f; e->org_since = 0; e->org_arm = 0; }
        if (e->org_since < (1 << 30)) e->org_since++;
        e->org_perc *= 0.99985f;                       /* ~150 ms */
        s->up3 = bar[3] + e->org_perc_lvl * e->org_perc + 1e-9f;
        const float w = erb_octaves2(e, s, x, bar[2], bar[0], bar[4], ERB_FULL);
        const float wa = w < 0.0f ? -w : w;
        e->org_agc += (wa - e->org_agc) * (wa > e->org_agc ? 0.004f : 0.0003f);
        const float open = e->org_fast > 1.5e-3f ? 1.0f : 0.0f;
        e->org_gate += (open - e->org_gate) * (open > e->org_gate ? 0.02f : 0.0015f);
        e->org_swell += (e->org_gate - e->org_swell) * e->org_swk;
        float g = 0.12f / (e->org_agc + 0.02f); if (g > 6.0f) g = 6.0f;
        g = 1.0f + e->org_sus * (g - 1.0f);
        float y = w * g * e->org_swell * 1.3f;
        if (e->ham_on) {
            /* (v99: the key click, a noise burst on each pick, removed: it was heard as a click, not as an organ) */
            const float v = y * e->ham_drive;          /* the valve: asymmetric, levelled back */
            y = (v / (1.0f + (v < 0.0f ? -v : v)) + 0.08f * v / (1.0f + v * v)) * e->ham_mk;
        } else
        y = y / (1.0f + (y < 0.0f ? -y : y)) / 1.3f;   /* soft preamp grit (no tanhf in px_math) */
        if (e->ham_on && e->ham_les) {                 /* the Leslie: horn (doppler + amplitude) over 800 Hz, drum under */
            const float sr = e->sr;
            e->ham_hs += (e->ham_ht - e->ham_hs) * (1.0f / sr);          /* the horn ~1 s to change speed, */
            e->ham_ds += (e->ham_dt - e->ham_ds) * (0.25f / sr);         /* the drum ~4 s */
            e->ham_h = wrap1(e->ham_h + e->ham_hs / sr); e->ham_d = wrap1(e->ham_d + e->ham_ds / sr);
            const float lo = bq_run(&e->ham_x, y), hi = y - lo;
            e->ham_buf[e->ham_w & 511] = hi;
            const float dly = (0.0012f + 0.0005f * lfo_sin(e->ham_h)) * sr;
            const int di = (int)dly; const float fr = dly - (float)di;
            const float h0 = e->ham_buf[(e->ham_w - di) & 511], h1 = e->ham_buf[(e->ham_w - di - 1) & 511];
            e->ham_w++;
            const float horn = (h0 + fr * (h1 - h0)) * (1.0f - 0.4f * (0.5f + 0.5f * lfo_sin(wrap1(e->ham_h + 0.25f))));
            y = lo * (1.0f - 0.25f * (0.5f + 0.5f * lfo_sin(e->ham_d))) + horn * 1.2f;
        }
        e->syn_lp += e->syn_lpk * (y - e->syn_lp);
        xb[k] = e->syn_lp * e->syn_out * strim;
    }
}

static void px_recalc(px_engine *e)
{
    float sr = e->sr, osr = sr * PX_OVERSAMPLE;
    e->triode.drive = 4.0f * db2lin(valve_drive_db(f01(e->cur.valve_drive)));
    e->triode.level = valve_output_gain(e->cur.valve_level);
    rc_dyn(e);
    rc_pitch(e);
    rc_sfx(e);
    rc_bst(e);
    (void)osr;                                         /* (v38: the half-band filters have fixed coefficients) */
    rc_eq(e);
    rc_mod(e);
    rc_drv(e);
    rc_flt(e);
    rc_syn(e);
    /* v36: each type's level at noon, measured (px_trim.h): switching a block on keeps the loudness */
    const px_preset_t *p = &e->cur;
    static const float *const DB[PX_NBLK] = {0, CMP_DB, PIT_DB, SYN_DB, SFX_DB, 0, MOD_DB, DRV_DB, FLT_DB, 0};   /* (BST: the circuits set their own level) */
    static const uint8_t NT[PX_NBLK] = {1, PX_CMP_COUNT, PX_PIT_COUNT, PX_SYN_COUNT, PX_SFX_COUNT, 1,
                                        PX_MOD_COUNT, PX_DRV_COUNT, PX_FLT_COUNT, 1};
    for (int b = 0; b < PX_NBLK; b++) {
        const int type = b == PX_B_COMP ? cmp_type(p->type[b]) : p->type[b] % NT[b];
        e->btr[b] = DB[b] ? powf(10.0f, DB[b][type] * 0.05f) : 1.0f;
    }
    /* preset LEVEL (v36): -15..+15 dB, 0.3 dB a step, kept in the gate block's spare 5th setting */
    e->patch_g = powf(10.0f, ((float)p->patch_volume - 50.0f) * 0.3f * 0.05f);
}

/* ---- v75: the global settings ---- */
void px_global_default(px_global_t *g) { memset(g, 0, sizeof *g); for (int i = 0; i < 5; i++) g->eq[i] = 24; }
void px_engine_globals(px_engine *e, const px_global_t *g)
{
    const float sr = e->sr;
    px_global_t q = *g;
    if (q.hpf && q.hpf < 20u) q.hpf = 20u;
    if (q.hpf > 140u) q.hpf = 140u;
    for (int i = 0; i < 5; i++) if (q.eq[i] > 48u) q.eq[i] = 48u;
    if (q.lim > 24u) q.lim = 24u;
    e->glob = q;
    e->g_hp_on = q.hpf != 0;
    if (e->g_hp_on) bq_highpass(&e->g_hp, sr, (float)q.hpf, 0.70710678f);
    int any = 0;
    for (int i = 0; i < 5; i++) any |= q.eq[i] != 24u;
    if (any) {
        static const float F[5] = {80.0f, 250.0f, 1000.0f, 3500.0f, 9000.0f};
        const float db0 = ((float)q.eq[0] - 24.0f) * 0.5f, db4 = ((float)q.eq[4] - 24.0f) * 0.5f;
        bq_lowshelf(&e->g_eq[0], sr, F[0], db0);
        for (int i = 1; i < 4; i++) bq_peak(&e->g_eq[i], sr, F[i], 0.9f, ((float)q.eq[i] - 24.0f) * 0.5f);
        bq_highshelf(&e->g_eq[4], sr, F[4], db4);
    }
    e->g_eq_n = any ? 5 : 0;
    e->g_lim_c = q.lim ? powf(10.0f, -0.5f * (float)q.lim * 0.05f) : 0.0f;
    e->g_lim_g = 1.0f;
}

/* Return the PRE / BOOST models to rest. */
static void bst_reset(px_engine *e)
{
    pxe_init(&e->enh, e->sr); pxp_rm_init(&e->rm, e->sr); pxp_ep_init(&e->ep, e->sr); pxp_bbe_init(&e->bbe, e->sr); memset(&e->ap, 0, sizeof e->ap);
    memset(&e->signature, 0, sizeof e->signature);
}
/* v99: DRIVE's and FILTER's circuits to rest */
static void drv_reset(px_engine *e) { pxp_ff_init(&e->ff, e->sr); memset(&e->ad, 0, sizeof e->ad); }
static void flt_reset(px_engine *e) { pxp_vw_init(&e->vw, e->sr); memset(&e->flt, 0, sizeof e->flt); }
void px_engine_init(px_engine *e, float sr)
{
    memset(e, 0, sizeof(*e));
    e->sr = sr;
    e->suppressor.gain = e->suppressor.hf_gain = 1.0f;
    e->hum_fade = 1.0f;
    { static const float f[6] = {50, 100, 150, 60, 120, 180};
      for (int i = 0; i < 6; ++i) e->hum_c[i] = 2.0f * cosf(2.0f * PI_F * f[i] / sr); }

    e->oct_ff = 1.0f; e->oct_ff2 = 1.0f;
    e->syn_type = -1; e->ofz.type = -1;
    px_global_default(&e->glob); e->g_lim_g = 1.0f;
    bst_reset(e); drv_reset(e); flt_reset(e);
    px_preset_t p; px_preset_factory(&p, 0);
    px_engine_set(e, &p);
}
void px_engine_set(px_engine *e, const px_preset_t *p)
{
    e->shed = 0;                                       /* v75: a new preset: nothing shed */
    memset(e->pfs, 0, sizeof e->pfs);
    if (p->valve_on && e->triode.mix == 0.0f) triode_reset(e);
    e->triode.mix = p->valve_on ? 1.0f : 0.0f;
    if (e->cur.type[PX_B_BST] != p->type[PX_B_BST] || e->cur.on[PX_B_BST] != p->on[PX_B_BST]) bst_reset(e);   /* a different pedal, or on/off: no old state */
    if (e->cur.type[PX_B_DRIVE] != p->type[PX_B_DRIVE] || e->cur.on[PX_B_DRIVE] != p->on[PX_B_DRIVE]) drv_reset(e);
    if (e->cur.type[PX_B_FILTER] != p->type[PX_B_FILTER] || e->cur.on[PX_B_FILTER] != p->on[PX_B_FILTER]) flt_reset(e);
    if (e->cur.type[PX_B_SFX] != p->type[PX_B_SFX] || e->cur.on[PX_B_SFX] != p->on[PX_B_SFX]) memset(&e->as, 0, sizeof e->as);   /* v101 (set again by px_recalc) */
    e->bst_fade = 0;
    e->bst_edit_pending = 0;
    e->bst_fade_length = 1u + (unsigned)(0.012f * e->sr);
    e->bst_fade_step = 1.0f / (float)e->bst_fade_length;
    e->cur = *p;
    if (px_order_valid(p->order)) for (int i = 0; i < PX_NBLK; i++) e->ord[i] = p->order[i];
    else px_order_default(e->ord);
    px_recalc(e);
    if (e->cur.on[PX_B_PITCH] && e->cur.type[PX_B_PITCH] == PX_PIT_LOWEST_HQ)
        lowest_pitch_reset(e);
    e->run = e->cur;                                   /* v38: nothing gliding, nothing fading */
    e->gl_left = 0;
    for (int b = 0; b < PX_NBLK; b++) { e->bf[b] = e->bfa[b] = e->run.on[b] ? 1.0f : 0.0f; e->bfd[b] = 0; }
}

/* ---- v38: changes without clicks (px_dsp.h) ---- */
#define PX_GLIDE_TICKS 16                              /* knobs: the new values in 16 blocks of 64 frames (23 ms) */
#define PX_FADE_TICKS 16                               /* a block on / off: faded over the same time */
/* the settings that glide: gains, mixes, depths, delay times (each a plain float used as it is in the processing; the
 * filters' coefficients change at once, as they always did: a small step in a filter does not click) */
#define GLF_(f) (uint32_t)offsetof(px_engine, f)
static const uint32_t GL_F[] = {
    GLF_(cmp_make), GLF_(cmp_mix), GLF_(cmp_k), GLF_(triode.drive), GLF_(triode.level),
    GLF_(oct_dry), GLF_(oct_s1), GLF_(oct_s2), GLF_(oct_up), GLF_(ps_dry), GLF_(ps_lvl[0]), GLF_(ps_lvl[1]), GLF_(erb_pitch_range),
    GLF_(psh.mix),
    GLF_(sfx.mix), GLF_(sfx.c), GLF_(sfx.d), GLF_(flt.c), GLF_(flt.d), GLF_(sqs.mix), GLF_(sqs.c), GLF_(sqs.d),
    GLF_(bs.w[0]), GLF_(bs.w[2]),
    GLF_(syn_out), GLF_(ofz.out), GLF_(ofz.lvl[0]), GLF_(ofz.lvl[1]),
    GLF_(ofz.fuzz.gain), GLF_(ofz.tone),
    GLF_(mod_mix), GLF_(mod_depth), GLF_(mod_fb), GLF_(mod_base), GLF_(mod_sweep), GLF_(mod_shape), GLF_(ph_lo),
    GLF_(ph_hi), GLF_(rot_bal),
    GLF_(patch_g),
};
#undef GLF_
#define GL_N ((int)(sizeof GL_F / sizeof GL_F[0]))
typedef char px_gl_room[GL_N <= PX_GL_MAX ? 1 : -1];
#define GLP(e, i) ((float *)((char *)(e) + GL_F[i]))

int px_engine_change(const px_engine *e, const px_preset_t *p)
{
    const px_preset_t *c = &e->cur;
    uint8_t od[PX_NBLK];
    const uint8_t *o = p->order;
    if (!px_order_valid(o)) { px_order_default(od); o = od; }
    if (memcmp(o, e->ord, PX_NBLK)) return PX_CH_FULL;
    int k = c->valve_on != p->valve_on || c->valve_drive != p->valve_drive || c->valve_level != p->valve_level || c->patch_volume != p->patch_volume;
    for (int b = 0; b < PX_NBLK; b++) {
        if (c->type[b] != p->type[b]) return PX_CH_FULL;
        if (c->on[b] != p->on[b] || memcmp(c->p[b], p->p[b], PX_NPAR)) k = 1;
    }
    return k ? PX_CH_KNOBS : PX_CH_NONE;
}
void px_engine_prepare(const px_engine *e, const px_preset_t *p)
{
    (void)e; (void)p;                                  /* (nothing to make away from the audio side any more) */
}
void px_engine_knobs(px_engine *e, const px_preset_t *p)
{
    float was[GL_N];
    for (int i = 0; i < GL_N; i++) was[i] = *GLP(e, i);
    const px_preset_t old = e->cur;
    e->cur = *p;
    if (old.on[PX_B_GATE] != p->on[PX_B_GATE] || old.on[PX_B_PITCH] != p->on[PX_B_PITCH]) rc_dyn(e);
    if (p->valve_on && !old.valve_on && e->triode.mix == 0.0f) triode_reset(e);
    e->triode.drive = 4.0f * db2lin(valve_drive_db(f01(p->valve_drive)));
    e->triode.level = valve_output_gain(p->valve_level);
    if (px_order_valid(p->order)) for (int i = 0; i < PX_NBLK; i++) e->ord[i] = p->order[i];
    for (int b = 0; b < PX_NBLK; b++)                  /* v75: a shed block that is switched or given another type is the user's again */
        if (old.on[b] != p->on[b] || old.type[b] != p->type[b]) e->shed &= (uint16_t)~(1u << b);
    const int ff_enabled = p->on[PX_B_DRIVE] && !old.on[PX_B_DRIVE]
                        && p->type[PX_B_DRIVE] == PX_DRV_FUZZFACE;
    if (ff_enabled) {
        pxp_ff_init(&e->ff, e->sr);
        rc_drv(e);
    }
    for (int b = 0; b < PX_NBLK; b++) {
        if (!memcmp(old.p[b], p->p[b], PX_NPAR)) continue;
        switch (b) {
        case PX_B_GATE: case PX_B_COMP: rc_dyn(e); break;
        case PX_B_PITCH: rc_pitch(e); break;
        case PX_B_SFX: rc_sfx(e); break;
        case PX_B_BST: bst_edit(e); break;
        case PX_B_EQ: if (e->run.on[b]) eq_edit(e); else rc_eq(e); break;
        case PX_B_MOD: rc_mod(e); break;
        case PX_B_DRIVE: if (!ff_enabled) rc_drv(e); break;
        case PX_B_FILTER: rc_flt(e); break;
        default: rc_syn(e); break;
        }
    }
    e->patch_g = powf(10.0f, ((float)p->patch_volume - 50.0f) * 0.3f * 0.05f);
    int any = 0;
    for (int i = 0; i < GL_N; i++) {                   /* from where they were (mid-glide too) to the new values */
        float *v = GLP(e, i);
        e->gl_t[i] = *v;
        if (*v != was[i]) any = 1;
        *v = was[i];
    }
    e->gl_left = any ? PX_GLIDE_TICKS : 0;
    if (!any) for (int i = 0; i < GL_N; i++) *GLP(e, i) = e->gl_t[i];
    for (int b = 0; b < PX_NBLK; b++) {                /* blocks switched on or off (or shed): they fade */
        const int pon = (p->on[b] && !(e->shed >> b & 1));
        if (pon && (e->bfd[b] < 0 || !e->run.on[b] || e->bf[b] < 1.0f)) e->bfd[b] = 1;
        else if (!pon && e->run.on[b]) e->bfd[b] = -1;
    }
    for (int b = 0; b < PX_NBLK; b++) {                /* run: cur, the blocks still fading out kept on */
        uint8_t on = (uint8_t)((p->on[b] && !(e->shed >> b & 1)) || e->bfd[b] < 0);
        if (on && !e->run.on[b]) {
            e->bf[b] = e->bfa[b] = 0.0f;
            if (b == PX_B_PITCH && (p->type[b] == PX_PIT_POLYOCT_HQ || p->type[b] == PX_PIT_POG_HQ || p->type[b] == PX_PIT_POLY2_HQ))
                memset(&e->erb_pitch, 0, sizeof e->erb_pitch);
            if (b == PX_B_PITCH && p->type[b] == PX_PIT_LOWEST_HQ) lowest_pitch_reset(e);
            if (b == PX_B_SYN && p->type[b] == PX_SYN_ORGAN) { memset(&e->erb_syn, 0, sizeof e->erb_syn); e->syn_lp = 0.0f; }
            if (b == PX_B_DRIVE && p->type[b] == PX_DRV_OCTFUZZ) ofz_reset(e);
            if (b == PX_B_SFX && p->type[b] == PX_SFX_ACSIM) { memset(&e->as, 0, sizeof e->as); as_set(&e->as, e->sr, p->p[b]); }   /* v101: from silence */
            if (b == PX_B_SYN && px_syn_bs(p->type[b])) {
                bs_reset(e);
                bs_setup(e, p->type[b], p->p[b]);
            }
        }
        e->run.on[b] = on;
    }
    memcpy(e->run.p, p->p, sizeof p->p);
    memcpy(e->run.type, p->type, sizeof p->type);
    memcpy(e->run.order, p->order, sizeof p->order);
    e->run.valve_on = p->valve_on;
    e->run.valve_drive = p->valve_drive;
    e->run.valve_level = p->valve_level;
    e->run.patch_volume = p->patch_volume;
}
/* ---- v75: load shedding ---- */
int px_engine_heaviest(const px_engine *e)
{
    int best = -1; float bv = 0.5f;
    for (int b = 0; b < PX_NBLK; b++) {
        if (b == PX_B_GATE || !e->run.on[b] || (e->shed >> b & 1) || e->bf[b] < 1.0f) continue;
        if (e->pfs[b] > bv) { bv = e->pfs[b]; best = b; }
    }
    return best;
}
void px_engine_shed(px_engine *e, int b)
{
    if (b < 0 || b >= PX_NBLK || b == PX_B_GATE || (e->shed >> b & 1)) return;
    e->shed |= (uint16_t)(1u << b);
    px_engine_knobs(e, &e->cur);                       /* the same settings: the block fades out */
}
void px_engine_unshed(px_engine *e)
{
    if (!e->shed) return;
    e->shed = 0;
    px_engine_knobs(e, &e->cur);                       /* the blocks fade back in, from rest */
}
/* once per block, before it: the glides and the fades move on (called by the stage that runs first) */
static void px_tick(px_engine *e)
{
    if (!e->run.on[PX_B_BST]) e->bst_fade = 0;
    if (e->bst_edit_pending && !e->bst_fade) bst_edit(e);
    if (e->gl_left > 0) {
        const float k = 1.0f / (float)e->gl_left;
        for (int i = 0; i < GL_N; i++) { float *v = GLP(e, i); *v += (e->gl_t[i] - *v) * k; }
        if (--e->gl_left == 0) for (int i = 0; i < GL_N; i++) *GLP(e, i) = e->gl_t[i];
    }
    for (int b = 0; b < PX_NBLK; b++) {
        e->bfa[b] = e->bf[b];
        if (!e->bfd[b]) continue;
        float f = e->bf[b] + (float)e->bfd[b] * (1.0f / (float)PX_FADE_TICKS);
        if (f >= 1.0f) { f = 1.0f; e->bfd[b] = 0; }
        else if (f <= 0.0f) { f = 0.0f; e->bfd[b] = 0; e->run.on[b] = 0; }
        e->bf[b] = f;
    }
}

/* ========================================================== processing ===== */
#include "px_drive_os.h"                          /* v98: the clippers, the x2/x4 half-band oversampling and the 12AX7 triode stage */
static inline float rd_fracf(const float *buf, int mask, float pos)   /* pos in [0, mask+1) (the pitch shifters: float, their
                                                                         splice search is sensitive to the last bits) */
{
    int i = (int)pos; float fr = pos - (float)i;
    return buf[i] + (buf[(i + 1) & mask] - buf[i]) * fr;
}
static inline float hermite(float y0, float y1, float y2, float y3, float f)   /* 4-point cubic between y1 and y2 */
{
    float c1 = 0.5f * (y2 - y0), c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2), c2 = y0 - y1 + c1 - c3;
    return ((c3 * f + c2) * f + c1) * f + y1;
}
static inline float rd_herm(const int16_t *buf, int mask, float pos)
{
    int i = (int)pos; float f = pos - (float)i;
    return hermite((float)buf[(i - 1) & mask], (float)buf[i & mask], (float)buf[(i + 1) & mask], (float)buf[(i + 2) & mask], f)
         * (1.0f / PX_RG_Q);
}
static inline float mod_tap(const px_engine *e, float d)
{
    float pos = (float)e->mod_w - d;
    if (pos < 0.0f) pos += 2048.0f;
    return rd_herm(e->mod_buf, 2047, pos);
}
#define PS_OFFMAX 512                                  /* one period of low E */
#if !PX_RUNS
PX_HOT static float ps_align(const float *buf, int w, float d_ref, float d_new)
{                                                      /* SOLA: offset that puts the fading-in tap in phase */
    int r0 = w - (int)d_ref, best = 0;
    float bc = -1e30f;
    for (int pass = 0; pass < 2; pass++) {             /* coarse (every 8 offsets, every 4th sample), then fine */
        int lo = pass ? best - 7 : 0, hi = pass ? best + 7 : PS_OFFMAX, st = pass ? 1 : 8, b2 = best, js = pass ? 2 : 4;
        if (lo < 0) lo = 0;
        for (int o = lo; o <= hi; o += st) {
            int c0 = w - (int)(d_new + (float)o);
            float acc = 0.0f, en = 1e-9f;
            for (int j = 0; j < 64; j += js) {
                float x = buf[(r0 - j) & (PX_PS_N - 1)], y = buf[(c0 - j) & (PX_PS_N - 1)];
                acc += x * y; en += y * y;
            }
            acc = acc / sqrtf(en);                     /* normalised: loudness does not bias the choice */
            if (acc > bc) { bc = acc; b2 = o; }
        }
        best = b2;
    }
    return (float)best;
}
#else
/* v40.4: the same search, the same sums in the same order, with less work a term (a search took 41,000 CPU cycles, 4 %
 * of an audio block, and the church organ starts one every 100 samples): the reference's 16 (then 32) samples are
 * read once for all the offsets, the candidate's are read straight on where its window does not wrap, and the terms are
 * written out four at a time. The square root is px_math.c's, operation for operation. */
PX_AINL static inline float ps_sqrt(float x)            /* firmware/px_math.c sqrtf */
{
    if (x <= 0.0f) return 0.0f;
    union { float f; uint32_t i; } b;
    b.f = x;
    b.i = 0x1FBD1DF5u + (b.i >> 1);
    float y = b.f;
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    y = 0.5f * (y + x / y);
    return y;
}
#define PS_T(i) { const float y_ = q[-(i) * js]; acc += xs[i] * y_; en += y_ * y_; }
#define PS_TM(i) { const float y_ = buf[(c0 - (i) * js) & (PX_PS_N - 1)]; acc += xs[i] * y_; en += y_ * y_; }
PX_HOT static float ps_align(const float *buf, int w, float d_ref, float d_new, float *xs)   /* xs: 32 floats of scratch */
{                                                      /* SOLA: offset that puts the fading-in tap in phase */
    const int r0 = w - (int)d_ref;
    int best = 0;
    float bc = -1e30f;
    for (int pass = 0; pass < 2; pass++) {             /* coarse (every 8 offsets, every 4th sample), then fine */
        int lo = pass ? best - 7 : 0, hi = pass ? best + 7 : PS_OFFMAX, st = pass ? 1 : 8, b2 = best;
        const int js = pass ? 2 : 4, nt = 64 / js;
        if (lo < 0) lo = 0;
        for (int i = 0; i < nt; i++) xs[i] = buf[(r0 - i * js) & (PX_PS_N - 1)];
        for (int o = lo; o <= hi; o += st) {
            const int c0 = (w - (int)(d_new + (float)o)) & (PX_PS_N - 1);
            float acc = 0.0f, en = 1e-9f;
            if (c0 >= 63) {                            /* (the window in one piece) */
                const float *q = buf + c0;
                for (int i = 0; i < nt; i += 4) { PS_T(i) PS_T(i + 1) PS_T(i + 2) PS_T(i + 3) }
            } else
                for (int i = 0; i < nt; i += 4) { PS_TM(i) PS_TM(i + 1) PS_TM(i + 2) PS_TM(i + 3) }
            acc = acc / ps_sqrt(en);                   /* normalised: loudness does not bias the choice */
            if (acc > bc) { bc = acc; b2 = o; }
        }
        best = b2;
    }
    return (float)best;
}
#undef PS_T
#undef PS_TM
#endif
/* v40.4: the runs' work buffers are not on the stack (the second core's is 2.8 KB, and px_engine_part alone takes 1.9 KB
 * of it): one set a block, in the low RAM. A block's run is never on both cores at once (it is before the amp or after
 * it), and nothing is kept in them from one call to the next */
/* Feather the delayed voice near unison. Slew the blend so even a fast
 * sweep across zero cannot abruptly switch between unrelated waveforms. */
static inline float whammy_blend(float blend, float ratio)
{
    const float near = (px_abs(ratio - 1.0f) - 0.001f) * 48.0f;
    const float target = near < 0.0f ? 0.0f : near > 1.0f ? 1.0f : near;
    const float step = 1.0f / 256.0f;
    const float delta = target - blend;
    if (delta > step) return blend + step;
    if (delta < -step) return blend - step;
    return target;
}
static inline float whammy_mix(float input, float shifted, float blend)
{
    return blend == 1.0f ? shifted : input + (shifted - input) * blend;
}
#if !PX_RUNS                                           /* (the Bluetooth test image's pitch shifters, sample by sample; PX_RUNS=1: ps_step / pitch_run) */
PX_INL static inline float ps_voice_al(const float *buf, int w, float *ph, float *off, float inc, float W)
{
    float a0 = *ph, a = wrap1(a0 + inc);
    *ph = a;
    float b = a + 0.5f; if (b >= 1.0f) b -= 1.0f;
    int wa = inc > 0.0f ? (a < a0) : (a > a0);                                  /* tap A restarts (silent) */
    int wb = inc > 0.0f ? (a0 < 0.5f && a >= 0.5f) : (a0 >= 0.5f && a < 0.5f);   /* tap B restarts (silent) */
    float da = 3.0f + a * W, db = 3.0f + b * W;
    if (wa) off[0] = ps_align(buf, w, db + off[1], da);
    if (wb) off[1] = ps_align(buf, w, da + off[0], db);
    float pa = (float)w - (da + off[0]); if (pa < 0.0f) pa += (float)PX_PS_N;
    float pb = (float)w - (db + off[1]); if (pb < 0.0f) pb += (float)PX_PS_N;
    float s = lfo_sin(a * 0.5f), g = s * s;
    return rd_fracf(buf, PX_PS_N - 1, pa) * g + rd_fracf(buf, PX_PS_N - 1, pb) * (1.0f - g);
}
#endif
#if PX_RUNS
static float px_ps_xs[2][32] PX_LO(px_ps_xs);          /* ps_align's reference samples: [0] PITCH, [1] SYN */
static float px_run_y[2][32] PX_LO(px_run_y);          /* a run's output so far: [0] PITCH, [1] SYN */
#endif



/* Clean-input control path. Peak release bridges low fundamentals; the sustain
 * follower and hold prevent rectifier ripple from modulating the audio gain.
 * Upward noise learning is capped below threshold and frozen throughout notes. */
static void suppressor_detect(px_engine *e, float x, float *gain, float *hf)
{
    const float a = px_abs(x);
    e->suppressor.peak = a > e->suppressor.peak ? a : a + (e->suppressor.peak - a) * e->suppressor.peak_rel;
    const float pk = e->suppressor.peak;
    e->suppressor.mean += (a - e->suppressor.mean) * (1.0f - e->suppressor.peak_rel);
    float env = e->suppressor.sustain;
    env += (pk - env) * (pk > env ? 0.02f : 1.0f - e->suppressor.sustain_rel);
    e->suppressor.sustain = env;
    const float minimum = e->suppressor.sensitivity;
    float floor = e->suppressor.floor;
    if (pk < floor) floor += (pk - floor) * e->suppressor.fall;
    else if (!e->suppressor.open && pk < minimum * 0.5f)
        floor += (pk - floor) * e->suppressor.learn;
    e->suppressor.floor = floor;
    const float threshold = minimum + 2.0f * floor;
    if (pk > threshold || (e->suppressor.open && env > threshold * 0.45f)) {
        e->suppressor.open = 1; e->suppressor.remaining = e->suppressor.hold;
    } else if (e->suppressor.remaining) --e->suppressor.remaining;
    else e->suppressor.open = 0;
    float target = 1.0f;
    if (!e->suppressor.disabled && !e->suppressor.open) {
        float u = env / (threshold + 1e-12f);
        if (u > 1.0f) u = 1.0f;
        const float u2 = u * u, u4 = u2 * u2;
        target = u4 * u4;
        if (target < 0.0001f) target = 0.0001f;
    }
    e->suppressor.gain += (target - e->suppressor.gain) *
        (target > e->suppressor.gain ? e->suppressor.attack : e->suppressor.release);
    *gain = e->suppressor.gain;
    *hf = 1.0f;
    if (e->suppressor.hush > 0.0f) {
        e->suppressor.hf_split += e->suppressor.split_k * (x - e->suppressor.hf_split);
        const float high = px_abs(x - e->suppressor.hf_split);
        e->suppressor.hf_env += (high - e->suppressor.hf_env) * (high > e->suppressor.hf_env ? 0.04f : 0.0005f);
        float nf = e->suppressor.hf_floor;
        const float he = e->suppressor.hf_env;
        if (he < nf) nf += (he - nf) * e->suppressor.fall;
        else if ((!e->suppressor.open || (e->suppressor.disabled && pk < 0.006f)) && he > pk * 0.12f && pk > e->suppressor.mean * 1.85f)
            nf += (he - nf) * (e->suppressor.fall * 0.3f);
        e->suppressor.hf_floor = nf;
        const float noise = nf + 0.00001f;
        float u = (e->suppressor.hf_env - noise) / (noise * 2.5f);
        if (u < 0.0f) u = 0.0f;
        if (u > 1.0f || pk > env * 1.4f) u = 1.0f;
        const float ht = 1.0f - e->suppressor.hush * 0.85f * (1.0f - u);
        e->suppressor.hf_gain += (ht - e->suppressor.hf_gain) * (ht > e->suppressor.hf_gain ? e->suppressor.attack : e->suppressor.release);
        *hf = e->suppressor.hf_gain;
    } else if (e->suppressor.hf_gain < 1.0f) {
        e->suppressor.hf_gain += (1.0f - e->suppressor.hf_gain) * e->suppressor.attack;
        if (e->suppressor.hf_gain > 0.99999f) e->suppressor.hf_gain = 1.0f;
        *hf = e->suppressor.hf_gain;
    }
}
static float suppressor_sample(px_engine *e, float x, float gain, float hf)
{
    if (e->suppressor.hush > 0.0f || hf < 1.0f) {
        e->suppressor.output_lp += e->suppressor.split_k * (x - e->suppressor.output_lp);
        x -= (1.0f - hf) * (x - e->suppressor.output_lp);
    }
    return x * gain;
}
/* Two independent banks avoid coefficient switching in a live recursive filter. */
static void hum_input(px_engine *e, float *x, int n)
{
    int want = e->hum_mode == 1 ? 50 : e->hum_mode == 2 ? 60 : e->hum_mode == 3 ? (e->hum_hz == 60 ? 60 : 50) : 0;
    if (!e->hum_mode && !e->hum_current && e->hum_fade >= 1.0f) return;
    if (e->hum_mode == 3) hum_detect(e, x, n);
    if (want != e->hum_current && e->hum_fade >= 1.0f) {
        memcpy(e->hum_old, e->hum, sizeof e->hum);
        e->hum_pending = e->hum_current;
        e->hum_current = want;
        memset(e->hum, 0, sizeof e->hum);
        for (int i = 0; i < 3; ++i) if (want) bq_notch(&e->hum[i], e->sr, (float)(want * (i + 1)), 2.0f, 25.0f);
        e->hum_fade = 0.0f;
    }
    for (int k = 0; k < n; ++k) {
        float a = x[k], b = x[k];
        if (e->hum_current) for (int i = 0; i < 3; ++i) a = bq_run(&e->hum[i], a);
        if (e->hum_fade < 1.0f) {
            if (e->hum_pending) for (int i = 0; i < 3; ++i) b = bq_run(&e->hum_old[i], b);
            x[k] = b + (a - b) * e->hum_fade;
            e->hum_fade += 1.0f / (0.020f * e->sr);
            if (e->hum_fade > 1.0f) e->hum_fade = 1.0f;
        } else x[k] = a;
    }
}
/* ---- v40.4: blocks over a run of samples, pass by pass ----
 * px_engine_part ran these blocks sample by sample inside its own loop: every sample went through the block switch and
 * the type switch, and the block's state was read from and written to the engine at each one (the function is too large
 * for the compiler to keep any of it in registers). Each routine below runs one block type over the run, its state in
 * locals; a block with several voices runs them one after the other over the run (a pass each), which leaves few
 * enough values alive for the registers. The operations on each sample, and their order, are the per-sample code's:
 * the output is the same, bit for bit (the engine's golden output). */
static inline float noise_gate_gain(float x, float *env, float gain, int *open,
                                    float threshold, float close, float step, float release)
{
    const float a = px_abs(x);
    *env = a > *env ? a : a + (*env - a) * 0.9995f;
    *open = *env > (*open ? close : threshold);
    if (*open) {
        const float next = gain + step;
        return next < 1.0f ? next : 1.0f;
    }
    gain *= release;
    return gain < 1e-6f ? 0.0f : gain;
}

static inline float swell_gain(float sw, int *closing, int attack, float rise)
{
    /* Finish the fade even if the detector clears early. The delayed pick
     * reaches the output after 127 samples, leaving time to close in 64. */
    if (attack || *closing) {
        sw = sw > 1.0f / 64.0f ? sw - 1.0f / 64.0f : 0.0f;
        *closing = sw > 0.0f;
        return sw;
    }
    return sw + (1.0f - sw) * rise;
}

#if PX_RUNS
#define PS_RUN 32                                      /* a run: the shifters read up to 1,985 samples back in a 2,048-sample
                                                          ring, so no more than 63 new samples may be written ahead of them */
/* a shifter voice over n samples from ring position w: y[k] += its sample x lvl (ps_voice_al, with *ph and off in locals) */
PX_AINL static inline float ps_step(const float *buf, int w, float *pa0, float *po0, float *po1, float inc, float W, float *xs)
{
    const float a0 = *pa0, a = wrap1(a0 + inc);
    *pa0 = a;
    float b = a + 0.5f; if (b >= 1.0f) b -= 1.0f;
    const int wa = inc > 0.0f ? (a < a0) : (a > a0);
    const int wb = inc > 0.0f ? (a0 < 0.5f && a >= 0.5f) : (a0 >= 0.5f && a < 0.5f);
    const float da = 3.0f + a * W, db = 3.0f + b * W;
    if (wa) *po0 = ps_align(buf, w, db + *po1, da, xs);
    if (wb) *po1 = ps_align(buf, w, da + *po0, db, xs);
    float pa = (float)w - (da + *po0); if (pa < 0.0f) pa += (float)PX_PS_N;
    float pb = (float)w - (db + *po1); if (pb < 0.0f) pb += (float)PX_PS_N;
    const float s = lfo_sin(a * 0.5f), g = s * s;
    return rd_fracf(buf, PX_PS_N - 1, pa) * g + rd_fracf(buf, PX_PS_N - 1, pb) * (1.0f - g);
}
static __attribute__((noinline)) void ps_voice_run(const float *buf, int w, float *ph, float *off, float inc, float W,
                                                   float lvl, float *y, int n, float *xs)
{
    float a0 = *ph, o0 = off[0], o1 = off[1];
    for (int k = 0; k < n; k++) {
        y[k] = y[k] + ps_step(buf, w, &a0, &o0, &o1, inc, W, xs) * lvl;
        if (++w >= PX_PS_N) w = 0;
    }
    *ph = a0; off[0] = o0; off[1] = o1;
}
/* PITCH's shifters: POLY OCT, WHAMMY, HARMONY, DETUNE */
#ifdef PX_PROPITCH
/* WHAMMY on the time-domain voice: feathered to the dry near unison, the anti-alias filter follows the larger of the ratio and its target (its own function: td_run's frame stays small) */
static __attribute__((noinline)) void td_whammy_run(px_engine *e, float *xb, int n0, float strim)
{
    const float mm = e->psh.mix, rt = e->ps_rt, gl = e->ps_glide; float r = e->ps_r;
    float blend = e->ps_whammy_blend; const float rm = r > rt ? r : rt;
    const float m1 = rm > 2.0f ? 2.0f : rm, m2 = rm / m1;   /* up-shifts: stage 1 does up to +12 st (where this engine is good), stage 2 the rest (a single stage beyond +14 st wobbles badly: host AM 30-46 % against 0.2-0.4 % in series); down-shifts stay a single stage (a second one made them worse) */
    if (m1 > 1.0f) { if (px_abs(m1 - e->dt_rm) > 0.004f * m1) { td_lowpass(&e->dt, 0.45f / m1); e->dt_rm = m1; } }
    else if (e->dt_rm > 1.0f) { for (int k = 0; k < 5; ++k) e->dt.aab[k] = 0.0f; e->dt.aaz[0] = e->dt.aaz[1] = 0.0f; e->dt_rm = 1.0f; }
    if (m2 > 1.0f) { if (px_abs(m2 - e->dt_rm2) > 0.004f * m2) { td_lowpass(&e->dt2, 0.45f / m2); e->dt_rm2 = m2; } }
    else if (e->dt_rm2 > 1.0f) { for (int k = 0; k < 5; ++k) e->dt2.aab[k] = 0.0f; e->dt2.aaz[0] = e->dt2.aaz[1] = 0.0f; e->dt_rm2 = 1.0f; }
    for (int k = 0; k < n0; ++k) {
        r += (rt - r) * gl;
        const float r1 = r > 2.0f ? 2.0f : r;
        td_set_ratio(&e->dt, r1); td_set_ratio(&e->dt2, r / r1);
        const float x = xb[k], wet = td_sample(&e->dt2, td_sample(&e->dt, x));
        blend = whammy_blend(blend, r);
        xb[k] = whammy_mix(x, ((1.0f - mm) * x + mm * wet) * strim, blend);
    }
    e->ps_r = r; e->ps_whammy_blend = blend; e->dn = ((n0 - 1) & 1) ? 1e-15f : -1e-15f;
}
#endif
#ifdef PX_DROPTUNE
static __attribute__((noinline)) void td_run(px_engine *e, float *xb, int n0, float strim)   /* WP10: time-domain voice per sample; the dry is mixed in only if MIX < 100 */
{
    const float mm = e->psh.mix, rt = e->ps_rt, gl = e->ps_glide; float r = e->ps_r;
#ifdef PX_PROPITCH
    if (e->dt_type == PX_PIT_WHAMMY) { td_whammy_run(e, xb, n0, strim); return; }
#endif
    for (int k = 0; k < n0; ++k) {
        r += (rt - r) * gl; td_set_ratio(&e->dt, r);
        const float x = xb[k], wet = td_sample(&e->dt, x);
        xb[k] = (x + (wet - x) * mm) * strim;
    }
    e->ps_r = r; e->dn = ((n0 - 1) & 1) ? 1e-15f : -1e-15f;
}
#endif
static __attribute__((noinline)) void pitch_run(px_engine *e, int type, float *xb, int n0, float strim)
{
#ifdef PX_DROPTUNE
#ifdef PX_PROPITCH
    if ((1u << type) & ((1u << PX_PIT_DROPTUNE) | (1u << PX_PIT_PROPITCH) | (1u << PX_PIT_WHAMMY)))   /* one mask test: a chain of compares grew this frame by 8 bytes */
#else
    if (type == PX_PIT_DROPTUNE)
#endif
        { td_run(e, xb, n0, strim); return; }          /* WP10 (its own function: pitch_run's frame stays the default build's, the second core's stack has no room on the POLY OCTAVE path) */
#endif
    if (type == PX_PIT_LOWEST_HQ) {
        for (int k = 0; k < n0; ++k) xb[k] = lowest_pitch_run(e, xb[k]) * strim;
        e->dn = ((n0 - 1) & 1) ? 1e-15f : -1e-15f;
        return;
    }
    if (type == PX_PIT_POLYOCT_HQ || type == PX_PIT_POG_HQ || type == PX_PIT_POLY2_HQ) {
        e->erb_pitch.pog_o2 = e->pog.on ? e->pog.o2 : 0.0f;   /* (the bank's idle reset clears it) */
        if (e->pog.on && (e->pog.tr > 0.0f || e->pog.hx > 0.0f)) {           /* v98 POG OCTAVE HQ's onset path: at a pick, the input's top (over tr_fc) joins the
                                                          +1 for a few ms, the attack the bank's octave takes the edge off (no delay) */
            float lp = e->pog.tr_lp, fast = e->pog.tr_fast, slow = e->pog.tr_slow, g = e->pog.tr_g;
            const float k_ = e->pog.tr_k, ul = e->ps_lvl[1] * (1.0f / 3.02f), tl = e->pog.tr * ul, hl = e->pog.hx * ul;
            float hlp = e->pog.hx_lp, hlp2 = e->pog.hx_lp2;
            for (int k = 0; k < n0; ++k) {
                const float x = xb[k], a = px_abs(x);
                fast += (a - fast) * 0.05f; slow += (a - slow) * 0.0015f;   /* ~0.5 ms, ~15 ms */
                if (fast > 2.5f * slow + 1e-4f) g += (1.0f - g) * 0.25f; else g *= 0.9975f;   /* (rises in a few samples, ~9 ms down) */
                if (g < 1e-6f) g = 0.0f;
                lp += k_ * (x - lp);
                const float top = x - lp;              /* the input over tr_fc */
                float hx = 0.0f;
                if (hl != 0.0f) {                      /* its octave: |top| (twice its frequencies), high-passed twice (the rectifier's DC
                                                          and difference tones out) */
                    const float r = px_abs(bq_run(&e->pog.hx_in, top));   /* (band-limited first: fewer of the rectifier's harmonics fold back) */
                    hlp += k_ * (r - hlp); const float r1 = r - hlp;
                    hlp2 += k_ * (r1 - hlp2); hx = bq_run(&e->pog.hx_out, r1 - hlp2) * hl;
                }
                xb[k] = (x * e->ps_dry + erb_octaves(e, &e->erb_pitch, x, e->ps_lvl[1], e->ps_lvl[0], e->erb_pitch_range)
                         + top * g * tl + hx) * strim;
            }
            e->pog.hx_lp = hlp; e->pog.hx_lp2 = hlp2;
            e->pog.tr_lp = lp; e->pog.tr_fast = fast; e->pog.tr_slow = slow; e->pog.tr_g = g;
            e->dn = ((n0 - 1) & 1) ? 1e-15f : -1e-15f;
            return;
        }
#if PX_WP4_ERB
        if (type == PX_PIT_POLYOCT_HQ && px_wp4_on) {      /* WP4 design B: the bank's bands on two cores (bit-identical to the loop below) */
            float eo[PX_MAX_BLOCK];
            if (erb_octaves_par(e, &e->erb_pitch, xb, eo, n0, e->ps_lvl[1], e->ps_lvl[0], e->erb_pitch_range)) {
                for (int k = 0; k < n0; ++k) xb[k] = (xb[k] * e->ps_dry + eo[k]) * strim;
                e->dn = ((n0 - 1) & 1) ? 1e-15f : -1e-15f;
                return;
            }
        }
#endif
        for (int k = 0; k < n0; ++k) {
            const float x = xb[k];
            xb[k] = (x * e->ps_dry + erb_octaves(e, &e->erb_pitch, x, e->ps_lvl[1], e->ps_lvl[0], e->erb_pitch_range)) * strim;
        }
        e->dn = ((n0 - 1) & 1) ? 1e-15f : -1e-15f;
        return;
    }
    for (int at = 0; at < n0; at += PS_RUN, xb += PS_RUN) {
        const int n = n0 - at < PS_RUN ? n0 - at : PS_RUN, w0 = e->ps_w;
        float *const y = px_run_y[0], *const xs = px_ps_xs[0];
        {
            const float dry = e->ps_dry;
            float *buf = e->ps_buf;
            int w = w0;
            for (int k = 0; k < n; k++) {
                const float x = xb[k];
                buf[w] = x;
                if (++w >= PX_PS_N) w = 0;
                y[k] = x * dry;
            }
            e->ps_w = w;
        }
        if (type == PX_PIT_WHAMMY || type == PX_PIT_POLYSHIFT) {   /* (POLY SHIFTER: MIX scales the feather, its dry is 0) */
            const float mm = type == PX_PIT_POLYSHIFT ? e->psh.mix : 1.0f;
            float r = e->ps_r, blend = e->ps_whammy_blend;
            float a0 = e->ps_ph[0], o0 = e->ps_off[0][0], o1 = e->ps_off[0][1];
            const float rt = e->ps_rt, gl = e->ps_glide, invW = e->ps_invW, W = e->ps_W[0], lvl = e->ps_lvl[0];
            const int poly = type == PX_PIT_POLYSHIFT;
            float pw = e->ps_pw;                       /* POLY SHIFTER's window (its own glide); WHAMMY keeps W and invW */
            const float pwt = e->ps_pwt;
            int w = w0;
            for (int k = 0; k < n; k++) {
                r += (rt - r) * gl;
                if (poly) pw += (pwt - pw) * gl;
                blend = whammy_blend(blend, r);
                if (blend != 0.0f) {
                    const float wet = poly ? ps_step(e->ps_buf, w, &a0, &o0, &o1, (1.0f - r) * (1.0f / pw), pw, xs)
                                           : ps_step(e->ps_buf, w, &a0, &o0, &o1, (1.0f - r) * invW, W, xs);
                    xb[k] = whammy_mix(xb[k], (y[k] + wet * lvl) * strim, blend * mm);
                }
                if (++w >= PX_PS_N) w = 0;
            }
            e->ps_r = r; e->ps_whammy_blend = blend; if (poly) e->ps_pw = pw;
            e->ps_ph[0] = a0; e->ps_off[0][0] = o0; e->ps_off[0][1] = o1;
            continue;
        }
        for (int v = 0; v < e->ps_nv; v++)
            ps_voice_run(e->ps_buf, w0, &e->ps_ph[v], e->ps_off[v], e->ps_inc[v], e->ps_W[v], e->ps_lvl[v], y, n, xs);
        for (int k = 0; k < n; k++) xb[k] = y[k] * strim;
    }
    e->dn = ((n0 - 1) & 1) ? 1e-15f : -1e-15f;
}
/* GATE, COMP */
static __attribute__((noinline)) void gate_run(px_engine *e, int on, float *xb, int n, float strim, const float *sg, const float *hf)
{
    float env = e->gate_env, g = e->gate_g;
    const float thr = e->gate_thr, rel = e->gate_rel;
    const float close = e->gate_close, step = e->gate_open_step;
    int open = e->gate_open;
    if (on && e->suppressor.active)                   /* v98: the mode chosen once for the block */
        for (int k = 0; k < n; k++) xb[k] = (suppressor_sample(e, xb[k], sg[k], hf[k]) + ((k & 1) ? 1e-15f : -1e-15f)) * strim;
    else if (on)
        for (int k = 0; k < n; k++) {
            float x = xb[k];
            g = noise_gate_gain(x, &env, g, &open, thr, close, step, rel);
            x *= g;
            x += (k & 1) ? 1e-15f : -1e-15f;
            xb[k] = x * strim;
        }
    else for (int k = 0; k < n; k++) xb[k] = (xb[k] + ((k & 1) ? 1e-15f : -1e-15f)) * strim;
    e->gate_env = env; e->gate_g = g; e->gate_open = open;
    if (n > 0) e->dn = ((n - 1) & 1) ? 1e-15f : -1e-15f;
}
static __attribute__((noinline)) void comp_run(px_engine *e, int swell, float *xb, int n, float strim)
{
    float env = e->cmp_env;
    const float att = e->cmp_att, rel = e->cmp_rel, make = e->cmp_make;
    if (swell) {
        float slow = e->cmp_slow, sw = e->cmp_sw;
        const float slowk = e->cmp_slowk, thr = e->cmp_thr, rise = e->cmp_rise;
        int lw = e->cmp_lw, closing = e->cmp_closing;
        for (int k = 0; k < n; k++) {
            const float x = xb[k], a = px_abs(x), c = (a > env) ? att : rel;
            env = a + (env - a) * c;
            slow += (env - slow) * slowk;
            sw = swell_gain(sw, &closing, env > 1.5f * slow + thr, rise);
            e->cmp_la[lw] = x;
            lw = (lw + 1) & 127;
            xb[k] = e->cmp_la[lw] * sw * sw * make * strim;
        }
        e->cmp_slow = slow; e->cmp_sw = sw; e->cmp_lw = lw; e->cmp_closing = closing;
    } else {
        const float ck = e->cmp_k, mix = e->cmp_mix;
        for (int k = 0; k < n; k++) {
            float x = xb[k];
            const float a = px_abs(x), c = (a > env) ? att : rel;
            env = a + (env - a) * c;
            const float den = 1.0f + ck * env * 4.0f;    /* v98: >= 1: 1 / den without a division (slow on the pedal) */
            union { float f; uint32_t u; } r0 = { .f = den };
            r0.u = 0x7EF311C7u - r0.u;
            float r = r0.f;
            r *= 2.0f - den * r; r *= 2.0f - den * r; r *= 2.0f - den * r;   /* (three Newton steps: 1e-7) */
            const float y = x * make * r;
            x = x + (y - x) * mix;
            xb[k] = x * strim;
        }
    }
    e->cmp_env = env;
    if (n > 0) e->dn = ((n - 1) & 1) ? 1e-15f : -1e-15f;
}
#endif

static inline float env_wah_center(const px_fxs *s)
{
    /* More travel on quiet picks, with a gradual approach to the
     * upper limit for hotter pickups. */
    const float drive = s->env * s->c;
    return 250.0f + s->d * (drive / (1.0f + drive));
}

/* one sample of the SPECIAL FX family's sound t (an SFX type id) on state s (v99: SPECIAL FX, FILTER's wahs, SYNTH's SQUARE SYNTH; not BITCRUSHER) */
PX_AINL static inline float fx_tick(px_fxs *s, float sr, int ty, float x)
{
    switch (ty) {
    case PX_SFX_AUTOWAH: case PX_SFX_LFOWAH: {
        float t;
        if (ty == PX_SFX_AUTOWAH) {
            float a = px_abs(x);
            s->env += (a - s->env) * (a > s->env ? s->a : s->b);
            t = env_wah_center(s);
        } else {
            s->ph = wrap1(s->ph + s->inc);
            t = s->d + s->c * 0.5f * lfo_sin(s->ph);
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            t = 350.0f + t * t * 1900.0f;
        }
        float f = 2.0f * PI_F * t / sr;
        float hp = x - s->lo - s->qd * s->bp;
        s->bp += f * hp; s->lo += f * s->bp;
        x = s->bp * 1.6f + s->lo * 0.15f;
    } break;
    case PX_SFX_RING: {
        s->ph2 = wrap1(s->ph2 + s->d);
        s->ph = wrap1(s->ph + s->inc * (1.0f + s->c * lfo_sin(s->ph2)));
        float c = sin_hq(s->ph);
        x = x * (1.0f - s->mix) + x * c * s->mix * 1.4f;
    } break;
    case PX_SFX_SLICER: {
        s->ph = wrap1(s->ph + s->inc);
        int step = (int)(s->ph * 16.0f) & 15;
        float tg = ((s->pat >> (15 - step)) & 1) ? 1.0f : 1.0f - s->c;
        s->g += (tg - s->g) * s->a;
        if (s->g < 1e-6f) s->g = 0.0f;
        /* Bound the residual attenuation as live DEPTH approaches zero. */
        const float floor = 1.0f - 2.0f * s->c;
        x *= s->g > floor ? s->g : floor;
    } break;
    case PX_SFX_LOFI: {
        float y = bq_run(&s->f2, bq_run(&s->f1, x));
        /* Tame the wet branch without changing the drive into the clipper. */
        y = px_tanh(y * s->c) * (0.65f / (1.0f + s->c * 0.2f));
        x = x + (y - x) * s->mix;
    } break;
    default: {                                 /* square synth */
        float a = px_abs(x);
        s->env += (a - s->env) * (a > s->env ? s->a : s->b);
        float b = bq_run(&s->f1, x), v;
        {
            const float h = s->env * 0.1f;
            if (s->prev <= 0.0f && b > h) {
                s->prev = 1.0f; s->ff = -s->ff;
            } else if (s->prev > 0.0f && b < -h) s->prev = -1.0f;
            const float sq = s->prev * s->env, sub = s->ff * s->env;
            v = sq + sub * s->d;
        }
        float t = s->env * (2.0f + s->c * 30.0f); if (t > 1.0f) t = 1.0f;
        float f = 2.0f * PI_F * (120.0f + t * t * (300.0f + s->c * 3500.0f)) / sr;
        float hp = v - s->lo - s->qd * s->bp;
        s->bp += f * hp; s->lo += f * s->bp;
        x = x * (1.0f - s->mix) + s->lo * 2.0f * s->mix;
    } break;
    }
    return x;
}

/* OpenPocket Synth: one pass over the chain, block by block (part: PX_PART_ALL only). */
PX_HOT void px_engine_part(px_engine *e, const float *in, float *out, int n, int part)
{
    px_tick(e);                                        /* v38: glides and fades move on, once a block */
    const px_preset_t *p = &e->run;                    /* v38: with the blocks still fading out */
    const float sr = e->sr;
    const int cmp_t = cmp_type(p->type[PX_B_COMP]);
    const int pit_t = px_type_canonical(PX_B_PITCH, p->type[PX_B_PITCH] % PX_PIT_COUNT);
    const int sfx_t = p->type[PX_B_SFX] % PX_SFX_COUNT;
    const int mod_t = p->type[PX_B_MOD] % PX_MOD_COUNT;
    const int bst_t = p->type[PX_B_BST] % PX_BST_COUNT;
    const int drv_t = p->type[PX_B_DRIVE] % PX_DRV_COUNT;
    const int flt_t = p->type[PX_B_FILTER] % PX_FLT_COUNT;
    const int syn_t = p->type[PX_B_SYN];               /* (a retired or unknown type is not run: px_syn_runs) */
    /* the blocks to run, in this preset's order (GATE always: it carries the anti-denormal offset) */
    uint8_t st[PX_NBLK];
    float tr[PX_NBLK];                                 /* each block's level trim */
    int ns = 0;
    const int sfx_gone = px_type_retired(PX_B_SFX, sfx_t);
    for (int i = 0; i < PX_NBLK; i++) {
        int b = e->ord[i];
        if (b != PX_B_GATE && !p->on[b]) continue;
        if (b == PX_B_SYN && !px_syn_runs(syn_t)) continue;   /* Synth2: a retired SYNTH type is bypassed (docs/research/synth2/SYNTH2-PLAN.md) */
        if (b == PX_B_PITCH && pit_t == PX_PIT_DROP) continue;
        if (b == PX_B_SFX && sfx_gone) continue;   /* APPLAUSE was removed, and v75 moved three pedals to BST: a stored one is bypassed, its settings kept */
        tr[ns] = e->btr[b];
        if (b == PX_B_MOD && e->mod_mix < 0.5f &&
            (mod_t == PX_MOD_CHORUS || mod_t == PX_MOD_DIMENSION ||
             mod_t == PX_MOD_FLANGER || mod_t == PX_MOD_UNIVIBE))
            tr[ns] = 1.0f + 2.0f * e->mod_mix * (tr[ns] - 1.0f);
        /* Parallel compressors reach their calibrated trim at the stock MIX 50. */
        if (b == PX_B_COMP && (cmp_t == PX_CMP_STUDIO || cmp_t == PX_CMP_OPTO) && e->cmp_mix < 0.5f)
            tr[ns] = 1.0f + 2.0f * e->cmp_mix * (tr[ns] - 1.0f);
        if (b == PX_B_PITCH && pit_t == PX_PIT_WHAMMY && e->ps_lvl[0] < 0.5f)
            tr[ns] = 1.0f + 2.0f * e->ps_lvl[0] * (tr[ns] - 1.0f);
        if (b == PX_B_PITCH && pit_t == PX_PIT_HARMONY && e->ps_lvl[0] < 0.55f)
            tr[ns] = 1.0f + (e->ps_lvl[0] / 0.55f) * (tr[ns] - 1.0f);
        if (b == PX_B_PITCH && pit_t == PX_PIT_DETUNE && e->ps_lvl[0] < 0.30f)
            tr[ns] = 1.0f + (e->ps_lvl[0] / 0.30f) * (tr[ns] - 1.0f);
        if (b == PX_B_SFX) {
            const float wet = sfx_t == PX_SFX_SLICER ? e->sfx.c
                : (sfx_t == PX_SFX_RING || sfx_t == PX_SFX_CRUSH) ? e->sfx.mix : 1.0f;
            if (wet < 0.5f) tr[ns] = 1.0f + 2.0f * wet * (tr[ns] - 1.0f);
        }
        if (b == PX_B_SYN && syn_t == PX_SYN_SQUARE && e->sqs.mix < 0.5f)
            tr[ns] = 1.0f + 2.0f * e->sqs.mix * (tr[ns] - 1.0f);
        st[ns++] = (uint8_t)b;
    }
    const float pg = e->patch_g;
    (void)part;
    {
    /* v37: block by block over the n samples (each block's state stays in registers through its loop; the order of
     * each sample's operations is unchanged, so the output is the same as sample by sample) */
    float xb[PX_MAX_BLOCK], sg[PX_MAX_BLOCK], hf[PX_MAX_BLOCK];
    for (int k = 0; k < n; k++) {
        e->dn = (k & 1) ? 1e-15f : -1e-15f;            /* anti-denormal (-300 dB): digital silence never decays */
        float x = in[k] + e->dn;
        { float y = x - e->dc_x1 + 0.9995f * e->dc_y1; e->dc_x1 = x; e->dc_y1 = y; x = y; }
        xb[k] = x;
    }
    if (e->g_hp_on) bq_block(&e->g_hp, xb, n);         /* v75: the global input high-pass */
    hum_input(e, xb, n);
    if (e->suppressor.active && p->on[PX_B_GATE]) for (int k = 0; k < n; ++k) suppressor_detect(e, xb[k], &sg[k], &hf[k]);
    if (p->valve_on || e->triode.mix > 0.0f) triode_block(e, xb, n);
    for (int s = 0; s < ns; s++) {
        const int sblk = st[s];
        const float strim = tr[s];
        /* v38: a block fading in or out: its output mixed with its input, the mix ramped over the block */
        const uint32_t pt0 = px_clock ? px_clock() : 0u;   /* v38: each block's time (px_clock: the firmware's) */
        const float fa = e->bfa[sblk], fz = e->bf[sblk];
        const int fading = p->on[sblk] && (fa < 1.0f || fz < 1.0f);   /* (GATE runs off too: not a fade) */
        float dryb[PX_MAX_BLOCK];
        if (fading) for (int k = 0; k < n; k++) dryb[k] = xb[k];
        /* v40.4: the blocks that run over the block pass by pass (above); the others sample by sample, below */
        if (sblk == PX_B_SYN && (syn_t == PX_SYN_ORGAN || syn_t == PX_SYN_HAMMOND)) { organ_run(e, xb, n, strim); goto faded; }
        if (sblk == PX_B_SYN && px_syn_bs(syn_t)) { bs_run(e, syn_t, xb, n, strim); goto faded; }
        if (sblk == PX_B_DRIVE && drv_t == PX_DRV_OCTFUZZ) {   /* v99 (was SYNTH): the octaves on its own bank, the Fuzz Face clipper, tone, level */
            for (int k = 0; k < n; ++k) {
                const float x = xb[k];
                xb[k] = x + erb_octaves(e, &e->ofz.erb, x, e->ofz.lvl[0], e->ofz.lvl[1], ERB_FULL);
            }
            drive_buffer(&e->ofz.fuzz, e->ofz.os, xb, n, PX_OVERSAMPLE);
            for (int k = 0; k < n; ++k) {
                const float x = xb[k];
                e->ofz.lp += e->ofz.lpk * (x - e->ofz.lp);
                xb[k] = (x + e->ofz.tone * (x - e->ofz.lp)) * e->ofz.out * strim;
            }
            goto faded;
        }
#if PX_RUNS
        if (sblk == PX_B_PITCH && p->on[PX_B_PITCH] && pit_t != PX_PIT_OCTAVER) {
            pitch_run(e, pit_t, xb, n, strim);
            goto faded;
        }
        if (sblk == PX_B_GATE) { gate_run(e, p->on[PX_B_GATE], xb, n, strim, sg, hf); goto faded; }
        if (sblk == PX_B_COMP && p->on[PX_B_COMP]) { comp_run(e, cmp_t == PX_CMP_SWELL, xb, n, strim); goto faded; }
        if (sblk == PX_B_EQ && p->on[PX_B_EQ]) {       /* its filters one after the other over the block, as the cabinet's */
            int at = 0;
            while (at < n && e->eq_left > 0) {
                if (!e->eq_wait) eq_advance(e);
                const int count = e->eq_wait < n - at ? e->eq_wait : n - at;
                bq_chain(e->eq, e->eq_n, xb + at, count);
                at += count;
                e->eq_wait -= count;
            }
            if (at < n) bq_chain(e->eq, e->eq_n, xb + at, n - at);
            for (int k = 0; k < n; k++) xb[k] *= strim;
            goto faded;
        }
#endif
        for (int k = 0; k < n; k++) {
        e->dn = (k & 1) ? 1e-15f : -1e-15f;
        float x = xb[k];
        switch (sblk) {
#if !PX_RUNS                                           /* (with the runs: gate_run, comp_run) */
        case PX_B_GATE:
            /* ---- gate ---- */
            if (p->on[PX_B_GATE] && e->suppressor.active) x = suppressor_sample(e, x, sg[k], hf[k]);
            else if (p->on[PX_B_GATE]) {
                e->gate_g = noise_gate_gain(x, &e->gate_env, e->gate_g, &e->gate_open,
                    e->gate_thr, e->gate_close, e->gate_open_step, e->gate_rel);
                x *= e->gate_g;
            }
            x += e->dn;
        break;
        case PX_B_COMP:
            /* ---- compressor ---- */
            if (p->on[PX_B_COMP]) {
                float a = px_abs(x);
                float c = (a > e->cmp_env) ? e->cmp_att : e->cmp_rel;
                e->cmp_env = a + (e->cmp_env - a) * c;
                if (cmp_t == PX_CMP_SWELL) {
                    e->cmp_slow += (e->cmp_env - e->cmp_slow) * e->cmp_slowk;
                    e->cmp_sw = swell_gain(e->cmp_sw, &e->cmp_closing,
                        e->cmp_env > 1.5f * e->cmp_slow + e->cmp_thr, e->cmp_rise);
                    /* v36: the gain acts 2.9 ms late (look-ahead): the attack is caught before it is heard */
                    e->cmp_la[e->cmp_lw] = x;
                    e->cmp_lw = (e->cmp_lw + 1) & 127;
                    x = e->cmp_la[e->cmp_lw] * e->cmp_sw * e->cmp_sw * e->cmp_make;
                } else {
                    float y = x * e->cmp_make / (1.0f + e->cmp_k * e->cmp_env * 4.0f);
                    x = x + (y - x) * e->cmp_mix;
                }
            }
        break;
#endif
        case PX_B_PITCH:
            /* ---- pitch ---- */
            if (p->on[PX_B_PITCH]) {
                if (pit_t == PX_PIT_OCTAVER) {
                    float b = bq_run(&e->oct_lp2, bq_run(&e->oct_lp, x));
                    float a = px_abs(b);
                    e->oct_env = a + (e->oct_env - a) * 0.995f;
                    if (e->oct_prev <= 0.0f && b > 0.0f && e->oct_env > 0.002f) {
                        e->oct_ff = -e->oct_ff;
                        if (e->oct_ff > 0.0f) e->oct_ff2 = -e->oct_ff2;
                    }
                    e->oct_prev = b;
                    float s1 = bq_run(&e->oct_sublp, e->oct_ff * e->oct_env);
                    float s2 = bq_run(&e->oct_sublp2, e->oct_ff2 * e->oct_env);
                    float u = px_abs(bq_run(&e->oct_bp, x));
                    u = bq_run(&e->oct_uphp, u);
                    x = x * e->oct_dry + s1 * e->oct_s1 + s2 * e->oct_s2 + u * e->oct_up;
                } else {
#if !PX_RUNS                                           /* (with the runs: pitch_run) */
                    if (pit_t == PX_PIT_LOWEST_HQ) {
                        x = lowest_pitch_run(e, x);
                        break;
                    }
                    if (pit_t == PX_PIT_POLYOCT_HQ || pit_t == PX_PIT_POG_HQ || pit_t == PX_PIT_POLY2_HQ) {
                        x = x * e->ps_dry + erb_octaves(e, &e->erb_pitch, x, e->ps_lvl[1], e->ps_lvl[0], e->erb_pitch_range);
                        break;
                    }
#ifdef PX_DROPTUNE
                    if (pit_t == PX_PIT_DROPTUNE
#ifdef PX_PROPITCH
                        || pit_t == PX_PIT_PROPITCH || pit_t == PX_PIT_WHAMMY
#endif
                        ) {   /* WP10 (the Bluetooth image's sample path; the runs: pitch_run) */
                        e->ps_r += (e->ps_rt - e->ps_r) * e->ps_glide; td_set_ratio(&e->dt, e->ps_r);
#ifdef PX_PROPITCH
                        if (pit_t == PX_PIT_WHAMMY) {
                            const float r1 = e->ps_r > 2.0f ? 2.0f : e->ps_r; td_set_ratio(&e->dt, r1); td_set_ratio(&e->dt2, e->ps_r / r1);
                            const float wet = td_sample(&e->dt2, td_sample(&e->dt, x)), blend = whammy_blend(e->ps_whammy_blend, e->ps_r); e->ps_whammy_blend = blend;
                            x = whammy_mix(x, ((1.0f - e->psh.mix) * x + e->psh.mix * wet) * strim, blend);
                            xb[k] = x; continue;           /* (strim is applied: not again after the switch) */
                        }
#endif
                        x = (x + (td_sample(&e->dt, x) - x) * e->psh.mix) * strim;
                        xb[k] = x; continue;
                    }
#endif
                    e->ps_buf[e->ps_w] = x;
                    if (pit_t == PX_PIT_WHAMMY || pit_t == PX_PIT_POLYSHIFT) {   /* (POLY SHIFTER: MIX scales the feather) */
                        const float mm = pit_t == PX_PIT_POLYSHIFT ? e->psh.mix : 1.0f;
                        e->ps_r += (e->ps_rt - e->ps_r) * e->ps_glide;
                        if (pit_t == PX_PIT_POLYSHIFT) e->ps_pw += (e->ps_pwt - e->ps_pw) * e->ps_glide;
                        const float blend = whammy_blend(e->ps_whammy_blend, e->ps_r);
                        e->ps_whammy_blend = blend;
                        if (blend != 0.0f) {
                            const int poly = pit_t == PX_PIT_POLYSHIFT;
                            const float inc = poly ? (1.0f - e->ps_r) * (1.0f / e->ps_pw) : (1.0f - e->ps_r) * e->ps_invW;
                            const float wet = ps_voice_al(e->ps_buf, e->ps_w, &e->ps_ph[0], e->ps_off[0], inc, poly ? e->ps_pw : e->ps_W[0]);
                            x = whammy_mix(x, (x * e->ps_dry + wet * e->ps_lvl[0]) * strim, blend * mm);
                        }
                        if (++e->ps_w >= PX_PS_N) e->ps_w = 0;
                        xb[k] = x;
                        continue;
                    }
                    float y = x * e->ps_dry;
                    for (int v = 0; v < e->ps_nv; v++)
                        y += ps_voice_al(e->ps_buf, e->ps_w, &e->ps_ph[v], e->ps_off[v], e->ps_inc[v], e->ps_W[v]) * e->ps_lvl[v];
                    if (++e->ps_w >= PX_PS_N) e->ps_w = 0;
                    x = y;
#endif
                }
            }
        break;
        case PX_B_SFX:
            /* ---- special fx ---- */
            if (p->on[PX_B_SFX]) {
                if (sfx_t == PX_SFX_CRUSH) {
                    if (++e->crush_n >= e->crush_k) {
                        float v = x * e->crush_q;
                        e->crush_v = (float)(int)(v + (v >= 0.0f ? 0.5f : -0.5f)) / e->crush_q;
                        e->crush_n = 0;
                    }
                    x = x + (e->crush_v - x) * e->sfx.mix;
                } else if (sfx_t == PX_SFX_ACSIM) x = as_tick(&e->as, x);
                else x = fx_tick(&e->sfx, sr, sfx_t, x);
            }
        break;
        case PX_B_FILTER:                              /* v99 */
            if (flt_t == PX_FLT_VOXWAH) x = pxp_vw_tick(&e->vw, x);
            else x = fx_tick(&e->flt, sr, flt_t == PX_FLT_ENVWAH ? PX_SFX_AUTOWAH : PX_SFX_LFOWAH, x);
        break;
        case PX_B_DRIVE:                               /* v99 (POLY OCT FUZZ: over the block, above) */
            x = drv_t == PX_DRV_ACOUSTIC ? ad_tick(&e->ad, x) : pxp_ff_tick(&e->ff, x);
        break;
        case PX_B_SYN:                                 /* v99: SQUARE SYNTH (the other types: over the block, above) */
            x = fx_tick(&e->sqs, sr, PX_SFX_SYNTH, x);
        break;
        case PX_B_BST:
            x = bst_tick(e, bst_t, x);
        break;
        case PX_B_EQ:
            /* ---- eq ---- */
            if (p->on[PX_B_EQ]) {
                if (e->eq_left > 0) {
                    if (!e->eq_wait) eq_advance(e);
                    e->eq_wait--;
                }
                for (int c = 0; c < e->eq_n; c++) x = bq_run(&e->eq[c], x);
            }
        break;
        case PX_B_MOD:
            /* ---- modulation ---- */
            if (p->on[PX_B_MOD]) {
                e->mod_ph = wrap1(e->mod_ph + e->mod_inc);
                float l = lfo_sin(e->mod_ph);
                switch (mod_t) {
                case PX_MOD_CHORUS: case PX_MOD_DIMENSION: {
                    float tri = lfo_tri(e->mod_ph), wet;
                    e->mod_buf[e->mod_w] = rg_q(x);
                    if (mod_t == PX_MOD_CHORUS) wet = mod_tap(e, e->mod_base + e->mod_sweep * (0.5f + 0.5f * tri));
                    else wet = 0.5f * (mod_tap(e, e->mod_base + e->mod_sweep * tri) + mod_tap(e, e->mod_base - e->mod_sweep * tri));
                    wet = bq_run(&e->mod_lp, wet);
                    if (++e->mod_w >= 2048) e->mod_w = 0;
                    x = x * (1.0f - 0.5f * e->mod_mix) + wet * 0.5f * e->mod_mix;
                } break;
                case PX_MOD_FLANGER: case PX_MOD_VIBRATO: {
                    float d = e->mod_base + e->mod_sweep * (0.5f + 0.5f * (mod_t == PX_MOD_FLANGER ? lfo_tri(e->mod_ph) : l));
                    float wet = mod_tap(e, d);
                    e->mod_buf[e->mod_w] = rg_q(x + wet * e->mod_fb);
                    if (++e->mod_w >= 2048) e->mod_w = 0;
                    x = (mod_t == PX_MOD_VIBRATO) ? wet : x * (1.0f - 0.5f * e->mod_mix) + wet * 0.5f * e->mod_mix;
                } break;
                case PX_MOD_PHASE90: {
                    /* The reference drive rises over 65% of the cycle. DEPTH 50 is ±0.15 V. */
                    const float phase = e->mod_ph;
                    const float ramp = phase < 0.65f ? phase * (2.0f / 0.65f) - 1.0f
                                                     : (1.0f - phase) * (2.0f / 0.35f) - 1.0f;
                    const float overdrive = e->mod_base + e->mod_sweep * ramp;
                    const float in_step = (x - e->ph_in_z) * e->ph_in_k;
                    const float in_low = e->ph_in_z + in_step;
                    e->ph_in_z = in_low + in_step;
                    /* Reference voltage scale: one engine unit corresponds to one volt. */
                    const float dry = x - in_low;
                    float s = dry;
                    for (int i = 0; i < 4; i++) {
                        float conductance = e->ph_lo;
                        if (overdrive > 0.0f) {
                            const float vds = e->ph_vds[i];
                            const float slope = vds <= overdrive ? overdrive - 0.5f * vds
                                : 0.5f * overdrive * overdrive * (1.0f + 0.004f * vds) / vds;
                            conductance += e->ph_hi * slope;
                        }
                        const float step = (s - e->ph_z[i]) * (conductance / (1.0f + conductance));
                        const float low = e->ph_z[i] + step;
                        e->ph_z[i] = low + step;
                        e->ph_vds[i] = s - low;
                        s -= 2.0f * low;
                    }
                    const float mix = 0.5f * (dry + s);
                    const float out_step = (mix - e->ph_out_z) * e->ph_out_k;
                    const float out_low = e->ph_out_z + out_step;
                    e->ph_out_z = out_low + out_step;
                    x = mix - out_low;
                } break;
                case PX_MOD_STONE: {
                    float u = 0.5f + 0.5f * l;
                    float fc = e->ph_lo + (e->ph_hi - e->ph_lo) * u * u;
                    float w = PI_F * fc / sr, a = (1.0f - w) / (1.0f + w);
                    float s = x + e->ph_fb * e->mod_fb;
                    for (int i = 0; i < 4; i++) { float y = -a * s + e->ph_z[i]; e->ph_z[i] = s + a * y; s = y; }
                    e->ph_fb = s;
                    x = 0.5f * (x + s);
                } break;
                case PX_MOD_UNIVIBE: {
                    float tg = 0.5f + 0.5f * l;
                    e->uv_lamp += (tg - e->uv_lamp) * (tg > e->uv_lamp ? e->uv_up : e->uv_dn);
                    float fc0 = 60.0f + e->uv_lamp * e->mod_depth * 1200.0f, s = x;
                    for (int i = 0; i < 4; i++) {
                        float fc = fc0 * e->uv_k[i]; if (fc > sr * 0.45f) fc = sr * 0.45f;
                        float w = PI_F * fc / sr, a = (1.0f - w) / (1.0f + w);
                        float y = -a * s + e->ph_z[i]; e->ph_z[i] = s + a * y; s = y;
                    }
                    x = x * (1.0f - e->mod_mix) + s * e->mod_mix;
                } break;
                case PX_MOD_OPTOTREM: {
                    float tg = 1.0f - e->mod_depth * (0.5f + 0.5f * l);
                    e->trem_g += (tg - e->trem_g) * (tg < e->trem_g ? e->trem_att : e->trem_rel);
                    x *= e->trem_g;
                } break;
                case PX_MOD_BIASTREM: {
                    /* Round the peaks at high SHAPE while keeping a continuous gain. */
                    float sh = l + 0.5f * e->mod_shape * l * (1.0f - l * l);
                    float g = 1.0f - e->mod_depth * (0.5f + 0.5f * sh);
                    /* Less available swing as bias approaches cutoff. Keep the
                     * same small-signal gain while varying the saturation knee. */
                    float swing = 0.72f + 0.28f * g;
                    x = px_tanh(x * (g / swing) * 1.2f) * (0.85f * swing);
                } break;
                case PX_MOD_HARMTREM: {
                    float lo = bq_run(&e->mod_lp, x), hi = x - lo;
                    float m = 0.5f + 0.5f * l;
                    x = lo * (1.0f - e->mod_depth * m) + hi * (1.0f - e->mod_depth * (1.0f - m));
                    x *= 1.0f + 0.5f * e->mod_depth;
                } break;
                case PX_MOD_ROTARY: {
                    e->rot_hs += (e->rot_ht - e->rot_hs) * e->rot_hk;
                    e->rot_ds += (e->rot_dt - e->rot_ds) * e->rot_dk;
                    e->rot_h = wrap1(e->rot_h + e->rot_hs / sr);
                    e->rot_d = wrap1(e->rot_d + e->rot_ds / sr);
                    float lo = bq_run(&e->mod_lp, x), hi = x - lo;
                    e->mod_buf[e->mod_w] = rg_q(hi);
                    float hs = lfo_sin(e->rot_h);
                    float horn = mod_tap(e, (0.001f + 0.00044f * e->mod_depth * hs) * sr);
                    if (++e->mod_w >= 2048) e->mod_w = 0;
                    float hc = lfo_sin(wrap1(e->rot_h + 0.25f));
                    horn *= 1.0f - 0.35f * e->mod_depth * (0.5f + 0.5f * hc);
                    lo *= 1.0f - 0.25f * e->mod_depth * (0.5f + 0.5f * lfo_sin(e->rot_d));
                    x = lo * (1.5f - e->rot_bal) + horn * (0.5f + e->rot_bal);
                } break;
                default: break;
                }
            }
        break;
        default: break;
        }
        xb[k] = x * strim;
        }
    faded:
        if (fading) {
            const float dg = (fz - fa) / (float)n;
            float g = fa;
            for (int k = 0; k < n; k++) { g += dg; xb[k] = dryb[k] + (xb[k] - dryb[k]) * g; }
        }
        if (px_clock) { const uint32_t d = px_clock() - pt0; e->pf[sblk] += d; e->pfs[sblk] += ((float)d - e->pfs[sblk]) * 0.0625f; }
    }
    if (e->g_eq_n) bq_chain(e->g_eq, e->g_eq_n, xb, n);   /* v75: the global output EQ */
    for (int k = 0; k < n; k++) {
        float x = xb[k];
        { float y = x - e->odc_x1 + 0.9990f * e->odc_y1; e->odc_x1 = x; e->odc_y1 = y; x = y; }
        x *= pg;
        if (e->g_lim_c > 0.0f) {                       /* v75: the global limiter: the gain falls to the ceiling at once (a third of the way a sample) and comes back over ~2 ms */
            const float a = px_abs(x), tg = a > e->g_lim_c ? e->g_lim_c / a : 1.0f;
            e->g_lim_g += (tg - e->g_lim_g) * (tg < e->g_lim_g ? 0.35f : 0.0004f);
            x *= e->g_lim_g;
        }
        {   /* v36: soft limiter instead of a hard clip: transparent up to 0.8, then rounds off smoothly to 1.2 */
            float a = px_abs(x);
            if (a > 0.8f) { float y = 0.8f + 0.4f * px_tanh((a - 0.8f) * 2.5f); x = x > 0.0f ? y : -y; }
        }
        out[k] = x;
    }
    }
}
void px_engine_process(px_engine *e, const float *in, float *out, int n) { px_engine_part(e, in, out, n, PX_PART_ALL); }
#if PX_WP4_ERB
/* WP4 design B: does this block's chain have a bank the two cores can share (POLY OCTAVE 2 / POLYOCT HQ, playing, no ineligible voice)? The firmware then runs the engine on CPU0 */
int px_engine_wp4_wants(const px_engine *e)
{
    const px_preset_t *p = &e->run;
    if (!p->on[PX_B_PITCH] || px_type_canonical(PX_B_PITCH, p->type[PX_B_PITCH] % PX_PIT_COUNT) != PX_PIT_POLYOCT_HQ) return 0;
    return erb_l_eligible(e, &e->erb_pitch, e->ps_lvl[1], e->ps_lvl[0]);
}
#endif

#if OP_C2PROBE
/* WP4 contention probe (firmware/px_c2probe.h, docs/research/WP4-PROBE.md): two workloads that run the production kernels on PRIVATE
 * state and private scratch, so CPU0 can load the memory system and the shared code cache while CPU1 runs the real job, without
 * touching one word the job owns. The ERB bank's tables (erb_band, erb_oband ...) are read only once erb_prepare has run; the
 * probe runs it at boot, from px_c2p_init, with the same rate the engine's own call would use (it returns at once afterwards:
 * erb_rate). A guard of known words stands each side of every private block; px_c2p_guard_ok checks them. */
#define C2P_GUARD_W 0xC2C2C2C2u
static struct { uint32_t g0[8]; px_erb_octave st; uint32_t g1[8]; } c2p_E PX_POOL_TAIL(c2p_E);
static struct { uint32_t g0[8]; px_drive_state d; px_hb hb[4]; float in[PX_MAX_BLOCK]; float x[PX_MAX_BLOCK]; uint32_t g1[8]; } c2p_D PX_POOL_TAIL(c2p_D);
static struct { uint32_t g0[8]; float u[PX_OVERSAMPLE * PX_MAX_BLOCK], t[PX_OVERSAMPLE * PX_MAX_BLOCK], m[2 * PX_MAX_BLOCK], d[4 * PX_MAX_BLOCK]; uint32_t g1[8]; } c2p_S PX_LO(c2p_S);
static float c2p_in[PX_MAX_BLOCK];
static uint32_t c2p_at;
static void c2p_fill(uint32_t *g) { for (int i = 0; i < 8; i++) g[i] = C2P_GUARD_W; }
static int c2p_chk(const uint32_t *g) { for (int i = 0; i < 8; i++) if (g[i] != C2P_GUARD_W) return 0; return 1; }
void px_c2p_init(px_engine *e)
{
    erb_prepare(e);
    memset(&c2p_E, 0, sizeof c2p_E); memset(&c2p_D, 0, sizeof c2p_D); memset(&c2p_S, 0, sizeof c2p_S);
    c2p_fill(c2p_E.g0); c2p_fill(c2p_E.g1); c2p_fill(c2p_D.g0); c2p_fill(c2p_D.g1); c2p_fill(c2p_S.g0); c2p_fill(c2p_S.g1);
    fuzz_setup(&c2p_D.d, e->sr, PX_OVERSAMPLE, 0.7f);
    uint32_t r = 88172645u;                            /* a fixed noise, about -20 dBFS */
    for (int i = 0; i < PX_MAX_BLOCK; i++) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; c2p_in[i] = (float)(int32_t)r * (0.1f / 2147483648.0f); c2p_D.in[i] = c2p_in[i]; }
}
int px_c2p_guard_ok(void)
{
    return c2p_chk(c2p_E.g0) && c2p_chk(c2p_E.g1) && c2p_chk(c2p_D.g0) && c2p_chk(c2p_D.g1) && c2p_chk(c2p_S.g0) && c2p_chk(c2p_S.g1);
}
/* W0: Poly Fuzz's bank, as the engine runs it (erb_octaves on a state that is not erb_pitch: the same code and the same path as
 * the OCTFUZZ block's, the steadied +1 aside). e is only an address here: a state other than e->erb_pitch never reads it. */
void px_c2p_erb_chunk(const px_engine *e)
{
    float acc = 0.0f;
    uint32_t at = c2p_at;
    for (int k = 0; k < 4; ++k) {
        const float x = c2p_in[(at + (uint32_t)k) & (PX_MAX_BLOCK - 1)];
        acc += x + erb_octaves(e, &c2p_E.st, x, 0.5f, 0.5f, ERB_FULL);
    }
    c2p_at = (at + 4u) & (PX_MAX_BLOCK - 1);
    c2p_D.x[0] = acc * 0.0f;                           /* (so acc is used; the same word each time, in c2p_D) */
}
/* W1: the Fuzz Face clipper over 8 samples, oversampled, as drive_buffer does it but on private filters and scratch (drive_buffer
 * itself uses the file's px_os_* buffers, which the job's DRIVE block owns). */
void px_c2p_drive_chunk(void)
{
    float *const s = c2p_D.x;
    const uint32_t at = c2p_at;
    for (int i = 0; i < 8; i++) s[i] = drive_pre(&c2p_D.d, c2p_D.in[(at + (uint32_t)i) & (PX_MAX_BLOCK - 1)]);
    os_up(c2p_D.hb, s, c2p_S.u, 8, PX_OVERSAMPLE, c2p_S.m, c2p_S.d);
    drive_block(&c2p_D.d, c2p_S.u, PX_OVERSAMPLE * 8, PX_OVERSAMPLE, c2p_S.t, c2p_S.d);
    os_down(c2p_D.hb, c2p_S.u, s, 8, PX_OVERSAMPLE, c2p_S.m, c2p_S.d);
    c2p_at = (at + 8u) & (PX_MAX_BLOCK - 1);
}
#endif
