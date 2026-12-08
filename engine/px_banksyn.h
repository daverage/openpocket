/* SPDX-License-Identifier: GPL-3.0-only */
/* Waveform-following synths: nothing here estimates a note. Three families, all following the guitar sample by sample
 * (tests/experiments/organ_bank, docs/research/SQUARE-FOLLOWER-VOICES.md):
 *  - PADS (polyphonic): POLY OCTAVE HQ's 26-band bank. Each band holds the guitar near one partial as a complex signal
 *    z = |z| u; its harmonic k is |z| Re(u^k) (16' = the octave-down half phase). Drawbar weights mix them; the post
 *    stage gives the instrument its envelope, chorus, formants or filter.
 *  - LEADS (one note): the same bank; the lowest band holding real level is the note's fundamental, and the phase step
 *    of that band from one bank sample to the next is its frequency right now (no period count, no confirmation). That
 *    drives a band-limited saw / pulse and a resonant filter.
 *  - SQUARE family (one note): the original SFX SQUARE SYNTH's crossings (700 Hz low-pass, +-10 % of a 2/150 ms
 *    follower), square and sub, shaped after the fact.
 * Included by px_dsp.c (needs its bank, filters and helpers). */

static float opk(float sr, float hz) { float k = 2.0f * PI_F * hz / sr; return k > 0.9f ? 0.9f : k; }   /* one-pole */
static inline float bs_atan2(float y, float x)         /* |error| < 1e-5 rad (v75's pv_atan2) */
{
    const float ax = x < 0.0f ? -x : x, ay = y < 0.0f ? -y : y, mx = ax > ay ? ax : ay, mn = ax > ay ? ay : ax;
    if (mx < 1e-30f) return 0.0f;
    const float a = mn / mx, s = a * a;
    float r = ((((-0.0117212f * s + 0.05265332f) * s - 0.11643287f) * s + 0.19354346f) * s - 0.33262347f) * s + 0.99997726f;
    r *= a;
    if (ay > ax) r = 1.5707963f - r;
    if (x < 0.0f) r = 3.1415927f - r;
    return y < 0.0f ? -r : r;
}

#ifndef BS_FINE
#define BS_FINE 1                              /* v98 round 4: the pads on POG OCTAVE HQ's finer bank (36 bands): 3..6 dB less
                                                          chord intermodulation than the 26 (docs/research/POG-OCTAVE.md 4f); 0 = as v98 */
#endif
#ifndef BS_STR_GAIN
#define BS_STR_GAIN 0.871f
#endif
#ifndef BS_CH_GAIN
#define BS_CH_GAIN 0.668f                      /* v98: (-2.9 dB: the sections and the plain quarter) */
#endif
#define BS_CHOIR_GAIN BS_CH_GAIN   /* v98 round 4: -3.1 dB on the finer bank (its level as before) */
#ifndef BS_ARCADE_GAIN
#define BS_ARCADE_GAIN 0.69f                   /* (STRINGS' level on an A major chord, host) */
#endif
enum { BS_PAD, BS_BRASS, BS_CHIP, BS_SQUARE };   /* (BS_CHIP: v98 ARCADE, a pad) */
typedef struct {
    uint8_t family;           /* BS_* */
    uint8_t wave;             /* SQUARE: 0 brass, 1 bass, 2 flute */
    uint8_t formant;          /* PAD: the choir's vowel filters */
    float w[8];               /* PAD: 16' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1' */
    float gain;               /* level at LEVEL 50, matched by ear-level measurement (host, fast-play DI) */
} bs_voice;

static const bs_voice BS_VOICES[] = {
    /* PX_SYN_BS_STRINGS */ {BS_PAD, 0, 0, {0.30f, 1.0f, 0.83f, 0.55f, 0.40f, 0.30f, 0.22f, 0.14f}, BS_STR_GAIN},   /* v98: every multiple, ~1/k (a bowed string's saw), not drawbar octaves (it read as an organ) */
    /* PX_SYN_BS_CHOIR   */ {BS_PAD, 0, 1, {0.35f, 1.0f, 0.45f, 0.15f, 0, 0, 0, 0}, BS_CHOIR_GAIN},
    /* PX_SYN_BS_BRASS   */ {BS_BRASS, 0, 0, {0.30f, 1.0f, 0.60f, 0.45f, 0.20f, 0, 0, 0}, 0.759f},
    /* PX_SYN_BS_PIPE    */ {BS_PAD, 0, 0, {0.90f, 0.80f, 0.70f, 0.30f, 0.50f, 0.20f, 0, 0.25f}, 0.556f},
    {0}, {0}, {0}, {0}, {0}, {0},   /* (retired ids PX_SYN_X_BS_TWELVE .. PX_SYN_X_BS_ANALOG: never set up, px_syn_runs) */
    /* PX_SYN_SQ_BRASS   */ {BS_SQUARE, 0, 0, {0}, 0.195f},
    /* PX_SYN_SQ_BASS    */ {BS_SQUARE, 1, 0, {0}, 0.229f},
    /* PX_SYN_SQ_FLUTE   */ {BS_SQUARE, 2, 0, {0}, 0.398f},
};
static inline int bs_index(int t) { return t - PX_SYN_BS_STRINGS; }
/* v98 ARCADE: a polyphonic chip voice on the bank (nothing tracked): each partial's square / pulse made from its own
 * multiples, an octave-flip arpeggio, and a sample-rate and bit crush. WAVE's harmonic amplitudes (a_k, k = 1..6, 8) */
static const bs_voice BS_ARCADE_V = {BS_CHIP, 0, 0, {0}, BS_ARCADE_GAIN};
static const float BS_CHIP_A[3][7] = {
    {1.0f, 0, 0.333f, 0, 0.2f, 0, 0},                          /* square */
    {0.707f, 0.5f, 0.236f, 0, 0.141f, 0.167f, 0},              /* pulse 25 % */
    {0.383f, 0.354f, 0.308f, 0.25f, 0.185f, 0.118f, 0}};       /* pulse 12.5 % */
static inline int px_syn_bs(int t) { return t >= PX_SYN_BS_STRINGS && t <= PX_SYN_BS_ARCADE; }

/* the choir's vowels: three formants (Hz) and their levels */
static const float BS_VOWEL[5][6] = {
    {800, 1150, 2900, 1.0f, 0.50f, 0.10f},   /* AH */
    {450, 800, 2830, 1.0f, 0.35f, 0.08f},    /* OH */
    {325, 700, 2530, 1.0f, 0.25f, 0.05f},    /* OO */
    {400, 1700, 2600, 1.0f, 0.35f, 0.12f},   /* EH */
    {270, 2140, 2950, 1.0f, 0.20f, 0.12f},   /* EE */
};
/* v98: the choir's sections: each register sings its own vowel (basses on the 16', tenors on the 8', sopranos on the upper
 * multiples); VOWEL picks the set: OO-AH-AH, OH-AH-EH, OO-OH-AH, AH-EH-EE, OO-AH-EE (BS_VOWEL rows) */
static const uint8_t BS_CHOIR_SET[5][3] = {{2, 0, 0}, {1, 0, 3}, {2, 1, 0}, {0, 3, 4}, {2, 0, 4}};
static const float BS_STOPS[4][8] = {
    {0.0f, 1.0f, 0.8f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f},
    {0.9f, 0.8f, 0.7f, 0.0f, 0.5f, 0.0f, 0.0f, 0.0f},
    {0.9f, 0.8f, 0.7f, 0.3f, 0.5f, 0.2f, 0.0f, 0.25f},
    {0.5f, 0.7f, 0.6f, 0.5f, 0.6f, 0.4f, 0.3f, 0.45f},
};

/* the bank at 11.025 kHz: PADS mix the drawbars; LEADS pick the lowest band and measure its phase step */
#if BS_FINE
#define BS_NB ERB_P_BANDS
#define BS_BAND erb_pband
#define BS_FC erb_pfc
#else
#define BS_NB ERB_O_BANDS
#define BS_BAND erb_oband
#define BS_FC erb_ofc
#endif
/* v106 efficiency: each band's last harmonic (k fc under 4600 Hz, the test the loop made with a division per band per step), once per
 * rate; and the voice's last harmonic with a weight. The loop stops at the lower of the two: the steps it skips added nothing (their
 * weight is 0, or the band's limit stopped them), so the output is bit-identical (tests/equiv.sh). */
static uint8_t bs_kband[BS_NB];
static float bs_kband_rate;
static PX_HOT float bs_bank(px_engine *e, float x)
{
    px_erb_octave *s = &e->erb_syn;
    px_bsyn *b = &e->bs;
    float y = 0.0f, yl = 0.0f, ym = 0.0f;   /* (y: the upper multiples; yl the 16', ym the 8': the choir's sections) */
    if (bs_kband_rate != erb_rate) {
        for (int i = 0; i < BS_NB; ++i) {
            const float lim = 4600.0f / BS_FC[i];
            int k = 1; while (k < 8 && (float)(k + 1) < lim) ++k;
            bs_kband[i] = (uint8_t)k;
        }
        bs_kband_rate = erb_rate;
    }
    int ktop = 1;                                       /* (k 7 has no weight: k 8 reads w[7]) */
    if (b->w[7] != 0.0f) ktop = 8; else for (int k = 6; k >= 2; --k) if (b->w[k] != 0.0f) { ktop = k; break; }
    for (int i = 0; i < BS_NB; ++i) {
        const px_erb_band *f = &BS_BAND[i];
        const float real = f->b0 * x + s->z1[i].r, imag = s->z1[i].i;
        s->z1[i].r = f->b1.r * x - (f->a1.r * real - f->a1.i * imag) + s->z2[i].r;
        s->z1[i].i = f->b1.i * x - (f->a1.r * imag + f->a1.i * real) + s->z2[i].i;
        s->z2[i].r = f->b2.r * x - (f->a2.r * real - f->a2.i * imag);
        s->z2[i].i = f->b2.i * x - (f->a2.r * imag + f->a2.i * real);
        const float power = real * real + imag * imag + 1e-24f, inv = erb_inverse_root(power), mag = power * inv;
        const float ur = real * inv, ui = imag * inv;
        const float *w = b->w;
        /* 16': |z| cos(arg z / 2) with the sign kept across the negative real axis (erb_bank's octave down) */
        const unsigned negative = imag < 0.0f;
        unsigned phase = s->half_phase[i];
        if (real < 0.0f && (phase & 1) != negative) phase ^= 2;
        s->half_phase[i] = (uint8_t)((phase & 2) | negative);
        if (w[0] != 0.0f) {
            const float hc = 0.5f + 0.5f * ur, sq = hc > 0.0f ? power * hc + 1e-30f : 1e-30f, sub = sq * erb_inverse_root(sq);
            yl += w[0] * 1.45f * ((phase & 2) ? -sub : sub);
        }
        ym += w[1] * real;
        /* harmonics k = 2..8 while k fc stays under the bank's 5.5 kHz limit */
        float pr = ur, pi = ui;
        const int kend = bs_kband[i] < ktop ? bs_kband[i] : ktop;
        for (int k = 2; k <= kend; ++k) {
            const float nr = pr * ur - pi * ui; pi = pr * ui + pi * ur; pr = nr;
            const float wk = k <= 6 ? w[k] : (k == 8 ? w[7] : 0.0f);
            if (wk != 0.0f) y += wk * 0.6f * mag * pr;
        }
    }
    if (b->formant) {                                   /* v98: each section through its own vowel, broad formants (Q 2.5..5: the
                                                          narrow ones rang on each partial in turn, a wah) and a quarter of it plain */
        const float in3[3] = {yl, ym, y};
        float out = 0.0f;
        for (int L = 0; L < 3; ++L) {
            const float v = in3[L];
            out += 0.25f * v + bq_run(&b->cf[3 * L], v) * b->cfg[3 * L] + bq_run(&b->cf[3 * L + 1], v) * b->cfg[3 * L + 1]
                 + bq_run(&b->cf[3 * L + 2], v) * b->cfg[3 * L + 2];
        }
        return out;
    }
    return y + yl + ym;
}

/* the rate chain around bs_bank (erb_octaves2's): 44.1 -> 11.025 kHz and back */
static PX_HOT float bs_chain(px_engine *e, float input)
{
    px_erb_octave *s = &e->erb_syn;
    const unsigned pos = s->pos;
    s->input[pos] = input;
    if ((pos & 1) == 0) {
        const unsigned p2 = s->pos2;
        s->in2[p2] = erb_halfband(s->input, pos, erb_hb);
        if ((p2 & 1) == 0) s->up2[p2] = bs_bank(e, erb_halfband(s->in2, p2, erb_hb));
        s->up[pos] = (p2 & 1) ? s->up2[(p2 - 15) & 31] : 2.0f * erb_halfband(s->up2, p2, erb_hb);
        s->pos2 = (p2 + 1) & 31;
    }
    s->pos = (pos + 1) & 31;
    if (pos & 1) return s->up[(pos - 15) & 31];
    return 2.0f * erb_halfband(s->up, pos, erb_hb);
}

#if PX_WP4_ERB
/* v107: the bank on two cores (WP4's design B for POLY OCTAVE, px_erb_par.h, applied to bs_bank). The bands of bs_bank are independent:
 * each owns its filter state and its half phase, and they meet only in the three sums (yl, ym, y), float additions in band order. So
 * a call runs A (the input half-bands over all samples, the bank's inputs), B (each band over all the call's steps, its terms stored;
 * bands [0, m) on this core, [m, 36) on the second), the sums replayed in the original's order, then C (the output half-bands).
 * Every float operation is bs_bank's on the same operands: the output is bit-identical (tests/engine/bs_par_test.c). The helper's half
 * phases are widened private copies (two cores never write one 32-bit word); a helper that fails leaves whole bands only, and the master
 * finishes from the first one it did not. The scratch is POLY OCTAVE's (px_wp4_job.bst): one bank runs at a time. */
_Static_assert(BS_NB == ERB_L_NB, "the bank synths' split needs the fine bank");
typedef struct {
    px_engine *e;
    int ktop, nsteps;
    float w0, w1, bx[ERB_L_STEPS], bout[ERB_L_STEPS];
    uint32_t hp[BS_NB];
    volatile uint32_t lo, hi, done, tb1;
} bs_l_job;
static bs_l_job px_bs_job;
#ifndef PX_BS_M
#define PX_BS_M 18u
#endif
uint32_t px_bs_m = PX_BS_M;                              /* the first band of the helper's range (adapted below from the clocks) */
static uint32_t bs_l_dsum, bs_l_csum, bs_l_nblk;

/* B: bands [lo, hi) over all the call's steps; helper = 1: the half phases are the private copies, and finished bands are counted */
static __attribute__((noinline)) void bs_l_bands(bs_l_job *j, unsigned lo, unsigned hi, const int helper)
{
    px_engine *const e = j->e;
    px_erb_octave *const s = &e->erb_syn;
    const float *const w = e->bs.w;
    float (*const t)[ERB_L_NB][ERB_L_STEPS] = px_wp4_job.bst;
    const int n = j->nsteps;
    for (unsigned i = lo; i < hi; ++i) {
        const px_erb_band *f = &BS_BAND[i];
        float z1r = s->z1[i].r, z1i = s->z1[i].i, z2r = s->z2[i].r, z2i = s->z2[i].i;
        unsigned phase = helper ? j->hp[i] : s->half_phase[i];
        const int kend = bs_kband[i] < j->ktop ? bs_kband[i] : j->ktop;
        for (int k = 0; k < n; ++k) {
            const float x = j->bx[k];
            const float real = f->b0 * x + z1r, imag = z1i;
            z1r = f->b1.r * x - (f->a1.r * real - f->a1.i * imag) + z2r;
            z1i = f->b1.i * x - (f->a1.r * imag + f->a1.i * real) + z2i;
            z2r = f->b2.r * x - (f->a2.r * real - f->a2.i * imag);
            z2i = f->b2.i * x - (f->a2.r * imag + f->a2.i * real);
            const float power = real * real + imag * imag + 1e-24f, inv = erb_inverse_root(power), mag = power * inv;
            const float ur = real * inv, ui = imag * inv;
            const unsigned negative = imag < 0.0f;
            if (real < 0.0f && (phase & 1) != negative) phase ^= 2;
            if (w[0] != 0.0f) {
                const float hc = 0.5f + 0.5f * ur, sq = hc > 0.0f ? power * hc + 1e-30f : 1e-30f, sub = sq * erb_inverse_root(sq);
                t[0][i][k] = w[0] * 1.45f * ((phase & 2) ? -sub : sub);
            }
            phase = (phase & 2) | negative;
            t[1][i][k] = w[1] * real;
            float pr = ur, pi = ui;
            for (int h = 2; h <= kend; ++h) {
                const float nr = pr * ur - pi * ui; pi = pr * ui + pi * ur; pr = nr;
                const float wk = h <= 6 ? w[h] : (h == 8 ? w[7] : 0.0f);
                if (wk != 0.0f) t[h][i][k] = wk * 0.6f * mag * pr;
            }
        }
        s->z1[i].r = z1r; s->z1[i].i = z1i; s->z2[i].r = z2r; s->z2[i].i = z2i;
        if (helper) { j->hp[i] = phase; j->done = i + 1u - j->lo; } else s->half_phase[i] = (uint8_t)phase;
    }
}
void px_bs_lane_b(uint32_t arg)                          /* on the second core: its range */
{
    (void)arg;
    bs_l_job *const j = &px_bs_job;
    bs_l_bands(j, j->lo, j->hi, 1);
    j->tb1 = px_clock ? px_clock() : 0u;
}
/* the call this path takes: a PAD, BRASS or CHIP voice whose weights cannot change inside the call (no ARP flip) */
static int bs_l_eligible(const px_engine *e)
{
    const px_bsyn *b = &e->bs;
    return b->family <= BS_CHIP && !(b->family == BS_CHIP && b->arp > 0.0f);
}
/* the whole call: wo[k] = bs_chain(e, in[k]) for k < n, or 0 when the single-core path must take it */
static __attribute__((noinline)) int bs_chain_par(px_engine *e, const float *in, float *wo, int n)
{
    if (!px_wp4_on || n <= 0 || n > PX_MAX_BLOCK || !bs_l_eligible(e)) return 0;
    bs_l_job *const j = &px_bs_job;
    px_erb_octave *const s = &e->erb_syn;
    px_bsyn *const b = &e->bs;
    const unsigned pos0 = s->pos, pos20 = s->pos2;
    if (bs_kband_rate != erb_rate) {                      /* (bs_bank's own table, the same test) */
        for (int i = 0; i < BS_NB; ++i) {
            const float lim = 4600.0f / BS_FC[i];
            int k = 1; while (k < 8 && (float)(k + 1) < lim) ++k;
            bs_kband[i] = (uint8_t)k;
        }
        bs_kband_rate = erb_rate;
    }
    int ktop = 1;
    if (b->w[7] != 0.0f) ktop = 8; else for (int k = 6; k >= 2; --k) if (b->w[k] != 0.0f) { ktop = k; break; }
    j->e = e; j->ktop = ktop;
    {                                                     /* A: the input half-bands */
        unsigned pos = s->pos, pos2 = s->pos2;
        int st = 0;
        for (int k = 0; k < n; ++k) {
            s->input[pos] = in[k];
            if ((pos & 1) == 0) {
                const unsigned p2 = pos2;
                s->in2[p2] = erb_halfband(s->input, pos, erb_hb);
                if ((p2 & 1) == 0) j->bx[st++] = erb_halfband(s->in2, p2, erb_hb);
                pos2 = (p2 + 1) & 31;
            }
            pos = (pos + 1) & 31;
        }
        s->pos = pos; s->pos2 = pos2;
        j->nsteps = st;
    }
    /* B: the bands on both cores */
    uint32_t m = px_bs_m;
    if (m > BS_NB) m = BS_NB;
    const uint32_t a0 = px_clock ? px_clock() : 0u;
    int forked = 0;
    if (m < BS_NB) {
        for (unsigned i = m; i < BS_NB; ++i) j->hp[i] = s->half_phase[i];
        j->lo = m; j->hi = BS_NB; j->done = 0; j->tb1 = 0;
        if (px_wp4_fork && px_wp4_fork(px_bs_lane_b, 0u)) forked = 1;
    }
    bs_l_bands(j, 0, m, 0);
    const uint32_t a1 = px_clock ? px_clock() : 0u;
    if (m < BS_NB) {
        unsigned fin = 0;
        if (forked) fin = px_wp4_join() < 0 ? j->done : BS_NB - m;
        if (fin < BS_NB - m) bs_l_bands(j, m + fin, BS_NB, 1);
        for (unsigned i = m; i < BS_NB; ++i) s->half_phase[i] = (uint8_t)j->hp[i];
        if (forked && fin == BS_NB - m && px_clock && j->tb1) {   /* the split's adaptation (px_audio.h wp4_after's rule): the later core gives a band away */
            const uint32_t tm = a1 - a0, th = j->tb1 - a0;
            bs_l_dsum += th - tm;
            bs_l_csum += tm / (m ? m : 1u) + th / (BS_NB - m);
            if (++bs_l_nblk >= 16u) {
                int32_t step = (int32_t)bs_l_dsum / (int32_t)(bs_l_csum ? bs_l_csum : 1u);
                if (step > 3) step = 3; else if (step < -3) step = -3;
                int32_t nm = (int32_t)m + step;
                if (nm < 2) nm = 2; else if (nm > (int32_t)BS_NB - 2) nm = (int32_t)BS_NB - 2;
                px_bs_m = (uint32_t)nm;
                bs_l_dsum = bs_l_csum = bs_l_nblk = 0;
            }
        }
    }
    /* the sums, in bs_bank's order (band by band within a step), then its closing expression */
    {
        const float (*const t)[ERB_L_NB][ERB_L_STEPS] = (const float (*)[ERB_L_NB][ERB_L_STEPS])px_wp4_job.bst;
        const float *const w = b->w;
        for (int k = 0; k < j->nsteps; ++k) {
            float y = 0.0f, yl = 0.0f, ym = 0.0f;
            for (int i = 0; i < BS_NB; ++i) {
                if (w[0] != 0.0f) yl += t[0][i][k];
                ym += t[1][i][k];
                const int kend = bs_kband[i] < ktop ? bs_kband[i] : ktop;
                for (int h = 2; h <= kend; ++h) {
                    const float wk = h <= 6 ? w[h] : (h == 8 ? w[7] : 0.0f);
                    if (wk != 0.0f) y += t[h][i][k];
                }
            }
            float r;
            if (b->formant) {
                const float in3[3] = {yl, ym, y};
                float out = 0.0f;
                for (int L = 0; L < 3; ++L) {
                    const float v = in3[L];
                    out += 0.25f * v + bq_run(&b->cf[3 * L], v) * b->cfg[3 * L] + bq_run(&b->cf[3 * L + 1], v) * b->cfg[3 * L + 1]
                         + bq_run(&b->cf[3 * L + 2], v) * b->cfg[3 * L + 2];
                }
                r = out;
            } else r = y + yl + ym;
            j->bout[k] = r;
        }
    }
    {                                                     /* C: the output half-bands */
        unsigned pos = pos0, pos2 = pos20;
        int st = 0;
        for (int k = 0; k < n; ++k) {
            if ((pos & 1) == 0) {
                const unsigned p2 = pos2;
                if ((p2 & 1) == 0) s->up2[p2] = j->bout[st++];
                s->up[pos] = (p2 & 1) ? s->up2[(p2 - 15) & 31] : 2.0f * erb_halfband(s->up2, p2, erb_hb);
                pos2 = (p2 + 1) & 31;
            }
            wo[k] = (pos & 1) ? s->up[(pos - 15) & 31] : 2.0f * erb_halfband(s->up, pos, erb_hb);
            pos = (pos + 1) & 31;
        }
    }
    return 1;
}
#endif

/* a state-variable low-pass (Chamberlin, twice per sample for stability up to ~8 kHz) */
static inline float bs_svf(px_bsyn *b, float x, float hz, float damp)
{
    const float w = PI_F * hz * (1.0f / 88200.0f);
    float f = 2.0f * w * (1.0f - w * w * (1.0f / 6.0f)); if (f > 0.9f) f = 0.9f;   /* 2 sin(w), w small */
    for (int r = 0; r < 2; ++r) {
        const float hp = x - b->lo - damp * b->bp;
        b->bp += f * hp; b->lo += f * b->bp;
    }
    return b->lo;
}

static void bs_setup(px_engine *e, int t, const uint8_t *q)
{
    px_bsyn *b = &e->bs;
    const int octave_mix = t == PX_SYN_BS_STRINGS_OCT || t == PX_SYN_BS_CHOIR_OCT;
    if (octave_mix) t = t == PX_SYN_BS_STRINGS_OCT ? PX_SYN_BS_STRINGS : PX_SYN_BS_CHOIR;
    const bs_voice *v = t == PX_SYN_BS_ARCADE ? &BS_ARCADE_V : &BS_VOICES[bs_index(t)];
    const float k0 = f01(q[0]), k1 = f01(q[1]), k2 = f01(q[2]), k3 = f01(q[3]), k4 = f01(q[4]);
    b->family = v->family; b->wave = v->wave; b->formant = v->formant;
    memcpy(b->w, v->w, sizeof b->w);
    const float sr = e->sr;
    b->lvl = v->gain * 2.0f * (k4 < 0.5f ? 4.0f * k4 * k4 : db2lin(12.0f * (k4 - 0.5f)));
    b->tone_hz = 600.0f + 7000.0f * k0 * k0;
    b->att = onepole_k(sr, 0.004f + 0.9f * k1 * k1);           /* ATTACK 4 ms .. 0.9 s */
    b->rel = onepole_k(sr, 0.03f + 2.5f * k2 * k2);            /* RELEASE 30 ms .. 2.5 s */
    b->chorus = octave_mix ? 0.5f : k3;
    if (octave_mix) {
        /* Scale only the existing octave down and octave up weights.
         * This runs on edits, so the audio loop has the same work at 50–100%. */
        b->w[0] *= 2.0f * k3;
        b->w[2] *= 2.0f * k3;
    }
    if (t == PX_SYN_BS_CHOIR) {
        const uint8_t *set = BS_CHOIR_SET[q[0] * 5 / 101];
        erb_prepare(e);
        for (int L = 0; L < 3; ++L)                            /* at the bank's rate (11.025 kHz: every formant under 3 kHz) */
            for (int j = 0; j < 3; ++j) {
                bq_bandpass(&b->cf[3 * L + j], erb_rate, BS_VOWEL[set[L]][j], 2.5f + 1.25f * (float)j);
                b->cfg[3 * L + j] = BS_VOWEL[set[L]][3 + j] * 1.6f;
            }
        b->tone_hz = 7000.0f;
    }
    if (t == PX_SYN_BS_PIPE) {                                 /* STOPS, SWELL, RELEASE, TONE */
        memcpy(b->w, BS_STOPS[q[0] * 4 / 101], sizeof b->w);
        b->tone_hz = 900.0f + 6000.0f * k3 * k3;
        b->chorus = 0.0f;
    }
    if (t == PX_SYN_BS_BRASS) b->att = onepole_k(sr, 0.01f + 0.2f * k1);   /* BITE: how fast the section speaks */
    if (v->family == BS_CHIP) {                                /* WAVE, ARP, CRUSH, RELEASE, LEVEL */
        const float *a = BS_CHIP_A[q[0] * 3 / 101];
        /* w: 8' = a1, the k-th (k = 2..6, 8) = a_k / 0.6 (bs_bank's harmonic scale); the arpeggio's upper step: k -> 2k */
        float wa[8] = {0, a[0], a[1] / 0.6f, a[2] / 0.6f, a[3] / 0.6f, a[4] / 0.6f, a[5] / 0.6f, 0};
        float wb[8] = {0, 0, a[0] / 0.6f, 0, a[1] / 0.6f, 0, a[2] / 0.6f, a[3] / 0.6f};
        memcpy(b->w, wa, sizeof wa); memcpy(b->wa, wa, sizeof wa); memcpy(b->wb, wb, sizeof wb);
        b->arp = q[1] == 0 ? 0.0f : 2.0f * (6.0f + 18.0f * k1);   /* ARP: an octave flip 6..24 times a second (0: off) */
        b->crush_hz = 22050.0f * powf(0.18f, k2);              /* CRUSH: 22 kHz, 16 steps .. 4 kHz, 3 bits */
        b->crush_q = k2 < 0.02f ? 0.0f : powf(2.0f, 7.0f - 5.0f * k2);
        b->att = onepole_k(sr, 0.003f);
        b->rel = onepole_k(sr, 0.02f + 1.2f * k3 * k3);        /* RELEASE 20 ms .. 1.2 s */
        b->tone_hz = 12000.0f; b->chorus = 0.0f;
        b->lvl = v->gain * 2.0f * (k4 < 0.5f ? 4.0f * k4 * k4 : db2lin(12.0f * (k4 - 0.5f)));
    }
    if (v->family == BS_SQUARE) {                              /* CUTOFF, RESONANCE, ENVELOPE, SUB, LEVEL */
        b->cut = 120.0f + 5000.0f * k0 * k0;
        b->damp = 1.6f - 1.45f * k1;
        b->envamt = k2;
        b->sub = k3;
        b->att = onepole_k(sr, 0.0015f);
        b->rel = onepole_k(sr, 0.15f);
        bq_lowpass(&b->sqlp, sr, 700.0f, 0.7f);
    }
    erb_prepare(e);
}

static void bs_reset(px_engine *e)
{
    memset(&e->erb_syn, 0, sizeof e->erb_syn);
    const float lvl = e->bs.lvl;
    memset(&e->bs, 0, sizeof e->bs);
    e->bs.lvl = lvl; e->bs.since = 1 << 20;   /* (the first pick counts) */ e->bs.sqprev = -1.0f; e->bs.sqff = 1.0f;
}

/* over a block: the SYN input in, the synth out (no guitar unless the type mixes some in) */
static void bs_run(px_engine *e, int t, float *xb, int n, float strim)
{
    px_bsyn *b = &e->bs;
    const float sr = e->sr;
#if PX_WP4_ERB
    static float wv[PX_MAX_BLOCK];                       /* v107: the bank's output for the whole call, from both cores (static: not on CPU1's 2.8 KB stack) */
    const int par = bs_chain_par(e, xb, wv, n);
#else
    const int par = 0; float *const wv = xb;
#endif
    for (int k = 0; k < n; ++k) {
        const float x = xb[k], a = x < 0.0f ? -x : x;
        /* the guitar's own envelopes: fast / slow (picks), the recent peak (the gate closes 22 dB under it) */
        b->fast += (a - b->fast) * 0.0224f; b->slow += (a - b->slow) * 0.0011f;
        b->peak = b->fast > b->peak ? b->fast : b->peak * 0.99995f;
        const int pick = b->fast > 1.8f * b->slow && b->fast > 2e-3f && b->since > 2646;
        if (pick) { b->since = 0; b->hit = 1.0f; }
        if (b->since < (1 << 30)) b->since++;
        const int open = b->fast > 1.5e-3f && b->fast > 0.08f * b->peak;
        float y = 0.0f;
        if (b->family <= BS_CHIP) {
            float w = par ? wv[k] : bs_chain(e, x);
            /* hold: the wet levelled by a slow follower (an organ / bowed tone does not decay as a string does) */
            const float wa = w < 0.0f ? -w : w;
            b->agc += (wa - b->agc) * (wa > b->agc ? 0.004f : 0.0003f);
            float g = 0.12f / (b->agc + 0.02f); if (g > 6.0f) g = 6.0f;
            const float target = (open ? 1.0f : 0.0f);
            b->env += (target - b->env) * (target > b->env ? b->att : b->rel);
            if (b->family == BS_BRASS) {               /* the section speaks: brightness opens on the attack, then settles */
                b->hit *= 0.99993f;
                const float c = b->tone_hz * (0.5f + 0.5f * b->env) * (1.0f + 1.5f * b->hit);
                w = bs_svf(b, px_tanh(w * g * 1.5f), c, 0.9f) * 0.8f; g = 1.0f;
            }
            y = w * g * b->env;
            if (b->family == BS_CHIP) {
                if (b->arp > 0.0f) {                   /* the octave flip: the base and the octave-up weights in turn */
                    b->lfo += b->arp / sr;
                    if (b->lfo >= 1.0f) { b->lfo -= 1.0f; b->subff = b->subff > 0.0f ? -1.0f : 1.0f; memcpy(b->w, b->subff > 0.0f ? b->wb : b->wa, sizeof b->w); }
                }
                if (b->crush_q > 0.0f) {               /* sample and hold, then the steps */
                    b->hph += b->crush_hz / sr;
                    b->tagc += ((y < 0.0f ? -y : y) - b->tagc) * 0.0005f;   /* the steps sized to the voice's level (3 x its mean): 3 bits still sound */
                    if (b->hph >= 1.0f) {
                        b->hph -= 1.0f;
                        const float fs = 3.0f * b->tagc + 1e-4f, v = y / fs * b->crush_q;
                        b->hold = (float)(int)(v + (v >= 0.0f ? 0.5f : -0.5f)) / b->crush_q * fs;
                    }
                    y = b->hold;
                }
            }
        } else {                                         /* SQUARE family: the original Square's crossings */
            b->env += (a - b->env) * (a > b->env ? b->att : b->rel);
            const float s = bq_run(&b->sqlp, x), h = b->env * 0.1f;
            if (b->sqprev <= 0.0f && s > h) { b->sqprev = 1.0f; b->sqff = -b->sqff; }
            else if (b->sqprev > 0.0f && s < -h) b->sqprev = -1.0f;
            float osc = b->sqprev + b->sub * b->sqff;
            b->hit *= 0.9997f;
            float lvl = b->env * 6.0f; lvl = lvl / (1.0f + lvl);
            if (b->wave == 2) {                          /* flute: the square rounded by a leaky integrator, levelled, a breath */
                b->tri += (osc - b->tri) * 0.03f;
                b->tagc += (px_abs(b->tri) - b->tagc) * 0.001f;
                osc = b->tri / (b->tagc + 0.05f) * 0.5f;
                /* the breath: all of it on ENVELOPE (0 = a clean note), a soft puff on the pick and a little under the note,
                 * the noise darkened by a one-pole (~1.8 kHz) so it reads as air, not hiss */
                b->noise = b->noise * 1664525u + 1013904223u;
                b->nlp += (((float)(int32_t)b->noise * (1.0f / 2147483648.0f)) - b->nlp) * 0.25f;
                osc += b->nlp * 0.12f * b->envamt * (0.25f + 0.75f * b->hit * b->hit);
            }
            const float base = b->wave == 1 ? b->cut * 0.4f : b->cut;
            const float c = base * (1.0f + (b->wave == 1 ? 3.0f : 8.0f) * b->envamt * (b->wave == 0 ? b->hit + 0.3f * lvl : lvl));
            y = bs_svf(b, osc, c > 12000.0f ? 12000.0f : c, b->damp) * lvl * 0.5f;
            if (b->wave == 0) y += 0.15f * x;            /* a little guitar through, for the pick */
        }
        b->lp += (y - b->lp) * (b->family <= BS_CHIP ? opk(sr, b->tone_hz) : 1.0f);
        y = b->lp;
        /* CHORUS (pads): three moving taps 7..20 ms */
        if (b->chorus > 0.0f && b->family <= BS_BRASS) {
            b->cbuf[b->cw & (BS_CHORUS_N - 1)] = y;
            float acc = 0.0f;
            for (int j = 0; j < 3; ++j) {
                b->cph[j] += (0.23f + 0.17f * (float)j) / sr; if (b->cph[j] >= 1.0f) b->cph[j] -= 1.0f;
                const float d = (7.0f + 4.0f * (float)j + 4.0f * lfo_tri(b->cph[j])) * 0.001f * sr;
                const int di = (int)d; const float fr = d - (float)di;
                const float d0 = b->cbuf[(b->cw - di) & (BS_CHORUS_N - 1)], d1 = b->cbuf[(b->cw - di - 1) & (BS_CHORUS_N - 1)];
                acc += d0 + fr * (d1 - d0);
            }
            b->cw++;
            y = y * (1.0f - 0.5f * b->chorus) + acc * 0.33f * b->chorus;
        }
        xb[k] = y * b->lvl * strim;
    }
}
