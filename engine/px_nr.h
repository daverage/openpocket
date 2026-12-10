/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket engine: GATE NOISE REDUCER (0.10.0), a multiband hiss reducer instead of a gate. It turns the hiss down
 * band by band, also while a note sounds, where the noise gate and NOISE SUPPRESSOR can only turn everything down
 * between notes. The method is the standard of speech and audio noise reduction, with no added latency:
 *  - six bands by a complementary subtractive split (each band is what one low-pass takes off the rest, so the bands
 *    always sum back to the input exactly: no colour when nothing is reduced), cut at 250, 700, 1500, 3000, 6000 Hz;
 *    the bands are measured with sharper band-pass filters of the same edges, so a loud note in one band does not
 *    hold the others open;
 *  - the noise in each band tracked by minimum statistics (R. Martin, "Noise power spectral density estimation based
 *    on optimal smoothing and minimum statistics", IEEE Trans. Speech Audio Proc. 9(5), 2001): the smallest smoothed
 *    power over the last ~2 s, corrected for its bias. It needs no "is the player playing" decision, keeps learning
 *    while you play, and a note that decays is never taken for noise; a held note is protected by the 2 s window and
 *    by a cap on what can be noise;
 *  - a Wiener-type gain per band from its signal-to-noise ratio, g = snr / (snr + a) (STRENGTH sets a), never under
 *    the floor REDUCTION sets, opening at once (0.3 ms) and closing over RELEASE, so there is no musical noise.
 * The bands are measured on the clean input (after HUM, before the Valve and PRE / BOOST), as the suppressor's are, and
 * the gains are applied to the signal where the block sits. */

#define NR_SUB 8                                       /* the minimum statistics window: NR_SUB sub-windows of 0.25 s */
static const float NR_EDGE[NR_B - 1] = {6000.0f, 3000.0f, 1500.0f, 700.0f, 250.0f};   /* the split, high to low */
static float nr_gs[NR_B][PX_MAX_BLOCK];                /* this block's gain per band and sample (static: CPU1's stack is small) */

/* STRENGTH, REDUCTION, RELEASE, HUM (0..100) */
static void nr_setup(px_engine *e, const uint8_t *q)
{
    px_nr *r = &e->nr;
    const float sr = e->sr;
    if (!r->ready) {                                   /* once: the rig's noise is learnt across presets */
        memset(r, 0, sizeof *r);
        for (int b = 0; b < NR_B; ++b) { r->g[b] = 1.0f; r->cmin[b] = 1e30f; for (int i = 0; i < NR_SUB; ++i) r->ring[b][i] = 1e-14f; r->noise[b] = 1e-14f; }
        for (int b = 0; b < NR_B - 1; ++b) {
            bq_lowpass(&r->au[b], sr, NR_EDGE[b], 0.5f);
            bq_highpass(&r->dh[b], sr, NR_EDGE[b], 0.7071f);   /* band b's lower edge */
            bq_lowpass(&r->dl[b], sr, NR_EDGE[b], 0.7071f);    /* band b+1's upper edge */
        }
        r->ready = 1;
    }
    r->a = db2lin(2.0f * 10.0f * f01(q[0]));          /* STRENGTH: the band's noise (a power) counted 0 .. 10 dB higher (5 dB at 50) */
    r->gmin = db2lin(-60.0f * f01(q[1]));             /* REDUCTION: 0 .. -60 dB at most per band */
    r->krel = onepole_k(sr, 0.02f + 0.48f * f01(q[2]));   /* RELEASE: 20 .. 500 ms */
    r->katt = onepole_k(sr, 0.0003f);
    r->kp = onepole_k(sr, 0.008f);                    /* the power a gain follows */
    r->kpl = onepole_k(sr, 0.020f);                   /* (the low band: fewer cycles, a longer look) */
    r->ks = onepole_k(sr, 0.060f);                    /* the smoothed power the minimum is taken of */
    r->kd = onepole_k(sr, 0.030f);                    /* the power a band's decision follows (a pick: p, at once) */
    r->sub = (unsigned)(0.25f * sr);
    r->off = q[1] == 0;
}
/* the clean input: the bands' power, the noise floor, the gains for this block */
static __attribute__((noinline)) void nr_detect(px_engine *e, const float *x, int n)
{
    px_nr *r = &e->nr;
    const float bias = 1.8f, cap = 1e-6f;             /* the minimum's bias (power); no band's noise over -60 dBFS */
    for (int k = 0; k < n; ++k) {
        /* the measuring bands are sharper than the audio's (12 dB an octave each side, in parallel): a low note does
         * not leak into the treble bands and open them, so the hiss there is still turned down while it sounds */
        float band[NR_B];
        const float xi = x[k];
        band[0] = bq_run(&r->dh[0], xi);
        for (int b = 1; b < NR_B - 1; ++b) band[b] = bq_run(&r->dh[b], bq_run(&r->dl[b - 1], xi));
        band[NR_B - 1] = bq_run(&r->dl[NR_B - 2], xi);
        const int roll = ++r->cnt >= r->sub;
        if (roll) { r->cnt = 0; r->ri = (r->ri + 1) % NR_SUB; }
        for (int b = 0; b < NR_B; ++b) {
            const float e2 = band[b] * band[b];
            r->p[b] += (e2 - r->p[b]) * (b == NR_B - 1 ? r->kpl : r->kp);
            r->pd[b] += (e2 - r->pd[b]) * r->kd;
            r->ps[b] += (e2 - r->ps[b]) * r->ks;
            if (r->ps[b] < r->cmin[b]) r->cmin[b] = r->ps[b];
            if (r->ps[b] > r->cmax[b]) r->cmax[b] = r->ps[b];
            if (roll) {
                /* noise is steady within a sub-window too (its smoothed power within 6 dB); playing, even an even
                 * chug, is not: count the run of steady sub-windows */
                r->flat[b] = r->cmax[b] < 4.0f * r->cmin[b] ? (r->flat[b] < NR_SUB ? r->flat[b] + 1 : NR_SUB) : 0;
                r->ring[b][r->ri] = r->cmin[b]; r->cmin[b] = 1e30f; r->cmax[b] = 0.0f;
                float m = r->ring[b][0], mx = m;
                for (int i = 1; i < NR_SUB; ++i) { if (r->ring[b][i] < m) m = r->ring[b][i]; if (r->ring[b][i] > mx) mx = r->ring[b][i]; }
                /* the estimate falls at once; it rises to the window's minimum at once only when the whole window was
                 * steady (its sub-window minima within 3 dB, and each sub-window within 6 dB: noise), else by at most 1 dB a second: a decaying note
                 * never pauses, and a window minimum alone would follow it down and take it for noise */
                const int steady = mx < 2.0f * m && r->flat[b] >= NR_SUB;
                m *= bias;
                if (m > cap) m = cap;
                const float up = r->noise[b] * 1.0593f;        /* 0.25 dB per 0.25 s */
                r->noise[b] = steady || m < r->noise[b] ? m : r->g[b] > 0.5f ? r->noise[b] : m < up ? m : up;   /* (not while the band plays) */
            }
            if (k & 3) { r->g[b] += (r->t[b] - r->g[b]) * (r->t[b] > r->g[b] ? r->katt : r->krel); nr_gs[b][k] = r->g[b]; continue; }
            float t = 1.0f;                            /* the target every fourth sample (0.09 ms), the glide every sample */
            if (!r->off) {
                const float nz = r->a * r->noise[b] + 1e-20f;   /* over-subtraction: STRENGTH */
                /* the decision on a 30 ms reading, so a brief quiet burst (a USB poll's interference, a button's click,
                 * a crackle) does not open a band and come through as a tick; a sound well above the noise (16 dB over
                 * STRENGTH: a pick) opens it at once on the 8 ms reading */
                const float pw = r->p[b] > 40.0f * nz ? r->p[b] : r->pd[b];
                float snr = pw / nz - 1.0f;
                if (snr < 0.0f) snr = 0.0f;
                t = snr / (snr + 1.0f);
                if (t < r->gmin) t = r->gmin;
            }
            r->t[b] = t;
            r->g[b] += (t - r->g[b]) * (t > r->g[b] ? r->katt : r->krel);
            nr_gs[b][k] = r->g[b];
        }
    }
}
/* the signal where the block sits, sample k of the block */
static inline float nr_sample(px_engine *e, float x, int k)
{
    px_nr *r = &e->nr;
    float rest = x, y = 0.0f;
    for (int b = 0; b < NR_B - 1; ++b) { const float lo = bq_run(&r->au[b], rest); y += (rest - lo) * nr_gs[b][k]; rest = lo; }
    return y + rest * nr_gs[NR_B - 1][k];
}
