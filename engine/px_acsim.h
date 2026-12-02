/* OpenPocket — guitar sound engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * px_acsim.h — v101 SFX ACOUSTIC SIM: a magnetic-pickup electric guitar as a miked steel-string acoustic (docs/ACOUSTIC_SIM.md).
 * Included by px_dsp.c after its filter helpers. Polyphonic, no pitch tracking, no added latency:
 *
 *   1 PICKUP   a regularised inverse of a single coil's electrical resonance: a cut at the resonance, a top shelf capped at +6 dB
 *              (never the deep position nulls). Take 6: fixed to the single coil (the owner's guitar), the selector became BLEND.
 *              Take 7: a magnetic pickup is far darker than a piezo, and the body below is a piezo-to-mic fit, so the stage now
 *              lifts the presence (+12 dB at 2.2 kHz, Q 1.2) and the top (+9 dB shelf at 5 kHz) and no longer cuts the resonance:
 *              the owner's MIC 100 was 8 .. 10 dB short at 1.2 .. 5 kHz against a miked recording of their model and read as a piezo.
 *              (Takes 2 .. 5 had a treble exciter here, a waveshaper on the 2.2 .. 6 kHz band; it was the stage's only distortion
 *              and was heard as clipping on chords, so it went once the fitted air shelf supplied the top.)
 *   2 COND     the body's low cut (2nd order), 12 kHz low-pass
 *   3 ATTACK   four bands (250, 1200, 3500 Hz); in each, the attack is how fast the band's level rises (its log2 over the same
 *              smoothed by 6 ms: the beats between a chord's partials in one band do not reach that, a pick does), raised by up to
 *              TOP x 6 dB in the upper bands (none below 250 Hz); a level floor keeps hiss and fret noise out of it
 *   4 DECAY    the Rau et al. bridge-admittance damping as a multiband approximation: g_b(t) = exp(-t (1/tau_a - 1/tau_e)), t the time
 *              since the band was last excited. No notes are found: each band keeps its damping so far (dl, log2) and a peak level
 *              falling at the electric rate; a new note that tops that peak by r (log2) scales dl by 2^-r (a pick out of silence
 *              all the way, a note half as loud as the ringing half way), so strumming never resets the whole decay at once and
 *              continuous playing never sinks; capped at -18 dB. (Reading t off the band's own level was tried first:
 *              the soft band split lets the strong lower partials set the upper bands' level, and the decay then did not show.)
 *   5 BODY     4 modal resonators (r = exp(-pi f0 / (Q fs)), a1 = -2 r cos w0, a2 = r^2) and the body's short tail, both in
 *              parallel with the radiation EQ (a box scoop, presence, air); BODY sets both, TOP also tilts presence and air. The tail
 *              stands in for the measured FIR the spec wanted (none exists for us): 4 delay lines of 2..5.5 ms mixed by a Hadamard
 *              matrix, each damped above 3.5 kHz, decaying in 70..110 ms by model; the wood's dense ring-out, not a room
 *   6 BLEND    PIEZO .. MIC: the bridge's signal (stages 1 .. 4, no body: what a saddle piezo hears) against the miked body, the
 *              piezo side level-matched to the mic side per model
 *
 * DREAD's body is fitted to the owner's own Yamaha (piezo-to-microphone IRs, see AS_BODY); ORCH and JUMBO are
 * scaled from it. The decays are still estimates from typical acoustic values. The pickup profiles start from
 * SoundShed's fitted single coil resonance (3.2..3.6 kHz Q 1.2..1.3).
 */

typedef struct { float f, q, db; } as_pk;
typedef struct { as_pk res; float shelf_f, shelf_db; as_pk lowmid; float trim_db; } as_pickup;
static const as_pickup AS_PICKUP = {{3400.0f, 1.3f, 0.0f}, 5000.0f, 9.0f, {2200.0f, 1.2f, 12.0f}, 0.0f};   /* take 7: the single coil, made as bright as a piezo (see the header) */
typedef struct {
    float mf[PX_AS_NM], mq[PX_AS_NM], mg[PX_AS_NM];    /* the modes: Hz, Q, share of the signal */
    as_pk scoop, pres; float air_f, air_db;              /* radiation EQ */
    float tau_a[PX_AS_NB];                               /* target decay time constants (s), per band */
    float tail_scale, tail_t60, tail_mix;                /* the tail: line lengths x this, its decay (s), its level at BODY 50 */
    float hp_f;                                          /* the low cut (2nd order): below the air mode the body radiates little */
    float pz_db;                                         /* BLEND: the piezo side's level against the mic side (measured, level_audit) */
} as_body;
static const as_body AS_BODY[3] = {
    /* v101 take 5: DREAD is fitted (low cut, 4 modes, scoop, presence, air shelf; 1.4 dB rms over 70 Hz .. 12 kHz) to the mean of three
     * piezo-to-microphone IRs the owner made of their own Yamaha (Vic's IR generator and two cuki variants; 1.8 dB rms apart). A demo of the
     * same model, piezo and microphone recorded together, agreed on the body (+12 .. +21 dB over 1 kHz at 200 .. 250 Hz) but not on the room's
     * low cut or the air. Takes 1 .. 3 had barely 2 dB of body. ORCH and JUMBO are the fit scaled (x 1.12 and x 0.9 in frequency, the air mode
     * smaller and larger): voicings, not measurements. A piezo-to-microphone IR is not a magnetic pickup's transfer (ACOUSTIC_SIM.md 7): it
     * is used for the body only, after the pickup stage. */
    {{128.5f, 228.0f, 519.0f, 597.0f}, {8.6f, 4.2f, 13.7f, 8.8f}, {0.99f, 6.45f, 0.33f, 0.60f},          /* DREADNOUGHT: measured */
     {564.0f, 4.0f, -10.1f}, {2744.0f, 4.0f, -3.5f}, 8474.0f, 12.7f, {1.5f, 1.0f, 0.45f, 0.22f}, 1.0f, 0.09f, 0.12f, 104.0f, 3.7f},
    {{144.0f, 255.0f, 581.0f, 669.0f}, {8.2f, 4.2f, 13.7f, 8.8f}, {0.80f, 5.80f, 0.36f, 0.66f},          /* ORCHESTRA: smaller, tighter bass, forward mids */
     {632.0f, 4.0f, -9.0f}, {3000.0f, 4.0f, -2.5f}, 8474.0f, 12.7f, {1.2f, 0.9f, 0.45f, 0.25f}, 0.88f, 0.07f, 0.11f, 115.0f, 4.3f},
    {{116.0f, 205.0f, 467.0f, 537.0f}, {9.0f, 4.2f, 13.7f, 8.8f}, {1.25f, 7.00f, 0.30f, 0.55f},          /* JUMBO: bigger, deeper air mode, longer bloom */
     {508.0f, 4.0f, -10.5f}, {2500.0f, 4.0f, -4.0f}, 8474.0f, 12.7f, {1.8f, 1.1f, 0.55f, 0.3f}, 1.15f, 0.11f, 0.13f, 94.0f, 3.7f},
};
static const float AS_TAU_E[PX_AS_NB] = {2.5f, 1.8f, 0.9f, 0.5f};   /* an electric guitar's decay time constants per band (s), an estimate */
static const float AS_XO[3] = {3500.0f, 1200.0f, 250.0f};   /* the split, from the top: each band a high-pass of what is left, the rest goes on down */
static const float AS_TAIL_N[PX_AS_TN] = {83.0f, 131.0f, 179.0f, 241.0f};   /* the tail's base line lengths (samples at 44.1 kHz, primes, spread so the combs do not line up) */
static const float AS_ATK_W[PX_AS_NB] = {0.0f, 0.35f, 1.0f, 0.8f};  /* the attack's share per band (not the lows: no thump) */

#ifndef AS_REWIND
#define AS_REWIND 1.0f                                  /* how hard a new note's rise winds the decay back */
#endif
#ifndef AS_PKF
#define AS_PKF 0.35f                                    /* the peak falls at this fraction of an electric note's rate */
#endif
#ifndef AS_CAPK
#define AS_CAPK 2.5f                                    /* how much more damping than an exact decay the fall from the peak allows */
#endif
static inline int as_pick3(float v) { return v < 0.335f ? 0 : v < 0.665f ? 1 : 2; }   /* a 0..1 setting as one of three (as the RANGEMASTER's PICKUP) */

/* log2 and 2^x, cheap (no division, no libm): a few hundredths of a dB, plenty for the envelopes */
static inline float as_log2(float x)
{
    union { float f; uint32_t u; } v = { .f = x };
    const float e = (float)((int)(v.u >> 23) - 127);
    v.u = (v.u & 0x007FFFFFu) | 0x3F800000u;
    const float m = v.f - 1.0f;
    return e + m * (1.3465553f - 0.3465553f * m);
}
static inline float as_exp2(float y)                   /* y in -126..0 */
{
    int i = (int)y; if ((float)i > y) i--;
    const float f = y - (float)i;
    union { float f; uint32_t u; } v = { .f = 1.0f + f * (0.6565f + 0.3435f * f) };
    v.u += (uint32_t)i << 23;
    return v.f;
}
static void as_mode(px_bq *b, float fs, float f0, float q)   /* a resonator with unity gain at f0 */
{
    const float r = expf(-PI_F * f0 / (q * fs)), w = 2.0f * PI_F * f0 / fs, g = 0.5f * (1.0f - r * r);
    bq_set(b, g, 0.0f, -g, 1.0f, -2.0f * r * cosf(w), r * r);
}
static void as_voicing(px_as_voicing *v, float sr, int model, int top_value)
{
    const as_body *bd = &AS_BODY[model];
    const float top = f01(top_value), cr = sr / (float)PX_AS_CR;
    bq_highpass(&v->hp, sr, bd->hp_f, 0.7071f);
    for (int i = 0; i < PX_AS_NM; i++) {
        as_mode(&v->md[i], sr, bd->mf[i], bd->mq[i]);
        v->mg[i] = bd->mg[i];
    }
    bq_peak(&v->rs[0], sr, bd->scoop.f, bd->scoop.q, bd->scoop.db);
    bq_peak(&v->rs[1], sr, bd->pres.f, bd->pres.q, bd->pres.db + 6.0f * (top - 0.5f));
    bq_highshelf(&v->rs[2], sr, bd->air_f, bd->air_db + 4.0f * (top - 0.5f));
    for (int b = 0; b < PX_AS_NB; b++) {
        v->tmax[b] = db2lin(6.0f * top * AS_ATK_W[b]) - 1.0f;
        const float te = AS_TAU_E[b], ta = bd->tau_a[b] < te ? bd->tau_a[b] : te;
        v->dc[b] = (1.0f / ta - 1.0f / te) / (cr * 0.69314718f);
        v->dk[b] = AS_CAPK * (te / ta - 1.0f);
    }
    for (int i = 0; i < PX_AS_TN; i++) {
        int n = (int)(AS_TAIL_N[i] * bd->tail_scale * sr / 44100.0f + 0.5f);
        n = n < 8 ? 8 : n > PX_AS_TL ? PX_AS_TL : n;
        v->tlen[i] = n;
        v->tg[i] = powf(10.0f, -3.0f * (float)n / (bd->tail_t60 * sr));
    }
    v->tmix = bd->tail_mix;
    v->pzg = db2lin(bd->pz_db);
}

static void as_set(px_as *a, float sr, const uint8_t *q)
{
    const int model = as_pick3(f01(q[1]));
    const int initial = a->lvl == 0.0f;
    a->body_t = 2.0f * f01(q[2]);
    a->lvl_t = db2lin((f01(q[4]) - 0.5f) * 24.0f);
    a->bl_t = 1.0f - f01(q[0]);
    if (initial) {
        const as_pickup *pu = &AS_PICKUP;
        const float cr = sr / (float)PX_AS_CR;
        bq_peak(&a->pu[0], sr, pu->res.f, pu->res.q, pu->res.db);
        bq_highshelf(&a->pu[1], sr, pu->shelf_f, pu->shelf_db);
        bq_peak(&a->pu[2], sr, pu->lowmid.f, pu->lowmid.q, pu->lowmid.db);
        a->pg = db2lin(pu->trim_db);
        bq_lowpass(&a->lp, sr, 12000.0f, 0.7071f);
        for (int i = 0; i < 3; i++) bq_highpass(&a->xo[i], sr, AS_XO[i], 0.7071f);
        for (int b = 0; b < PX_AS_NB; b++) {
            a->pd[b] = AS_PKF / (AS_TAU_E[b] * cr * 0.69314718f);
            a->dg[b] = a->gb[b] = 1.0f;
            a->pk[b] = -30.0f;
        }
        a->kef = onepole_k(sr, 0.008f); a->klt = onepole_k(cr, 0.006f);
        a->ktu = onepole_k(cr, 0.001f); a->ktd = onepole_k(cr, 0.03f);
        a->kdg = onepole_k(cr, 0.005f); a->kl = onepole_k(sr, 0.01f);
        a->tk = onepole_k(sr, 1.0f / (2.0f * PI_F * 3500.0f));
        a->thk = onepole_k(sr, 1.0f / (2.0f * PI_F * 150.0f));
        a->model_step = 1.0f / (0.008f * sr);
        a->lvl = a->lvl_t; a->body = a->body_t; a->bl = a->bl_t;
        a->model_gain = 1.0f;
    }
    if (initial || model != a->model_t || q[3] != a->top_t) {
        as_voicing(&a->target, sr, model, q[3]);
        a->model_t = model;
        a->top_t = q[3];
        if (initial) {
            a->voice = a->target;
            a->model = model;
        } else {
            a->top_left = (int)(0.010f * sr / PX_AS_CR + 0.5f);
        }
    }
}

static inline float as_tick(px_as *a, float x)
{
    /* 1, 2: the pickup compensated, the band limited */
    x = bq_run(&a->pu[2], bq_run(&a->pu[1], bq_run(&a->pu[0], x))) * a->pg;
    const float pickup = x;
    px_as_voicing *v = &a->voice;
    /* Fade through the compensated pickup while changing discrete body
     * parameters and delay lengths. New requests replace the pending model. */
    if (a->model != a->model_t) {
        if (a->model_gain > a->model_step) a->model_gain -= a->model_step;
        else {
            a->model_gain = 0.0f;
            *v = a->target;
            for (int i = 0; i < PX_AS_TN; i++) if (a->ti[i] >= v->tlen[i]) a->ti[i] = 0;
            a->model = a->model_t;
            a->top_left = 0;
        }
    } else if (a->model_gain < 1.0f) {
        a->model_gain += a->model_step;
        if (a->model_gain > 1.0f) a->model_gain = 1.0f;
    }
    x = bq_run(&v->hp, x);
    x = bq_run(&a->lp, x);
    /* 3, 4: the bands */
    /* the bands from the top down: a clean high-pass below each band, its leak upwards (6 dB / octave) is of the weaker partials above, never
     * of the strong low strings; the four sum back to x exactly */
    const float h3 = bq_run(&a->xo[0], x), r3 = x - h3, h2 = bq_run(&a->xo[1], r3), r2 = r3 - h2, h1 = bq_run(&a->xo[2], r2);
    const float band[PX_AS_NB] = {r2 - h1, h1, h2, h3};
    float y = 0.0f;
    for (int b = 0; b < PX_AS_NB; b++) { const float av = px_abs(band[b]); a->ef[b] += (av - a->ef[b]) * a->kef; }   /* the levels, every sample */
    if (--a->cr <= 0) {                                   /* the gains, every PX_AS_CR samples */
        a->cr = PX_AS_CR;
        if (a->top_left > 0 && a->model == a->model_t) {
            const float k = 1.0f / (float)a->top_left--;
            bq_glide(&v->rs[1], &a->target.rs[1], k);
            bq_glide(&v->rs[2], &a->target.rs[2], k);
            for (int b = 0; b < PX_AS_NB; b++)
                v->tmax[b] = k == 1.0f ? a->target.tmax[b] : v->tmax[b] + (a->target.tmax[b] - v->tmax[b]) * k;
        }
        for (int b = 0; b < PX_AS_NB; b++) {
            const float lf = as_log2(a->ef[b] + 1e-7f);
            a->lt[b] += (lf - a->lt[b]) * a->klt;
            float w = a->ef[b] > 0.0008f ? (lf - a->lt[b] - 0.4f) : 0.0f;   /* the rise: 0.4 (2.4 dB over the last few ms) starts it, 1.4 is all of it; under -62 dB nothing */
            w = w < 0.0f ? 0.0f : w > 1.0f ? 1.0f : w;
            a->tr[b] += (w - a->tr[b]) * (w > a->tr[b] ? a->ktu : a->ktd);
            float dl = a->dl[b] + v->dc[b];               /* the decay goes on ... */
            a->pk[b] -= a->pd[b];                         /* the band's peak, falling at a third of an electric note's rate */
            if (a->ef[b] > 0.0008f && lf > a->pk[b]) {    /* ... and a new note winds it back by how far it tops that peak: a note out of
                                                           * silence starts afresh, one half as loud as the ringing halves the age, beating
                                                           * (which never tops the peak) changes nothing. v101 take 2: this replaces a
                                                           * rise detector that missed notes played over ringing strings, so the sound
                                                           * sank 8 .. 10 dB and dulled in continuous playing */
                dl *= as_exp2(AS_REWIND * (a->pk[b] - lf));
                a->pk[b] = lf;
            }
            if (a->pk[b] < -30.0f) a->pk[b] = -30.0f;
            {   /* ... and never more than the band has fallen from its peak allows: a ringing note falls further and further and gets
                 * all of its acoustic decay, steady strumming hardly falls and keeps its level (v101 take 3: the rewind alone let it
                 * sink 9 dB, as each strum topped the last one's falling peak by only a dB) */
                const float fall = a->pk[b] - lf, cap = v->dk[b] * (fall > 0.0f ? fall : 0.0f);
                if (dl > cap) dl = cap;
            }
            a->dl[b] = dl > 3.0f ? 3.0f : dl;             /* -18 dB at most */
            a->dg[b] += (as_exp2(-a->dl[b]) - a->dg[b]) * a->kdg;
            a->gb[b] = a->dg[b] * (1.0f + a->tr[b] * v->tmax[b]);
        }
    }
    for (int b = 0; b < PX_AS_NB; b++) y += band[b] * a->gb[b];
    /* 5: the body: modes in parallel with the radiation EQ */
    a->body += (a->body_t - a->body) * a->kl;
    float m = 0.0f;
    for (int i = 0; i < PX_AS_NM; i++) m += v->mg[i] * bq_run(&v->md[i], y);
    {   /* the tail: four lines, a Hadamard mix (orthogonal: stable for any gain under 1), each damped */
        a->thp += (y - a->thp) * a->thk;
        const float tin = 0.5f * (y - a->thp);
        float o[PX_AS_TN];
        for (int i = 0; i < PX_AS_TN; i++) o[i] = a->tb[i][a->ti[i]];
        const float s01 = o[0] + o[1], d01 = o[0] - o[1], s23 = o[2] + o[3], d23 = o[2] - o[3];
        const float hm[PX_AS_TN] = {0.5f * (s01 + s23), 0.5f * (d01 + d23), 0.5f * (s01 - s23), 0.5f * (d01 - d23)};
        for (int i = 0; i < PX_AS_TN; i++) {
            a->tlp[i] += (hm[i] - a->tlp[i]) * a->tk;
            a->tb[i][a->ti[i]] = tin + v->tg[i] * a->tlp[i];
            if (++a->ti[i] >= v->tlen[i]) a->ti[i] = 0;
        }
        m += v->tmix * (o[0] + o[1] + o[2] + o[3]);
    }
    const float mic = bq_run(&v->rs[2], bq_run(&v->rs[1], bq_run(&v->rs[0], y))) + a->body * m;
    /* 6: PIEZO .. MIC */
    a->bl += (a->bl_t - a->bl) * a->kl;
    a->lvl += (a->lvl_t - a->lvl) * a->kl;
    const float wet = mic + a->bl * (v->pzg * y - mic);
    return (a->model_gain == 1.0f ? wet : pickup + a->model_gain * (wet - pickup)) * a->lvl;
}
