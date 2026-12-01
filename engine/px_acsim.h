/* OpenPocket — guitar sound engine
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * px_acsim.h — v101 SFX ACOUSTIC SIM: a magnetic-pickup electric guitar as a miked steel-string acoustic (docs/ACOUSTIC_SIM.md).
 * Included by px_dsp.c after its filter helpers. Polyphonic, no pitch tracking, no added latency:
 *
 *   1 PICKUP   a regularised inverse of the pickup's electrical resonance: a cut at the resonance, a top shelf capped at +6 dB
 *              (never the deep position nulls), a low-mid correction and the pickup's output trim
 *   1b EXCITE  a magnetic pickup leaves almost nothing above 5 kHz (the owner's single coil: -31 dB at 6.3 kHz, -50 dB at 10 kHz
 *              against 1 kHz), which no regularised filter can bring back. So the 2.2 .. 6 kHz band, divided by its own level, is
 *              shaped (half |u| for even harmonics, half u|u| for odd), high-passed at 3.5 kHz and multiplied by the level again: new
 *              treble from the strings, following the playing, never from hiss (a level floor); TOP sets how much
 *   2 COND     55 Hz high-pass, 12 kHz low-pass (2nd order; after the exciter, so its fizz is cut)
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
 *
 * DREAD's body is fitted to the owner's own Yamaha (piezo-to-microphone IRs, see AS_BODY); ORCH and JUMBO are
 * scaled from it. The decays are still estimates from typical acoustic values. The pickup profiles start from
 * SoundShed's fitted resonances (single coil 3.2..3.6 kHz Q 1.2..1.3, P90 1.6 kHz Q 1.1, humbucker 2.3..2.8 kHz Q 1.0).
 */

typedef struct { float f, q, db; } as_pk;
typedef struct { as_pk res; float shelf_f, shelf_db; as_pk lowmid; float trim_db; } as_pickup;
static const as_pickup AS_PICKUP[3] = {
    {{3400.0f, 1.3f, -3.0f}, 4800.0f, 4.0f, {220.0f, 0.7f,  0.0f},  0.0f},   /* SINGLE: the resonance cut (v101 take 2: no low-mid lift, it piled onto the body modes) */
    {{1600.0f, 1.1f, -4.5f}, 3000.0f, 5.0f, {250.0f, 0.8f,  0.0f}, -1.5f},   /* P90: the mid hump cut, the top recovered */
    {{2400.0f, 1.0f, -2.5f}, 3600.0f, 6.0f, {300.0f, 0.8f, -3.0f}, -3.0f},   /* HUMBUCKER: low mids down, the top recovered, output matched */
};
typedef struct {
    float mf[PX_AS_NM], mq[PX_AS_NM], mg[PX_AS_NM];    /* the modes: Hz, Q, share of the signal */
    as_pk scoop, pres; float air_f, air_db;              /* radiation EQ */
    float tau_a[PX_AS_NB];                               /* target decay time constants (s), per band */
    float tail_scale, tail_t60, tail_mix;                /* the tail: line lengths x this, its decay (s), its level at BODY 50 */
    float hp_f;                                          /* the low cut (2nd order): below the air mode the body radiates little */
} as_body;
static const as_body AS_BODY[3] = {
    /* v101 take 5: DREAD is fitted (low cut, 4 modes, scoop, presence, air shelf; 1.4 dB rms over 70 Hz .. 12 kHz) to the mean of three
     * piezo-to-microphone IRs the owner made of their own Yamaha (Vic's IR generator and two cuki variants; 1.8 dB rms apart). A demo of the
     * same model, piezo and microphone recorded together, agreed on the body (+12 .. +21 dB over 1 kHz at 200 .. 250 Hz) but not on the room's
     * low cut or the air. Takes 1 .. 3 had barely 2 dB of body. ORCH and JUMBO are the fit scaled (x 1.12 and x 0.9 in frequency, the air mode
     * smaller and larger): voicings, not measurements. A piezo-to-microphone IR is not a magnetic pickup's transfer (ACOUSTIC_SIM.md 7): it
     * is used for the body only, after the pickup stage. */
    {{128.5f, 228.0f, 519.0f, 597.0f}, {8.6f, 4.2f, 13.7f, 8.8f}, {0.99f, 6.45f, 0.33f, 0.60f},          /* DREADNOUGHT: measured */
     {564.0f, 4.0f, -10.1f}, {2744.0f, 4.0f, -3.5f}, 8474.0f, 12.7f, {1.5f, 1.0f, 0.45f, 0.22f}, 1.0f, 0.09f, 0.12f, 104.0f},
    {{144.0f, 255.0f, 581.0f, 669.0f}, {8.2f, 4.2f, 13.7f, 8.8f}, {0.80f, 5.80f, 0.36f, 0.66f},          /* ORCHESTRA: smaller, tighter bass, forward mids */
     {632.0f, 4.0f, -9.0f}, {3000.0f, 4.0f, -2.5f}, 8474.0f, 12.7f, {1.2f, 0.9f, 0.45f, 0.25f}, 0.88f, 0.07f, 0.11f, 115.0f},
    {{116.0f, 205.0f, 467.0f, 537.0f}, {9.0f, 4.2f, 13.7f, 8.8f}, {1.25f, 7.00f, 0.30f, 0.55f},          /* JUMBO: bigger, deeper air mode, longer bloom */
     {508.0f, 4.0f, -10.5f}, {2500.0f, 4.0f, -4.0f}, 8474.0f, 12.7f, {1.8f, 1.1f, 0.55f, 0.3f}, 1.15f, 0.11f, 0.13f, 94.0f},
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
#ifndef AS_EXCITE
#define AS_EXCITE 0.6f                                  /* the exciter's amount at TOP 50 */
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
static void as_set(px_as *a, float sr, const uint8_t *q)
{
    const as_pickup *pu = &AS_PICKUP[as_pick3(f01(q[0]))];
    const as_body *bd = &AS_BODY[as_pick3(f01(q[1]))];
    const float body = f01(q[2]), top = f01(q[3]);
    bq_peak(&a->pu[0], sr, pu->res.f, pu->res.q, pu->res.db);
    bq_highshelf(&a->pu[1], sr, pu->shelf_f, pu->shelf_db);
    bq_peak(&a->pu[2], sr, pu->lowmid.f, pu->lowmid.q, pu->lowmid.db);
    a->pg = db2lin(pu->trim_db);
    bq_highpass(&a->hp, sr, bd->hp_f, 0.7071f);
    bq_lowpass(&a->lp, sr, 12000.0f, 0.7071f);
    for (int i = 0; i < 3; i++) bq_highpass(&a->xo[i], sr, AS_XO[i], 0.7071f);
    for (int i = 0; i < PX_AS_NM; i++) { as_mode(&a->md[i], sr, bd->mf[i], bd->mq[i]); a->mg[i] = bd->mg[i]; }
    bq_peak(&a->rs[0], sr, bd->scoop.f, bd->scoop.q, bd->scoop.db);
    bq_peak(&a->rs[1], sr, bd->pres.f, bd->pres.q, bd->pres.db + 6.0f * (top - 0.5f));
    bq_highshelf(&a->rs[2], sr, bd->air_f, bd->air_db + 4.0f * (top - 0.5f));
    const float cr = sr / (float)PX_AS_CR;                /* the control rate */
    for (int b = 0; b < PX_AS_NB; b++) {
        a->tmax[b] = db2lin(6.0f * top * AS_ATK_W[b]) - 1.0f;
        const float te = AS_TAU_E[b], ta = bd->tau_a[b] < te ? bd->tau_a[b] : te;
        a->dc[b] = (1.0f / ta - 1.0f / te) / (cr * 0.69314718f);   /* log2 of gain lost per control tick */
        a->pd[b] = AS_PKF / (te * cr * 0.69314718f);     /* the peak's fall: a fraction of an electric note's, so a ringing note falls away from it */
        a->dk[b] = AS_CAPK * (te / ta - 1.0f);             /* the damping a fall from the peak allows: an exact acoustic decay needs te/ta - 1 */
    }
    a->kef = onepole_k(sr, 0.008f); a->klt = onepole_k(cr, 0.006f);
    a->ktu = onepole_k(cr, 0.001f); a->ktd = onepole_k(cr, 0.03f);
    a->kdg = onepole_k(cr, 0.005f);
    a->kl = onepole_k(sr, 0.01f);
    /* 1b: the exciter */
    bq_highpass(&a->xh, sr, 2200.0f, 0.7071f); bq_lowpass(&a->xl, sr, 6000.0f, 0.7071f); bq_highpass(&a->xo2, sr, 3500.0f, 0.7071f);
    a->kxa = onepole_k(sr, 0.001f); a->kxr = onepole_k(sr, 0.03f);
    a->xamt = AS_EXCITE * 2.0f * top;                     /* TOP 50: AS_EXCITE; 0: none */
    /* 5: the tail */
    for (int i = 0; i < PX_AS_TN; i++) {
        int n = (int)(AS_TAIL_N[i] * bd->tail_scale * sr / 44100.0f + 0.5f);
        n = n < 8 ? 8 : n > PX_AS_TL ? PX_AS_TL : n;
        a->tlen[i] = n; if (a->ti[i] >= n) a->ti[i] = 0;
        a->tg[i] = powf(10.0f, -3.0f * (float)n / (bd->tail_t60 * sr));
    }
    a->tk = onepole_k(sr, 1.0f / (2.0f * PI_F * 3500.0f));
    a->thk = onepole_k(sr, 1.0f / (2.0f * PI_F * 150.0f));
    a->tmix = bd->tail_mix;
    a->body_t = 2.0f * body;                              /* 50: the model as designed; 0: no modes; 100: twice */
    a->lvl_t = db2lin((f01(q[4]) - 0.5f) * 24.0f);
    if (a->lvl == 0.0f) { a->lvl = a->lvl_t; a->body = a->body_t; for (int b = 0; b < PX_AS_NB; b++) { a->dg[b] = a->gb[b] = 1.0f; a->pk[b] = -30.0f; } }
}
static inline float as_tick(px_as *a, float x)
{
    /* 1, 2: the pickup compensated, the band limited */
    x = bq_run(&a->pu[2], bq_run(&a->pu[1], bq_run(&a->pu[0], x))) * a->pg;
    x = bq_run(&a->hp, x);
    {   /* 1b: new treble from the 2.2 .. 6 kHz band, at its own level */
        const float hs = bq_run(&a->xl, bq_run(&a->xh, x)), ah = px_abs(hs);
        a->xe += (ah - a->xe) * (ah > a->xe ? a->kxa : a->kxr);
        float u = hs * a->xr; u = u > 1.5f ? 1.5f : u < -1.5f ? -1.5f : u;
        const float au = px_abs(u);
        x += a->xamt * a->xe * bq_run(&a->xo2, 0.5f * au + 0.5f * u * au);
    }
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
        a->xr = 1.0f / (a->xe + 0.002f);                  /* the exciter's normaliser; the floor (-54 dB) keeps hiss from being shaped up */
        for (int b = 0; b < PX_AS_NB; b++) {
            const float lf = as_log2(a->ef[b] + 1e-7f);
            a->lt[b] += (lf - a->lt[b]) * a->klt;
            float w = a->ef[b] > 0.0008f ? (lf - a->lt[b] - 0.4f) : 0.0f;   /* the rise: 0.4 (2.4 dB over the last few ms) starts it, 1.4 is all of it; under -62 dB nothing */
            w = w < 0.0f ? 0.0f : w > 1.0f ? 1.0f : w;
            a->tr[b] += (w - a->tr[b]) * (w > a->tr[b] ? a->ktu : a->ktd);
            float dl = a->dl[b] + a->dc[b];               /* the decay goes on ... */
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
                const float fall = a->pk[b] - lf, cap = a->dk[b] * (fall > 0.0f ? fall : 0.0f);
                if (dl > cap) dl = cap;
            }
            a->dl[b] = dl > 3.0f ? 3.0f : dl;             /* -18 dB at most */
            a->dg[b] += (as_exp2(-a->dl[b]) - a->dg[b]) * a->kdg;
            a->gb[b] = a->dg[b] * (1.0f + a->tr[b] * a->tmax[b]);
        }
    }
    for (int b = 0; b < PX_AS_NB; b++) y += band[b] * a->gb[b];
    /* 5: the body: modes in parallel with the radiation EQ */
    a->body += (a->body_t - a->body) * a->kl;
    float m = 0.0f;
    for (int i = 0; i < PX_AS_NM; i++) m += a->mg[i] * bq_run(&a->md[i], y);
    {   /* the tail: four lines, a Hadamard mix (orthogonal: stable for any gain under 1), each damped */
        a->thp += (y - a->thp) * a->thk;
        const float tin = 0.5f * (y - a->thp);
        float o[PX_AS_TN];
        for (int i = 0; i < PX_AS_TN; i++) o[i] = a->tb[i][a->ti[i]];
        const float s01 = o[0] + o[1], d01 = o[0] - o[1], s23 = o[2] + o[3], d23 = o[2] - o[3];
        const float hm[PX_AS_TN] = {0.5f * (s01 + s23), 0.5f * (d01 + d23), 0.5f * (s01 - s23), 0.5f * (d01 - d23)};
        for (int i = 0; i < PX_AS_TN; i++) {
            a->tlp[i] += (hm[i] - a->tlp[i]) * a->tk;
            a->tb[i][a->ti[i]] = tin + a->tg[i] * a->tlp[i];
            if (++a->ti[i] >= a->tlen[i]) a->ti[i] = 0;
        }
        m += a->tmix * (o[0] + o[1] + o[2] + o[3]);
    }
    y = bq_run(&a->rs[2], bq_run(&a->rs[1], bq_run(&a->rs[0], y))) + a->body * m;
    a->lvl += (a->lvl_t - a->lvl) * a->kl;
    return y * a->lvl;
}
