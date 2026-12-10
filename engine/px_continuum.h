/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket engine: DRIVE CONTINUUM, one amp whose GAIN moves through three amps fitted to captures of the real ones (v34's
 * fitted AMP block, tools/fit_amp.py, docs/FITTED-MODELS.md in the v34..v69 history): the Vox AC15 Top Boost at GAIN 0, the
 * Marshall JCM900 at 50, the Peavey 5150 at 100. Not a crossfade of three amps: one preamp of up to four stages whose gains,
 * biases, coupling and bandwidth, and one tone stack and power stage whose settings, move between the fitted rows as GAIN turns
 * (frequencies on a log scale); the 5150's fourth stage fades in over the top half. GAIN also turns the amps' own gain up
 * (their knob from 15 to 75). BASS, MID, TREBLE as the fitted amps' (their ranges, the mid scoop at noon), PRESENCE fixed at noon;
 * LEVEL -12..+12 dB; the level matched over GAIN (CN_COMP). The stages: v34's rational triode (grid current limits earlier than
 * cutoff), blocking bias shift, x2 oversampling (CN_OS).
 * Included by px_dsp.c after px_drive_os.h (one translation unit): not a header to include anywhere else. */
#pragma once

typedef struct {
    uint8_t n;
    float g[4], bias[4];
    float lp[4], hp[4];                                   /* inter-stage low-pass / coupling high-pass (Hz) */
    float tight, bright, bright_db;                       /* input high-pass, bright cap (fades with gain) */
    float bass, mid, midq10, treb;                        /* tone stack */
    float rb, rm, rt, scoop;                              /* knob ranges (dB), fixed mid scoop at noon */
    float pres, res, res_db;                              /* presence, resonance (power amp + speaker) */
    float vf, vdb;                                        /* fixed voice peak */
    float sag100, pw10;                                   /* power-supply sag, power-amp drive */
} cn_amp;
/* v34's rows, as fitted (the captures: the NAM community collection, GPL v3) */
static const cn_amp CN_AMPS[3] = {
  {3, {9.42f,9.975f,1.816f,0}, {0.06444f,-0.4316f,3.31e-07f,0}, {2544.0f,4256.0f,5172.0f,0}, {67.75f,71.05f,114.9f,0}, 92.86f,1343.0f,19.65f, 77.92f,878.4f,7.153f,703.2f, 9.0f,8.0f,11.0f,-10.72f, 1731.0f,40.08f,0.8217f, 4552.0f,12.52f, 196.4f,6.342f},  /* AC15 TB: Phillipe P VOXAC15-TopBoost */
  {3, {2.21f,3.039f,2.231f,0}, {0.04791f,0.3043f,-0.1265f,0}, {2.094e+04f,2.089e+04f,2.085e+04f,0}, {145.2f,170.2f,173.3f,0}, 53.37f,4123.0f,12.42f, 50.09f,567.8f,2.264f,833.8f, 11.0f,10.0f,10.0f,-16.09f, 9891.0f,107.4f,3.579f, 2480.0f,2.732f, 16.73f,50.37f},  /* JCM900: Tim R JCM90050WDualVerbCHAG6 */
  {4, {7.122f,7.229f,11.68f,10.45f}, {0.001611f,-0.02376f,0.1732f,-0.0003214f}, {8118.0f,8207.0f,8905.0f,1.582e+04f}, {35.27f,46.39f,56.44f,38.31f}, 150.0f,1282.0f,5.8f, 494.3f,603.4f,3.356f,4957.0f, 12.0f,11.0f,11.0f,-8.117f, 7287.0f,136.9f,3.0f, 7286.0f,-1.026f, 16.01f,9.421f},  /* 5150: Helga B 5150 BlockLetter - NoBoost; 0.10.0: input high-pass 96 -> 150 Hz, resonance 6.2 -> 3 dB (the low end built up past the JCM900) */
};
/* ln(the preamp gain) over GAIN 0, 10, ..., 100: the fitted rows were captured at different settings (the AC15 cranked, the JCM900
 * far lower), so the gain is fitted per step to an even rise of the distortion (tests/engine/continuum_test.c --fit-gain) up to GAIN
 * 70 (35 %; the clipping is square above), then up to the 5150 at three quarters of its own GAIN (v34's law: 0.3 + 3.2 k^2) at 100 */
static const float CN_UG[11] = {-1.906f, -1.312f, -0.824f, -0.443f, 0.023f, 0.619f, -0.248f, -0.438f, 0.0f, 0.4f, 0.74f};
#ifdef CN_FIT
static float cn_fit_ug = -1.0f;
#endif
/* the loudness correction (dB) over GAIN 0, 10, ..., 100, measured with tests/engine/continuum_test.c (--fit) */
static const float CN_COMP[11] = {7.75f, -5.44f, -14.52f, -19.87f, -25.02f, -28.71f, -24.36f, -25.63f, -27.78f, -28.47f, -29.23f};

static inline float cn_triode(float u)                 /* v34: grid current (u > 0) limits earlier and harder than cutoff */
{
    const float u2 = u * u;
    if (u >= 0.0f) return u > 2.1f ? 0.7f : u * (13.23f + u2) / (13.23f + 9.0f * u2);
    return u < -3.0f ? -1.0f : u * (27.0f + u2) / (27.0f + 9.0f * u2);
}
static void cn_op_lp(px_cnop *o, float fs, float f) { const float K = tan_pi(fs, f), n = 1.0f / (1.0f + K); o->b0 = K * n; o->b1 = K * n; o->a1 = (K - 1.0f) * n; }
static void cn_op_hp(px_cnop *o, float fs, float f) { const float K = tan_pi(fs, f), n = 1.0f / (1.0f + K); o->b0 = n; o->b1 = -n; o->a1 = (K - 1.0f) * n; }
static inline float cn_op(px_cnop *o, float x) { const float y = o->b0 * x + o->b1 * o->x1 - o->a1 * o->y1; o->x1 = x; o->y1 = y; return y; }
static inline float cn_mix(float a, float b, float t) { return a + (b - a) * t; }
static inline float cn_logmix(float a, float b, float t) { return a > 0.0f && b > 0.0f ? expf(logf(a) + (logf(b) - logf(a)) * t) : cn_mix(a, b, t); }

/* the circuit at GAIN g (0..1), the tone knobs b, m, t (0..1) */
static void cn_setup(px_cn *c, float sr, float g, float b, float m, float t)
{
    const float osr = sr * CN_OS;
    const int seg = g < 0.5f ? 0 : 1;
    const float u = seg ? 2.0f * g - 1.0f : 2.0f * g;
    const cn_amp *A = &CN_AMPS[seg], *B = &CN_AMPS[seg + 1];
    const float k = 0.15f + 0.6f * g;                    /* the amps' own GAIN knob (for the bright cap) */
    const float gx = g * 10.0f;
    const int gi = gx >= 10.0f ? 9 : (int)gx;
    float userg = expf(CN_UG[gi] + (CN_UG[gi + 1] - CN_UG[gi]) * (gx - (float)gi));   /* the preamp's gain, fitted so the distortion rises evenly */
#ifdef CN_FIT
    if (cn_fit_ug > 0.0f) userg = cn_fit_ug;
#endif
    for (int i = 0; i < 3; ++i) {
        c->sg[i] = cn_mix(A->g[i], B->g[i], u) * userg;
        c->sb[i] = cn_mix(A->bias[i], B->bias[i], u);
        c->so[i] = cn_triode(c->sb[i]);
        cn_op_lp(&c->lp[i], osr, cn_logmix(A->lp[i], B->lp[i], u) * 0.85f);   /* tube stage: Miller-cap roll-off */
        cn_op_hp(&c->hp[i], osr, cn_logmix(A->hp[i], B->hp[i], u));          /* coupling cap */
    }
    const cn_amp *H = &CN_AMPS[2];                      /* the fourth stage: the 5150's, faded in over the top half */
    c->w4 = seg ? u : 0.0f;
    c->sg[3] = H->g[3] * userg; c->sb[3] = H->bias[3]; c->so[3] = cn_triode(H->bias[3]);
    cn_op_lp(&c->lp[3], osr, H->lp[3] * 0.85f);
    cn_op_hp(&c->hp[3], osr, H->hp[3]);
    bq_highpass(&c->tight, sr, cn_logmix(A->tight, B->tight, u), 0.7f);
    bq_highshelf(&c->bright, sr, cn_logmix(A->bright, B->bright, u), cn_mix(A->bright_db, B->bright_db, u) * (1.0f - k));
    bq_lowshelf(&c->bass, sr, cn_logmix(A->bass, B->bass, u), (b - 0.5f) * 2.0f * cn_mix(A->rb, B->rb, u));
    bq_peak(&c->mid, sr, cn_logmix(A->mid, B->mid, u), cn_mix(A->midq10, B->midq10, u) * 0.1f,
            (m - 0.5f) * 2.0f * cn_mix(A->rm, B->rm, u) + cn_mix(A->scoop, B->scoop, u));
    bq_highshelf(&c->treb, sr, cn_logmix(A->treb, B->treb, u), (t - 0.5f) * 2.0f * cn_mix(A->rt, B->rt, u));
    bq_highshelf(&c->pres, sr, cn_logmix(A->pres, B->pres, u), 2.5f);   /* PRESENCE at noon */
    bq_lowshelf(&c->res, sr, cn_logmix(A->res, B->res, u), cn_mix(A->res_db, B->res_db, u));
    bq_peak(&c->voice, sr, cn_logmix(A->vf, B->vf, u), 0.8f, cn_mix(A->vdb, B->vdb, u));
    c->sagk = cn_logmix(A->sag100, B->sag100, u) * 0.012f;
    c->pw = cn_logmix(A->pw10, B->pw10, u) * 0.1f;
    c->pwn = 1.0f / px_tanh(c->pw);
    const float x = g * 10.0f;
    const int i = x >= 10.0f ? 9 : (int)x;
    c->comp = db2lin(CN_COMP[i] + (CN_COMP[i + 1] - CN_COMP[i]) * (x - (float)i));
}
static void cn_reset(px_cn *c)
{
    memset(c->os, 0, sizeof c->os);
    for (int i = 0; i < 4; ++i) { c->lp[i].x1 = c->lp[i].y1 = c->hp[i].x1 = c->hp[i].y1 = 0.0f; c->env[i] = 0.0f; }
    bq_reset(&c->tight); bq_reset(&c->bright); bq_reset(&c->bass); bq_reset(&c->mid); bq_reset(&c->treb);
    bq_reset(&c->pres); bq_reset(&c->res); bq_reset(&c->voice);
    c->sag = 0.0f;
    c->fresh = 1;
}
/* GAIN, BASS, MID, TREBLE, LEVEL (0..100) */
static void cn_set(px_cn *c, float sr, const uint8_t *q)
{
    c->gt = f01(q[0]); c->tbt = f01(q[1]); c->tmt = f01(q[2]); c->ttt = f01(q[3]);
    c->level = db2lin((f01(q[4]) - 0.5f) * 24.0f);
    c->envk = 1.0f - expf(-1.0f / (0.1f * sr));         /* blocking: ~100 ms (coupling cap x grid leak), once per sample */
    if (c->fresh) {
        c->g = c->gt; c->tb = c->tbt; c->tm = c->tmt; c->tt = c->ttt;
        cn_setup(c, sr, c->g, c->tb, c->tm, c->tt);
        c->fresh = 0;
    }
}
static inline float cn_stage(px_cn *c, int i, float x, int upd, float dn)
{
    x = cn_op(&c->hp[i], x);
    const float u = x * c->sg[i] + c->sb[i] - c->env[i];
    if (upd) c->env[i] += (u > 0.0f ? u : 0.0f) * c->bk - c->env[i] * c->envk;   /* grid current charges the coupling cap */
    x = cn_triode(u) - c->so[i] + dn;
    return cn_op(&c->lp[i], x);
}
static __attribute__((noinline)) void cn_block(px_cn *c, float sr, float *s, int n, float trim)
{
    const float gk = 1.0f - expf(-(float)n / (0.03f * sr));   /* 30 ms glide to a new knob setting, once a block */
    if (c->g != c->gt || c->tb != c->tbt || c->tm != c->tmt || c->tt != c->ttt) {
        c->g += (c->gt - c->g) * gk; c->tb += (c->tbt - c->tb) * gk; c->tm += (c->tmt - c->tm) * gk; c->tt += (c->ttt - c->tt) * gk;
        if (px_abs(c->g - c->gt) < 1e-4f) c->g = c->gt;
        if (px_abs(c->tb - c->tbt) < 1e-4f) c->tb = c->tbt;
        if (px_abs(c->tm - c->tmt) < 1e-4f) c->tm = c->tmt;
        if (px_abs(c->tt - c->ttt) < 1e-4f) c->tt = c->ttt;
        cn_setup(c, sr, c->g, c->tb, c->tm, c->tt);
    }
    c->bk = (c->w4 > 0.0f ? 0.45f : 0.35f) * c->envk;
    const float sag_pre = 1.0f / (1.0f + c->sag * c->sagk * 0.3f), sag_pa = 1.0f / (1.0f + c->sag * c->sagk);
    for (int i = 0; i < n; ++i) s[i] = bq_run(&c->bright, bq_run(&c->tight, s[i])) * sag_pre;
    os_up(c->os, s, px_os_u, n, CN_OS, px_os_m, px_os_d);
    const float w4 = c->w4;
    for (int j = 0; j < CN_OS * n; ++j) {
        const float dn = ((j / CN_OS) & 1) ? 1e-15f : -1e-15f;
        const int upd = (j % CN_OS) == 0;
        float x = cn_stage(c, 0, px_os_u[j], upd, dn);
        x = cn_stage(c, 1, x, upd, dn);
        x = cn_stage(c, 2, x, upd, dn);
        if (w4 > 0.0f) x += w4 * (cn_stage(c, 3, x, upd, dn) - x);
        px_os_u[j] = x;
    }
    os_down(c->os, px_os_u, s, n, CN_OS, px_os_m, px_os_d);
    const float out = c->comp * c->level * trim, pw = c->pw, pwn = c->pwn;
    float sag = c->sag;
    for (int i = 0; i < n; ++i) {
        float x = bq_run(&c->treb, bq_run(&c->mid, bq_run(&c->bass, s[i])));
        x = bq_run(&c->pres, bq_run(&c->res, bq_run(&c->voice, x)));
        sag += (px_abs(x) - sag) * 0.002f;              /* power amp + supply sag */
        s[i] = px_tanh(x * pw) * pwn * sag_pa * out;
    }
    c->sag = sag;
}
