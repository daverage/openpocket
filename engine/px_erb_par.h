/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket WP4 design B: the ERB bank of POLY OCTAVE (the preset "POLY OCTAVES": POLY OCTAVE 2's bank, erb_bank_t with SPLIT = 1)
 * run by two cores. Research flag PX_WP4_ERB, default 0: nothing here is compiled into the release; included by px_erb.h.
 * Design and measurements: docs/research/WP4-IMPLEMENTATION.md.
 *
 * What is independent, and what is not (erb_bank_t, the 36-band layout, 16 bank steps per 64-sample call):
 *   - A, the input half-bands (44.1 -> 11.025 kHz) and C, the output half-bands, read and write disjoint rings and the bank never feeds
 *     back into its own input within a call (the voices' levels change only in px_tick), so a call can run A over all its samples, the
 *     bank over all its steps, then C. Same operations, same operands, another interleaving. Serial, on the master.
 *   - Inside the bank every band owns its filter state (z1, z2), its smoothed levels (up_env, low_env), phase (half_phase, quarter): the
 *     bands are independent EXCEPT through (1) pog_weights: a band's +1 weight (pg1/pg2) is refreshed every sixth step from its own and its
 *     two neighbours' up_env of the step before; (2) the RANGE gate (range < 36: the factory preset's cut): gate_on, which weights the -1
 *     of every band, is a function of ALL bands' low_env two steps back (the lowest sounding band, the loudest band); (3) the sums over
 *     bands (raised, lowered, lowered2), float additions in band order.
 *   So the bank runs as two parallel passes with a short serial piece between them, each pass split by bands:
 *     B1  per band, own recursion only: the filter, power, 1/|z| (erb_inverse_root), up_env, low_env. Stores every step's real, imag, power,
 *         inverse root, up_env and low_env (the history).                                                    [two cores]
 *     --  master: the gate's sequence (gate_on per step) from the low_env history, in the original's order. [one core, 16 x 36 compares]
 *     B2  per band: pg1/pg2 refresh from the history (neighbours included: B1 is complete), the +1 term, the -1 and -24 terms with the
 *         gate's weight, phase and quarter. Lane A adds into the sums, the helper's lane stores its terms.     [two cores]
 *     --  master: the helper's terms added to the sums in band order, then the closing expression and the voicing filters (pog_bq).
 *   Every float operation is the single-core bank's, on the same operands, so the output is bit-identical for every split m
 *   (tests/engine/wp4_erb_test.c). The helper's range works on private copies of the byte state (half_phase, quarter: two cores never
 *   write one 32-bit word) and writes each band back when the band is finished, so a helper that dies leaves whole bands only and the
 *   master finishes from the first unfinished band.
 * Supported now: POLY OCTAVE 2 / POLYOCT HQ at CHARACTER 0 (pog.on, up_stab, no 2', 2 2/3', 8', no onset path, no lowest-note selection).
 * Anything else takes the single-core path.
 */
#pragma once
#if !PX_WP4_ERB
#error "px_erb_par.h is the WP4 flag's"
#endif
#if defined(ERB_HOST_EXPERIMENTS) || defined(PX_LOWEST_HOST) || defined(PX_LOWSIG_HOST) || ERB_UP_GEO
#error "PX_WP4_ERB supports the pedal's bank only (no host experiment hooks, no ERB_UP_GEO)"
#endif

#define ERB_L_STEPS 17                                  /* a 64-sample call has 16 bank steps */
#define ERB_L_NB ERB_P_BANDS                            /* 36 */
_Static_assert(ERB_P_BANDS == PX_WP4_BANDS, "px_dsp.h PX_WP4_BANDS");
#ifndef PX_WP4_M
#define PX_WP4_M 14u                                    /* the first band of the helper's range at the start (the firmware adapts it) */
#endif
enum { ERB_H_R, ERB_H_I, ERB_H_PW, ERB_H_IV, ERB_H_UE, ERB_H_HE, ERB_H_N };       /* the history: real, imag, power, 1/|z| factor, up_env, low_env */
enum { ERB_T_R1, ERB_T_R2, ERB_T_L, ERB_T_L2, ERB_T_N };                           /* the helper's terms: the +1's two adds, the -1, the -24 */
#define ERB_BS_NT 9                                     /* v107: the bank synth's terms per band and step (px_banksyn.h) */
_Static_assert(ERB_BS_NT <= ERB_H_N + ERB_T_N, "the bank synth's terms fit the history's room");

typedef struct {
    px_erb_octave *st;
    float range, up, down, down2, dsq;
    uint32_t gate, nsteps, use_down, use_down2, pk0, phase;
    float bx[ERB_L_STEPS], bout[ERB_L_STEPS], gon[ERB_L_STEPS];
    float acc[3][ERB_L_STEPS];                          /* the sums: raised, lowered, lowered2 */
    float ue0[ERB_L_NB];                                /* up_env at the call's start (the first refresh reads it) */
    union {                                             /* v107: one block's scratch, shared with the bank synths' split (px_banksyn.h): one bank runs at a time */
        struct {
            float h[ERB_H_N][ERB_L_NB][ERB_L_STEPS];
            float t[ERB_T_N][ERB_L_NB][ERB_L_STEPS];
        };
        float bst[ERB_BS_NT][ERB_L_NB][ERB_L_STEPS];    /* the bank synth's terms: the 16', the 8', the harmonics 2..8 */
    };
    uint32_t hp[ERB_L_NB], qt[ERB_L_NB];                /* the helper's byte state, widened */
    volatile uint32_t lo, hi, done;                     /* the helper's range, and how many of its bands are finished (in this pass) */
    volatile uint32_t tb0, tb1;                         /* the helper's clock at the start and end of its pass (px_clock; 0 on the host) */
} erb_l_job;
static erb_l_job px_wp4_job PX_POOL_TAIL(wp4job);
px_wp4_stat_t px_wp4_stat;
#if PX_WP4_CHECK
/* The on-device parity check (a research image, never the timing image): every PX_WP4_CHK_EVERY-th call, CPU0 copies the bank's state and
 * input before the call and keeps the output and a hash of the state after it; CPU1 then runs the ORIGINAL single-core bank (erb_octaves,
 * on the copy) over the same 64 samples and compares every output word and the final state, bit for bit. A mismatch is a number in E3. */
#ifndef PX_WP4_CHK_EVERY
#define PX_WP4_CHK_EVERY 64u
#endif
#define PX_WP4_CHK_DISCARD 0xFFFFFFFFu
typedef struct {
    px_erb_octave st;                                   /* the single-core bank's copy of the state as the call found it */
    float in[PX_MAX_BLOCK], out[PX_MAX_BLOCK];
    float up, down, range;
    const px_engine *e;
    uint32_t n, pogsum, post, calls;
    uint32_t armed, posted;                             /* the master's own: a sample is in flight or its verdict unread; it is handed to the second core (cleared by the master after its join) */
    uint32_t have, result;                              /* the second core's: written before the job ends, read by the master after the join */
} px_wp4_chk_t;
static px_wp4_chk_t px_wp4_chk PX_POOL_TAIL(wp4chk);
px_erb_octave *const px_wp4_shadow_st = &px_wp4_chk.st;
static uint32_t erb_l_hash(const void *p, size_t bytes)
{
    const uint32_t *w = (const uint32_t *)p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < bytes / 4u; i++) h = (h ^ w[i]) * 16777619u;
    return h;
}
static uint32_t erb_l_cfg(const px_engine *e) { return erb_l_hash(&e->pog, sizeof e->pog) ^ (uint32_t)e->up_stab; }
static inline uint32_t erb_l_bits(float f) { union { float f; uint32_t u; } v = { .f = f }; return v.u; }
void px_wp4_check_lane(uint32_t arg)                    /* on the second core */
{
    (void)arg;
    px_wp4_chk_t *const c = &px_wp4_chk;
    float o[PX_MAX_BLOCK];
    for (uint32_t k = 0; k < c->n; ++k) o[k] = erb_octaves(c->e, &c->st, c->in[k], c->up, c->down, c->range);
    uint32_t bad = 0;
    for (uint32_t k = 0; k < c->n; ++k) bad += erb_l_bits(o[k]) != erb_l_bits(c->out[k]);
    if (erb_l_hash(&c->st, sizeof c->st) != c->post) bad |= 1u << 16;
    c->result = erb_l_cfg(c->e) != c->pogsum ? PX_WP4_CHK_DISCARD : bad;   /* (a knob change under it: the voicing differs, not a verdict) */
    c->have = 1;
}
int px_wp4_chk_pending(void) { return (int)px_wp4_chk.posted; }
void px_wp4_chk_drop(void) { px_wp4_chk.posted = px_wp4_chk.armed = 0; }                 /* the job was dropped (CPU1 retired) */
int px_wp4_chk_take(uint32_t *r)
{
    if (!px_wp4_chk.have) return 0;
    px_wp4_chk.have = 0; px_wp4_chk.posted = 0; px_wp4_chk.armed = 0;
    *r = px_wp4_chk.result;
    return 1;
}
static int erb_l_chk_begin(const px_engine *e, const px_erb_octave *s, const float *in, int n, float up, float down, float range)
{
    px_wp4_chk_t *const c = &px_wp4_chk;
    if (++c->calls % PX_WP4_CHK_EVERY || c->armed) return 0;
    c->st = *s;
    for (int k = 0; k < n; ++k) c->in[k] = in[k];
    c->e = e; c->n = (uint32_t)n; c->up = up; c->down = down; c->range = range;
    c->pogsum = erb_l_cfg(e);
    return 1;
}
static void erb_l_chk_end(const float *out, int n, const px_erb_octave *s)
{
    px_wp4_chk_t *const c = &px_wp4_chk;
    for (int k = 0; k < n; ++k) c->out[k] = out[k];
#ifdef PX_WP4_TEST_TAMPER                                /* (the host test: the checker must see this) */
    c->out[3] += 1e-6f;
#endif
    c->post = erb_l_hash(s, sizeof *s);
    c->armed = 1;
    if (px_wp4_fork && px_wp4_fork(px_wp4_check_lane, 0u)) c->posted = 1;
    else { c->result = PX_WP4_CHK_DISCARD; c->have = 1; }   /* (CPU1 busy or retired: no verdict; the master takes it) */
}
#endif

/* the firmware's hands: post a function to the second core (1 = taken) and wait for it (0 = done, < 0 = it failed). Both none on the host:
 * the master then runs both ranges itself, one after the other (the same code, so the host tests cover it) */
int (*px_wp4_fork)(void (*fn)(uint32_t), uint32_t arg);
int (*px_wp4_join)(void);
uint32_t px_wp4_m = PX_WP4_M;
#ifndef PX_WP4_ON_DEFAULT
#define PX_WP4_ON_DEFAULT 0                              /* (a host build can run every harness in the two-range mode: -DPX_WP4_ON_DEFAULT=1) */
#endif
int px_wp4_on = PX_WP4_ON_DEFAULT;                       /* set by the caller that runs the engine as the master (the firmware, a block at a time; the host test) */

/* B1: bands [lo, hi) over all the call's steps. helper = 1: the second core's (counts its finished bands in j->done) */
static __attribute__((noinline)) void erb_l_b1(erb_l_job *j, unsigned lo, unsigned hi, const int helper)
{
    px_erb_octave *const s = j->st;
    const int n = (int)j->nsteps, gate = (int)j->gate;
    for (unsigned i = lo; i < hi; ++i) {
        const px_erb_band *const b = &erb_pband[i];
        float z1r = s->z1[i].r, z1i = s->z1[i].i, z2r = s->z2[i].r, z2i = s->z2[i].i, ue = s->up_env[i], he = s->low_env[i];
        for (int k = 0; k < n; ++k) {
            const float x = j->bx[k];
            const float real = b->b0 * x + z1r;
            const float imag = z1i;
            z1r = b->b1.r * x - (b->a1.r * real - b->a1.i * imag) + z2r;
            z1i = b->b1.i * x - (b->a1.r * imag + b->a1.i * real) + z2i;
            z2r = b->b2.r * x - (b->a2.r * real - b->a2.i * imag);
            z2i = b->b2.i * x - (b->a2.r * imag + b->a2.i * real);
            const float rr = real * real, ii = imag * imag, power = rr + ii + 1e-24f;
            const float inv = erb_inverse_root(power);
            const float lvl = power * inv, prev = ue;
            ue += (lvl - prev) * (lvl > prev ? ERB_UP_ATTACK : ERB_UP_RELEASE);
            j->h[ERB_H_R][i][k] = real; j->h[ERB_H_I][i][k] = imag; j->h[ERB_H_PW][i][k] = power; j->h[ERB_H_IV][i][k] = inv;
            j->h[ERB_H_UE][i][k] = ue;
            if (gate) { he += (lvl - he) * POLY2_GATE_ENV; j->h[ERB_H_HE][i][k] = he; }
        }
        s->z1[i].r = z1r; s->z1[i].i = z1i; s->z2[i].r = z2r; s->z2[i].i = z2i; s->up_env[i] = ue;
        if (gate) s->low_env[i] = he;
        if (helper) j->done = i + 1u - j->lo;
    }
}

/* B2: bands [lo, hi) over all the call's steps. store = 1: the second core's range (its terms stored, byte state private) */
static __attribute__((noinline)) void erb_l_b2(erb_l_job *j, unsigned lo, unsigned hi, const int store)
{
    px_erb_octave *const s = j->st;
    const int n = (int)j->nsteps, gate = (int)j->gate, use_down = (int)j->use_down, use_down2 = (int)j->use_down2;
    for (unsigned i = lo; i < hi; ++i) {
        const float floor2 = erb_p_floor2[i], weight0 = j->range + 0.5f - (float)i;
        const float tw = weight0 < 0.0f ? 0.0f : weight0 > 1.0f ? 1.0f : weight0;
        float pg1 = s->pg1[i], pg2 = s->pg2[i];
        unsigned phase = store ? j->hp[i] : s->half_phase[i], quarter = store ? j->qt[i] : s->quarter[i];
        unsigned at = j->pk0;                                   /* the first of the six bands pog_weights refreshes at step k */
        for (int k = 0; k < n; ++k, at = (at + 6u) % ERB_L_NB) {
            if ((i >= at ? i - at : i + ERB_L_NB - at) < 6u) {  /* this band is among them: from its and its neighbours' up_env of the step before */
                const float l = i > 0 ? (k ? j->h[ERB_H_UE][i - 1][k - 1] : j->ue0[i - 1]) : 0.0f;
                const float r = i + 1 < ERB_L_NB ? (k ? j->h[ERB_H_UE][i + 1][k - 1] : j->ue0[i + 1]) : 0.0f;
                const float nbv = l > r ? l : r, u = k ? j->h[ERB_H_UE][i][k - 1] : j->ue0[i];
                float gp = 1.0f;
                if (nbv > 1e-6f && u < POG_PK_HI * nbv)
                    gp = u <= POG_PK_LO * nbv ? 0.0f : (u - POG_PK_LO * nbv) * erb_inverse_root(nbv * nbv) * (1.0f / (POG_PK_HI - POG_PK_LO));
                pg1 = gp * erb_p_w1[i]; pg2 = gp * erb_p_w2[i];
            }
            const float real = j->h[ERB_H_R][i][k], imag = j->h[ERB_H_I][i][k], power = j->h[ERB_H_PW][i][k], inv = j->h[ERB_H_IV][i][k];
            const float rr = real * real, ii = imag * imag;
            const float lvl = power * inv;
            float w = j->h[ERB_H_UE][i][k] * ERB_UP_TRIM;
            if (w > ERB_UP_CAP * lvl) w = ERB_UP_CAP * lvl;
            const float c2 = (rr - ii) * inv * inv;
            const float t1 = w * c2;
            const float t2 = w * c2 * (pg1 - 1.0f);
            const unsigned negative = imag < 0.0f;
            if (real < 0.0f && (phase & 1) != negative) quarter = (quarter + (negative ? 1 : 3)) & 3;
            float tl2 = 0.0f;
            int has2 = 0;
            if (use_down2 && floor2 > 0.0f) {
                const unsigned kq = quarter;
                const float hc = 0.5f + 0.5f * real * inv;
                const float hh = hc > 0.0f ? hc * erb_inverse_root(hc + 1e-30f) : 0.0f;
                const float qc = 0.5f + 0.5f * ((kq & 1) ? -hh : hh);
                const float qa = qc > 0.0f ? qc * erb_inverse_root(qc + 1e-30f) : 0.0f;
                const float sign = kq == 0 ? 1.0f : kq == 2 ? -1.0f : ((kq == 1) == (negative != 0) ? 1.0f : -1.0f);
                tl2 = power * inv * sign * qa * floor2;
                has2 = 1;
            }
            if (real < 0.0f && (phase & 1) != negative) phase ^= 2;
            phase = (phase & 2) | negative;
            float weight = weight0;
            if (gate) weight = tw + j->gon[k] * (1.0f - tw);
            float tl = 0.0f;
            int hasl = 0;
            if (use_down && weight > 0.0f) {
                const float half_cosine_squared = 0.5f + 0.5f * real * inv;
                const float squared = half_cosine_squared > 0.0f ? power * half_cosine_squared + 1e-30f : 1e-30f;
                float sample = squared * erb_inverse_root(squared);
                sample *= 1.0f + j->dsq * (1.0f - half_cosine_squared);
                if (weight < 1.0f) sample *= weight;
                tl = (phase & 2) ? -sample : sample;
                hasl = 1;
            }
            if (store) {
                j->t[ERB_T_R1][i][k] = t1; j->t[ERB_T_R2][i][k] = t2; j->t[ERB_T_L][i][k] = tl; j->t[ERB_T_L2][i][k] = tl2;
            } else {
                j->acc[0][k] += t1;
                j->acc[0][k] += t2;
                if (hasl) j->acc[1][k] += tl;
                if (has2) j->acc[2][k] += tl2;
            }
        }
        s->pg1[i] = pg1; s->pg2[i] = pg2;
        if (store) { j->hp[i] = phase; j->qt[i] = quarter; j->done = i + 1u - j->lo; }
        else { s->half_phase[i] = (uint8_t)phase; s->quarter[i] = (uint8_t)quarter; }
    }
}
static void erb_l_helper(uint32_t arg)                  /* on the second core: its range of bands, in the pass the job names (px_wp4_lane_b) */
{
    (void)arg;
    erb_l_job *const j = &px_wp4_job;                    /* (the one job: a 32-bit argument cannot carry a host pointer) */
    j->tb0 = px_clock ? px_clock() : 0u;
    if (j->phase == 0) erb_l_b1(j, j->lo, j->hi, 1); else erb_l_b2(j, j->lo, j->hi, 1);
    j->tb1 = px_clock ? px_clock() : 0u;
}
void px_wp4_lane_b(uint32_t arg) { erb_l_helper(arg); }

/* one pass: the master's range [0, m) and the helper's [m, nb), the join; the master finishes whatever the helper did not */
static __attribute__((noinline)) void erb_l_pass(erb_l_job *j, unsigned m, const int phase)
{
    const unsigned nb = ERB_L_NB;
    j->phase = (uint32_t)phase;
    j->tb0 = j->tb1 = 0u;
    px_wp4_stat.a0[phase] = px_clock ? px_clock() : 0u;
    int forked = 0;
    if (m < nb) {
        if (phase) for (unsigned i = m; i < nb; ++i) { j->hp[i] = j->st->half_phase[i]; j->qt[i] = j->st->quarter[i]; }
        j->lo = m; j->hi = nb; j->done = 0;
        if (px_wp4_fork && px_wp4_fork(px_wp4_lane_b, 0u)) { forked = 1; px_wp4_stat.posted++; }
    }
    if (phase) erb_l_b2(j, 0, m, 0); else erb_l_b1(j, 0, m, 0);
    px_wp4_stat.a1[phase] = px_clock ? px_clock() : 0u;
    unsigned fin = 0;
    if (m < nb) {
        if (forked) fin = px_wp4_join() < 0 ? j->done : nb - m;
        px_wp4_stat.j1[phase] = px_clock ? px_clock() : 0u;
        if (fin < nb - m) {
            px_wp4_stat.fell++;
            if (phase) erb_l_b2(j, m + fin, nb, 1); else erb_l_b1(j, m + fin, nb, 0);
        }
    } else px_wp4_stat.j1[phase] = px_wp4_stat.a1[phase];
    px_wp4_stat.b0[phase] = j->tb0; px_wp4_stat.b1[phase] = j->tb1;
}

/* the voices this path carries, and the bank not at rest: the same conditions, in one place, for the engine's pitch_run and the firmware */
static int erb_l_eligible(const px_engine *e, const px_erb_octave *s, float up, float down)
{
    if (!e->pog.on || s != &e->erb_pitch || !e->up_stab || s->low_sel != 0.0f) return 0;
    if (e->pog.h3 * up != 0.0f || e->pog.h1 * up != 0.0f || e->pog.h4 * up + e->pog.o2 != 0.0f) return 0;   /* no 2', 2 2/3', 8' */
    if (s->up3 != 0.0f || s->mid8 != 0.0f) return 0;                                                         /* (the bank's idle test reads them) */
    if (e->pog.tr > 0.0f || e->pog.hx > 0.0f) return 0;                                                      /* (the onset path: pitch_run's own) */
    return up != 0.0f || down != 0.0f || s->down2 != 0.0f || s->pog_o2 != 0.0f;                              /* (else erb_octaves2's idle path) */
}

/* the whole call, or 0 when the single-core path must take it */
static __attribute__((noinline)) int erb_octaves_par(const px_engine *e, px_erb_octave *s, const float *in, float *out, int n, float up, float down, float range_in)
{
    if (n <= 0 || n > PX_MAX_BLOCK || !erb_l_eligible(e, s, up, down)) return 0;
    erb_l_job *const j = &px_wp4_job;
    const unsigned pos0 = s->pos, pos20 = s->pos2;
#if PX_WP4_CHECK
    const int chk = erb_l_chk_begin(e, s, in, n, up, down, range_in);
#endif
    const float rng = e->pog.ranged ? range_in : (float)ERB_P_BANDS;
    j->st = s; j->range = rng; j->up = up; j->down = down; j->down2 = s->down2; j->dsq = e->pog.dsq;
    j->gate = rng < (float)ERB_P_BANDS; j->use_down = down != 0.0f; j->use_down2 = s->down2 != 0.0f;
    s->idle = 0;
    s->up3 = e->pog.h3 * up; s->mid8 = e->pog.h1 * up; s->pog_dsq = e->pog.dsq;     /* (what erb_bank sets before each step) */
    /* A: the input half-bands over all samples; the bank's inputs */
    {
        unsigned pos = s->pos, pos2 = s->pos2;
        uint32_t st = 0;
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
        px_wp4_stat.ns = st;
    }
    const uint32_t ns = j->nsteps;
    uint32_t m = px_wp4_m;
    if (m > ERB_L_NB) m = ERB_L_NB;
    px_wp4_stat.calls++;
    j->pk0 = s->pk_i;
    for (unsigned i = 0; i < ERB_L_NB; ++i) j->ue0[i] = s->up_env[i];
    for (int k = 0; k < 3; ++k) for (uint32_t t = 0; t < ns; ++t) j->acc[k][t] = 0.0f;
    /* B1, then the gate's sequence (the master: gate_on of every step, from the history of every band's low_env) */
    erb_l_pass(j, m, 0);
    if (j->gate) {
        float gate_on = s->gate_on, gate_top = s->gate_top;
        int gate_low = s->gate_low;
        for (uint32_t k = 0; k < ns; ++k) {
            j->gon[k] = gate_on;
            float top_next = 0.0f;
            int low_next = -1;
            for (unsigned i = 0; i < ERB_L_NB; ++i) {
                const float he = j->h[ERB_H_HE][i][k];
                top_next = he > top_next ? he : top_next;
                if (low_next < 0 && he > POLY2_GATE_SENSE * gate_top) low_next = (int)i;
            }
            const float kept = gate_low >= 0 && (float)gate_low < rng ? 1.0f : 0.0f;
            gate_on += (kept - gate_on) * POLY2_GATE_FADE;
            gate_top = top_next; gate_low = low_next;
        }
        s->gate_on = gate_on; s->gate_top = gate_top; s->gate_low = gate_low;
    }
    /* B2, then the sums: the helper's terms in band order after the master's range, the closing expression, the voicing */
    erb_l_pass(j, m, 1);
    if (m < ERB_L_NB) {
        for (unsigned i = m; i < ERB_L_NB; ++i) { s->half_phase[i] = (uint8_t)j->hp[i]; s->quarter[i] = (uint8_t)j->qt[i]; }
        for (unsigned i = m; i < ERB_L_NB; ++i)
            for (uint32_t k = 0; k < ns; ++k) {
                j->acc[0][k] += j->t[ERB_T_R1][i][k];
                j->acc[0][k] += j->t[ERB_T_R2][i][k];
                if (j->use_down) j->acc[1][k] += j->t[ERB_T_L][i][k];
                if (j->use_down2) j->acc[2][k] += j->t[ERB_T_L2][i][k];
            }
    }
    s->pk_i = (uint8_t)((j->pk0 + 6u * ns) % ERB_L_NB);
    {
        const float up2 = 0.0f, raised2 = 0.0f, raised3 = 0.0f, mid8w = 0.0f, mid8 = 0.0f, up3 = 0.0f, down2 = j->down2;
        for (uint32_t k = 0; k < ns; ++k) {
            const float raised = j->acc[0][k], lowered = j->acc[1][k], lowered2 = j->acc[2][k];
            float upo = up * raised * ERB_GAIN_UP + up2 * raised2 * ERB_GAIN_UP2 + up3 * raised3 * 0.55f + mid8w * mid8;
            const float dn = down * lowered * ERB_GAIN_DOWN + down2 * lowered2 * ERB_GAIN_DOWN2;
            upo = pog_bq(e->pog.eq[2], s->pog_z[2], pog_bq(e->pog.eq[1], s->pog_z[1], pog_bq(e->pog.eq[0], s->pog_z[0], upo)));
            const float lo = pog_bq(e->pog.eq[4], s->pog_z[4], pog_bq(e->pog.eq[3], s->pog_z[3], dn)) * e->pog.dtrim;
            j->bout[k] = (upo + lo) * e->pog.trim;
        }
    }
    px_wp4_stat.end = px_clock ? px_clock() : 0u;
    /* C: the output half-bands over all samples */
    {
        unsigned pos = pos0, pos2 = pos20;
        uint32_t st = 0;
        for (int k = 0; k < n; ++k) {
            if ((pos & 1) == 0) {
                const unsigned p2 = pos2;
                if ((p2 & 1) == 0) s->up2[p2] = j->bout[st++];
                s->up[pos] = (p2 & 1) ? s->up2[(p2 - 15) & 31] : 2.0f * erb_halfband(s->up2, p2, erb_hb);
                pos2 = (p2 + 1) & 31;
            }
            out[k] = (pos & 1) ? s->up[(pos - 15) & 31] : 2.0f * erb_halfband(s->up, pos, erb_hb);
            pos = (pos + 1) & 31;
        }
    }
#if PX_WP4_CHECK
    if (chk) erb_l_chk_end(out, n, s);
#endif
    return 1;
}

/* v107: OCT FUZZ's bank (DRIVE, e->ofz.erb: erb_octaves on the 26-band layout, no gate, no POG, no 2' / -24 / 2 2/3' / 8') on two cores, as above.
 * Its bands are independent; they meet only in the sums (raised, lowered, mid8), float additions in band order. One pass: each band over
 * all the call's steps, its three terms stored; the sums replayed in order; the closing expression as erb_bank_t's. Bit for bit the
 * single-core erb_octaves (tests/engine/ofz_par_test.c). Its scratch is the bank synths' and POLY OCTAVE's (px_wp4_job.bst): one bank at a time. */
_Static_assert(ERB_O_BANDS <= ERB_L_NB, "OCT FUZZ's bank fits the scratch");
enum { EO_T_UP, EO_T_DN, EO_T_M8 };
typedef struct {
    px_erb_octave *st;
    int nsteps, use_down;
    float range, bx[ERB_L_STEPS], bout[ERB_L_STEPS];
    uint32_t hp[ERB_O_BANDS], qt[ERB_O_BANDS];
    volatile uint32_t lo, hi, done, tb1;
} eo_l_job;
static eo_l_job px_eo_job;
#ifndef PX_EO_M
#define PX_EO_M 13u
#endif
uint32_t px_eo_m = PX_EO_M;
static uint32_t eo_l_dsum, eo_l_csum, eo_l_nblk;
static __attribute__((noinline)) void eo_l_bands(eo_l_job *j, unsigned lo, unsigned hi, const int helper)
{
    px_erb_octave *const s = j->st;
    float (*const t)[ERB_L_NB][ERB_L_STEPS] = px_wp4_job.bst;
    const int n = j->nsteps, use_down = j->use_down;
    const float range = j->range;
    for (unsigned i = lo; i < hi; ++i) {
        const px_erb_band *b = &erb_oband[i];
        float z1r = s->z1[i].r, z1i = s->z1[i].i, z2r = s->z2[i].r, z2i = s->z2[i].i;
        unsigned phase = helper ? j->hp[i] : s->half_phase[i], quarter = helper ? j->qt[i] : s->quarter[i];
        const float weight = range + 0.5f - (float)i;
        for (int k = 0; k < n; ++k) {
            const float x = j->bx[k];
            const float real = b->b0 * x + z1r;
            const float imag = z1i;
            z1r = b->b1.r * x - (b->a1.r * real - b->a1.i * imag) + z2r;
            z1i = b->b1.i * x - (b->a1.r * imag + b->a1.i * real) + z2i;
            z2r = b->b2.r * x - (b->a2.r * real - b->a2.i * imag);
            z2i = b->b2.i * x - (b->a2.r * imag + b->a2.i * real);
            const float rr = real * real, ii = imag * imag, power = rr + ii + 1e-24f;
            const float inv = erb_inverse_root(power);
            t[EO_T_UP][i][k] = (rr - ii) * inv;
            t[EO_T_M8][i][k] = real;
            const unsigned negative = imag < 0.0f;
            if (real < 0.0f && (phase & 1) != negative) quarter = (quarter + (negative ? 1 : 3)) & 3;
            if (real < 0.0f && (phase & 1) != negative) phase ^= 2;
            phase = (phase & 2) | negative;
            if (use_down && weight > 0.0f) {
                const float half_cosine_squared = 0.5f + 0.5f * real * inv;
                const float squared = half_cosine_squared > 0.0f ? power * half_cosine_squared + 1e-30f : 1e-30f;
                float sample = squared * erb_inverse_root(squared);
                if (weight < 1.0f) sample *= weight;
                t[EO_T_DN][i][k] = (phase & 2) ? -sample : sample;
            }
        }
        s->z1[i].r = z1r; s->z1[i].i = z1i; s->z2[i].r = z2r; s->z2[i].i = z2i;
        if (helper) { j->hp[i] = phase; j->qt[i] = quarter; j->done = i + 1u - j->lo; }
        else { s->half_phase[i] = (uint8_t)phase; s->quarter[i] = (uint8_t)quarter; }
    }
}
void px_eo_lane_b(uint32_t arg)
{
    (void)arg;
    eo_l_job *const j = &px_eo_job;
    eo_l_bands(j, j->lo, j->hi, 1);
    j->tb1 = px_clock ? px_clock() : 0u;
}
static int eo_l_eligible(const px_erb_octave *s, float up, float down)
{
    if (s->low_sel != 0.0f || s->up3 != 0.0f || s->down2 != 0.0f || s->mid8 != 0.0f || s->pog_o2 != 0.0f) return 0;
    return up != 0.0f || down != 0.0f;                   /* (else erb_octaves2's idle path) */
}
/* out[k] = erb_octaves(e, s, in[k], up, down, range) for k < n (s: a bank erb_bank sends down the plain path), or 0 for the single-core path */
static __attribute__((noinline)) int eo_octaves_par(px_erb_octave *s, const float *in, float *out, int n, float up, float down, float range)
{
    if (!px_wp4_on || n <= 0 || n > PX_MAX_BLOCK || !eo_l_eligible(s, up, down)) return 0;
    eo_l_job *const j = &px_eo_job;
    const unsigned pos0 = s->pos, pos20 = s->pos2;
    s->idle = 0;
    j->st = s; j->range = range; j->use_down = down != 0.0f;
    {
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
    const unsigned nb = ERB_O_BANDS;
    uint32_t m = px_eo_m;
    if (m > nb) m = nb;
    const uint32_t a0 = px_clock ? px_clock() : 0u;
    int forked = 0;
    if (m < nb) {
        for (unsigned i = m; i < nb; ++i) { j->hp[i] = s->half_phase[i]; j->qt[i] = s->quarter[i]; }
        j->lo = m; j->hi = nb; j->done = 0; j->tb1 = 0;
        if (px_wp4_fork && px_wp4_fork(px_eo_lane_b, 0u)) forked = 1;
    }
    eo_l_bands(j, 0, m, 0);
    const uint32_t a1 = px_clock ? px_clock() : 0u;
    if (m < nb) {
        unsigned fin = 0;
        if (forked) fin = px_wp4_join() < 0 ? j->done : nb - m;
        if (fin < nb - m) eo_l_bands(j, m + fin, nb, 1);
        for (unsigned i = m; i < nb; ++i) { s->half_phase[i] = (uint8_t)j->hp[i]; s->quarter[i] = (uint8_t)j->qt[i]; }
        if (forked && fin == nb - m && px_clock && j->tb1) {   /* the split's adaptation (px_audio.h wp4_after's rule) */
            const uint32_t tm = a1 - a0, th = j->tb1 - a0;
            eo_l_dsum += th - tm;
            eo_l_csum += tm / (m ? m : 1u) + th / (nb - m);
            if (++eo_l_nblk >= 16u) {
                int32_t step = (int32_t)eo_l_dsum / (int32_t)(eo_l_csum ? eo_l_csum : 1u);
                if (step > 3) step = 3; else if (step < -3) step = -3;
                int32_t nm = (int32_t)m + step;
                if (nm < 2) nm = 2; else if (nm > (int32_t)nb - 2) nm = (int32_t)nb - 2;
                px_eo_m = (uint32_t)nm;
                eo_l_dsum = eo_l_csum = eo_l_nblk = 0;
            }
        }
    }
    {                                                     /* the sums in erb_bank_t's order, then its closing expression (FULL = 0) */
        const float (*const t)[ERB_L_NB][ERB_L_STEPS] = (const float (*)[ERB_L_NB][ERB_L_STEPS])px_wp4_job.bst;
        const float up2 = 0.0f, raised2 = 0.0f, lowered2 = 0.0f, raised3 = 0.0f, down2 = s->down2, up3 = s->up3, mid8w = s->mid8;
        for (int k = 0; k < j->nsteps; ++k) {
            float raised = 0.0f, lowered = 0.0f, mid8 = 0.0f;
            for (unsigned i = 0; i < nb; ++i) {
                raised += t[EO_T_UP][i][k];
                mid8 += t[EO_T_M8][i][k];
                if (j->use_down && range + 0.5f - (float)i > 0.0f) lowered += t[EO_T_DN][i][k];
            }
            j->bout[k] = up * raised * ERB_GAIN_UP + down * lowered * ERB_GAIN_DOWN + up2 * raised2 * ERB_GAIN_UP2
                       + down2 * lowered2 * ERB_GAIN_DOWN2 + up3 * raised3 * 0.55f + mid8w * mid8;
        }
    }
    {
        unsigned pos = pos0, pos2 = pos20;
        int st = 0;
        for (int k = 0; k < n; ++k) {
            if ((pos & 1) == 0) {
                const unsigned p2 = pos2;
                if ((p2 & 1) == 0) s->up2[p2] = j->bout[st++];
                s->up[pos] = (p2 & 1) ? s->up2[(p2 - 15) & 31] : 2.0f * erb_halfband(s->up2, p2, erb_hb);
                pos2 = (p2 + 1) & 31;
            }
            out[k] = (pos & 1) ? s->up[(pos - 15) & 31] : 2.0f * erb_halfband(s->up, pos, erb_hb);
            pos = (pos + 1) & 31;
        }
    }
    return 1;
}
