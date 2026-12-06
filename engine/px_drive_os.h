/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket engine: the clippers, the x2/x4 half-band oversampling and the 12AX7 triode stage.
 * v98: split out of px_dsp.c, which includes it at this point (one translation unit, as before): it uses px_dsp.c's tools
 * above the include and is not a header to include anywhere else. */
#pragma once
#ifndef OP_C2PROBE
#define OP_C2PROBE 0
#endif
#if OP_C2PROBE   /* WP4 probe: a second caller (px_c2p_drive_chunk) must not change how the production clipper is compiled: these stay inlined into drive_buffer, as with one caller */
#define C2P_INL inline __attribute__((always_inline))
#else
#define C2P_INL
#endif
/* Reduced two-stage germanium fuzz voicing. The biased stages clip at
 * different levels. Coupling and bandwidth are set around this shared core. */
static inline float fuzz_face_clip(float input)
{
    const float first = px_tanh(0.82f * input + 0.22f) - px_tanh(0.22f);
    return px_tanh(4.1f * first - 0.32f) + px_tanh(0.32f);
}

PX_AINL static inline float clip_run(const px_drive_state *state, float d, const int clip)
{
    float a, y;
    switch (clip) {
    case CL_SOFT: return px_tanh(d);
    case CL_ASYM: return px_tanh(d + state->bias) - state->off;
    case CL_HARD:
        a = px_abs(d); y = a < 0.7f ? a : 1.0f - 0.09f / (a - 0.4f);
        return d < 0.0f ? -y : y;
    case CL_GE: return d / (1.0f + px_abs(d));
    case CL_LED:
        a = px_abs(d); y = a >= 1.0f ? 1.0f : a * (1.5f - 0.5f * a * a);
        return d < 0.0f ? -y : y;
    case CL_MOS:
        a = px_abs(d); y = a < 0.7f ? a : 1.0f - 0.09f / (a - 0.4f);
        return 0.5f * (px_tanh(d) + (d < 0.0f ? -y : y));
    case CL_MUFF:                                      /* two cascaded clipping stages */
        d = px_tanh(d) * 3.0f;
        a = px_abs(d); y = a < 0.7f ? a : 1.0f - 0.09f / (a - 0.4f);
        return d < 0.0f ? -y : y;
    case CL_FUZZ:                                      /* starved transistor: asymmetric, optional gate */
        if (state->gate > 0.0f) { a = px_abs(d); if (a < state->gate) d *= a / state->gate; }
        d += state->bias;
        return d >= 0.0f ? px_tanh(d) : 0.7f * px_tanh(1.4f * d);
    case CL_OCTA:                                      /* full-wave rectifier: octave up, then fuzz */
        a = px_abs(d); y = a < 0.7f ? a : 1.0f - 0.09f / (a - 0.4f);
        return 0.7f * px_tanh(1.5f * a) + 0.3f * (d < 0.0f ? -y : y);
    case CL_FUZZ_FACE: return fuzz_face_clip(d);
    default: return px_tanh(d * 0.4f) * 2.5f;          /* clean boost */
    }
}
static inline float drive_pre(px_drive_state *state, float x)   /* base rate */
{
    x = bq_run(&state->hp, x);
    if (state->pre & 2) x = bq_run(&state->lp, x);
    if (state->pre & 4) x = bq_run(&state->mid, x);
    if (state->pre & 1) x = x * state->shelf_lo + bq_run(&state->shelf, x);
    return x;
}
/* ---- v38: oversampling by polyphase IIR half-band filters (as the stock firmware does: two all-pass branches, each
 * section y = c (x - y1) + x1, one multiply; the branches run at the lower rate). x4 = two x2 stages: stage 1 (44.1 <->
 * 88.2 kHz) passes 0..20 kHz and stops 24.1..44.1 kHz by 78 dB with 6 sections; stage 2 (88.2 <-> 176.4 kHz) has 20..68.2
 * kHz to turn and does it with 2 sections (66 dB). Coefficients: Laurent de Soras' design (HIIR), tools/halfband.py. The
 * 4th-order Butterworth filters of v37 stopped 24..30 kHz by only 6..13 dB: that much of what the clipping made up there
 * came back down as aliasing. */
static const float HB1[6] = {0.062889286f, 0.224015205f, 0.424695820f, 0.616864442f, 0.782113520f, 0.927573355f};
static const float HB2[2] = {0.132097462f, 0.574998436f};
#ifndef PX_HALF_HB
#define PX_HALF_HB 1                                   /* v98 (default: the delay and the reverb may change, POLY OCTAVE HQ may not): 1 = the delay and the reverb go to and from their
                                                          half rate through HB1 (78 dB from 12 kHz) instead of the pair's average
                                                          and the linear step back up (as the stock: what is above 11 kHz folds
                                                          down into the repeats and the tail) */
#endif
/* one sample through a branch of HB1: sections c[0], c[2], c[4] (even, state [0..2]) or c[1], c[3], c[5] (odd, [3..5]) */
static inline float hb1_tick(px_hb *s, int odd, float a)
{
    float *x = s->x + 3 * odd, *y = s->y + 3 * odd, t;
    t = (a - y[0]) * HB1[odd] + x[0];     x[0] = a; y[0] = t; a = t;
    t = (a - y[1]) * HB1[2 + odd] + x[1]; x[1] = a; y[1] = t; a = t;
    t = (a - y[2]) * HB1[4 + odd] + x[2]; x[2] = a; y[2] = t;
    return t;
}
/* One branch at a time (each branch is a chain of its own: 3 sections in stage 1, 1 in stage 2), so that its state and
 * coefficients stay in registers through the loop (on the pedal the FPU works in the 16 general registers) */
static void hb_br3(float *xs, float *ys, float c0, float c1, float c2, const float *in, float *out, int n)
{   /* out[2i] (stride 2) = the branch on in[2i] (stride 2): x2 up and down both take every other sample */
    float x0 = xs[0], x1 = xs[1], x2 = xs[2], y0 = ys[0], y1 = ys[1], y2 = ys[2];
    for (int i = 0; i < n; i++) {
        float a = in[2 * i], t;
        t = (a - y0) * c0 + x0; x0 = a; y0 = t; a = t;
        t = (a - y1) * c1 + x1; x1 = a; y1 = t; a = t;
        t = (a - y2) * c2 + x2; x2 = a; y2 = t;
        out[2 * i] = t;
    }
    xs[0] = x0; xs[1] = x1; xs[2] = x2; ys[0] = y0; ys[1] = y1; ys[2] = y2;
}
#ifndef PX_HB_BR1_UNROLL
#define PX_HB_BR1_UNROLL 1                             /* O1: two samples per pass (the same operations in the same order, so the same bits: tests/equiv.c, protected.sh, pitch_qa
                                                          --bit-exact); 0 = the one-sample loop alone, the reference path the tests also build */
#endif
static void hb_br1(float *xs, float *ys, float c0, const float *in, float *out, int n)
{
    float x0 = xs[0], y0 = ys[0];
#if PX_HB_BR1_UNROLL
    for (; n >= 2; n -= 2) {
        const float a = in[0];
        const float t = (a - y0) * c0 + x0;
        out[0] = t;
        x0 = in[2];
        y0 = (x0 - t) * c0 + a;
        out[2] = y0;
        in += 4;
        out += 4;
    }
#endif
    for (int i = 0; i < n; i++) {
        float a = in[2 * i], t = (a - y0) * c0 + x0;
        x0 = a; y0 = t;
        out[2 * i] = t;
    }
    xs[0] = x0; ys[0] = y0;
}
/* x2 up: in[n] -> out[2n]: the even branch (coefficients 0, 2, 4) makes out[2i], the odd one out[2i + 1], both from in[i]
 * (state: s->x/y[0..2] the even branch, [3..5] the odd one); x2 down: in[2i + 1] through the even branch, in[2i] through
 * the odd one, out[i] = their mean. The stride-2 reads and writes go through px_os_d. */
static float px_os_d[4 * PX_MAX_BLOCK] PX_POOL_TAIL(px_os_d);
static void hb1_up(px_hb *s, const float *in, float *out, int n, float *d)
{
    for (int i = 0; i < n; i++) d[2 * i] = in[i];
    hb_br3(s->x, s->y, HB1[0], HB1[2], HB1[4], d, out, n);
    hb_br3(s->x + 3, s->y + 3, HB1[1], HB1[3], HB1[5], d, out + 1, n);
}
static void hb1_down(px_hb *s, const float *in, float *out, int n, float *d)
{
    hb_br3(s->x, s->y, HB1[0], HB1[2], HB1[4], in + 1, d, n);
    hb_br3(s->x + 3, s->y + 3, HB1[1], HB1[3], HB1[5], in, d + 1, n);
    for (int i = 0; i < n; i++) out[i] = 0.5f * (d[2 * i] + d[2 * i + 1]);
}
static void hb2_up(px_hb *s, const float *in, float *out, int n, float *d)
{
    for (int i = 0; i < n; i++) d[2 * i] = in[i];
    hb_br1(s->x, s->y, HB2[0], d, out, n);
    hb_br1(s->x + 1, s->y + 1, HB2[1], d, out + 1, n);
}
static void hb2_down(px_hb *s, const float *in, float *out, int n, float *d)
{
    hb_br1(s->x, s->y, HB2[0], in + 1, d, n);
    hb_br1(s->x + 1, s->y + 1, HB2[1], in, d + 1, n);
    for (int i = 0; i < n; i++) out[i] = 0.5f * (d[2 * i] + d[2 * i + 1]);
}
#undef HB_SEC
static float px_os_m[2 * PX_MAX_BLOCK] PX_LO(px_os_m);                /* (stage 1 <-> 2) */
static C2P_INL void os_up(px_hb *st, const float *in, float *out, int n, int os, float *middle, float *exchange)   /* os 2 or 4: st[0] stage 1, st[1] stage 2 */
{
    if (os == 2) { hb1_up(&st[0], in, out, n, exchange); return; }
    hb1_up(&st[0], in, middle, n, exchange);
    hb2_up(&st[1], middle, out, 2 * n, exchange);
}
static C2P_INL void os_down(px_hb *st, const float *in, float *out, int n, int os, float *middle, float *exchange)   /* st[2] stage 2, st[3] stage 1 */
{
    if (os == 2) { hb1_down(&st[3], in, out, n, exchange); return; }
    hb2_down(&st[2], in, middle, 2 * n, exchange);
    hb1_down(&st[3], middle, out, n, exchange);
}

/* the clipper over n oversampled samples in place, stage by stage; the anti-denormal offset follows the base-rate
 * sample (os samples each) */
static float px_os_t[PX_OVERSAMPLE * PX_MAX_BLOCK] PX_LO(px_os_t),
             px_os_u[PX_OVERSAMPLE * PX_MAX_BLOCK] PX_LO(px_os_u);

static inline float triode_lookup(const float *table, unsigned last, float minimum, float steps, float volts)
{
    const float index = (volts - minimum) * steps;
    if (!(index > 0.0f)) return table[0];
    if (index >= (float)last) return table[last];
    const unsigned i = (unsigned)index;
    return table[i] + (index - (float)i) * (table[i + 1] - table[i]);
}

static inline float triode_grid_current(float volts)
{
    if (volts <= PXT_GRID_TAIL_MIN)
        return triode_lookup(PXT_GRID, sizeof PXT_GRID / sizeof *PXT_GRID - 1, PXT_GRID_MIN, PXT_TABLE_STEPS, volts);
    const unsigned last = sizeof PXT_GRID_TAIL / sizeof *PXT_GRID_TAIL - 1;
    if (volts > PXT_GRID_TAIL_MAX)
        return PXT_GRID_TAIL[last] + (volts - PXT_GRID_TAIL_MAX) * PXT_GRID_TAIL_SLOPE;
    return triode_lookup(PXT_GRID_TAIL, last, PXT_GRID_TAIL_MIN, PXT_GRID_TAIL_STEPS, volts);
}

typedef struct { float plate, cathode; } triode_currents;

static inline triode_currents triode_load_line(float vin, float vk)
{
    const float ig = triode_grid_current(vin - vk);
    const float vg = vin - PXT_STOPPER * ig;
    const float effective = vg - PXT_GRID_FACTOR * vk + PXT_SUPPLY_TERM + PXT_PLATE_FEEDBACK * ig;
    const float ik = triode_lookup(PXT_CATHODE, sizeof PXT_CATHODE / sizeof *PXT_CATHODE - 1,
                                   PXT_CATHODE_MIN, PXT_TABLE_STEPS, effective);
    const float ia = ik - ig;
    /* The measured fit loses accuracy below 20 V plate-to-cathode. From that point,
     * roll off excess current with a continuous slope toward the available load-line
     * current. Charge the cathode with the corrected plate current plus grid current.
     */
    const float knee_v = 20.0f;
    const float knee_current = (PXT_SUPPLY - vk - knee_v) / PXT_PLATE_KOHM;
    if (ia > knee_current) {
        const float excess = ia - knee_current;
        const float plate = knee_current + excess / (1.0f + (PXT_PLATE_KOHM / knee_v) * excess);
        return (triode_currents){plate, plate + ig};
    }
    return (triode_currents){ia, ik};
}

/* Common-cathode 12AX7, 250 V / 100k plate, 1.5k || 2.2uF cathode and 33k grid stopper.
 * The tables solve the plate and grid load lines from Dempwolf & Zölzer (DAFx 2011).
 * Integrate the cathode capacitor with current held over each 2x sample. A 22 ms output
 * coupling time constant represents a high-impedance load. DRIVE raises the 4 V per
 * engine unit input scale by up to 24 dB. Reciprocal makeup matches small-signal
 * gain and the output polarity is corrected. The half-band pair filters the stage's
 * correction to the dry signal.
 */
static __attribute__((noinline)) void triode_block(px_engine *e, float *samples, int n)
{
    const float drive = e->triode.drive, makeup = PXT_PLATE_SCALE / drive;
    hb1_up(&e->triode.up, samples, px_os_u, n, px_os_d);
    {   /* v98: the state in locals through the loop */
        float cathode_v = e->triode.cathode_v, output_dc = e->triode.output_dc;
        const float cathode_step = e->triode.cathode_step, dc_step = e->triode.dc_step;
        for (int i = 0; i < 2 * n; ++i) {
            const float x = px_os_u[i], vin = drive * x, vk = cathode_v;
            const triode_currents current = triode_load_line(vin, vk);
            cathode_v += cathode_step * (PXT_CATHODE_KOHM * current.cathode - vk);
            const float wet = (current.plate - PXT_PLATE_IDLE) * makeup;
            output_dc += dc_step * (wet - output_dc);
            px_os_u[i] = wet - output_dc - x;
        }
        e->triode.cathode_v = cathode_v; e->triode.output_dc = output_dc;
    }
    hb1_down(&e->triode.down, px_os_u, px_os_t, n, px_os_d);
    const float level = e->triode.level;
    if (e->triode.mix == 1.0f && e->run.valve_on) {
        for (int i = 0; i < n; ++i) samples[i] = (samples[i] + px_os_t[i]) * level;
        return;
    }
    const float goal = e->run.valve_on ? 1.0f : 0.0f;
    const float delta = (goal ? 1.0f : -1.0f) / (0.02f * e->sr);
    for (int i = 0; i < n; ++i) {
        float mix = e->triode.mix + delta;
        e->triode.mix = mix < 0.0f ? 0.0f : mix > 1.0f ? 1.0f : mix;
        samples[i] += e->triode.mix * ((samples[i] + px_os_t[i]) * level - samples[i]);
    }
}

/* v98: one loop per clipper (the switch was taken at every oversampled sample), the state in locals, a shift for i / os */
#define DRIVE_CLIP_LOOP(CL) for (int i = 0; i < n; i++) {                                              \
        const float dn = ((i >> sh) & 1) ? 1e-15f : -1e-15f;                                           \
        float d = clip_run(&cs, u[i] * gain, CL) + dn;                                                 \
        if (dcb) { dcs += (d - dcs) * dck; d -= dcs; }                                                 \
        t[i] = d;                                                                                      \
    } break
static C2P_INL void drive_block(px_drive_state *state, float *u, int n, int os, float *t, float *h)   /* (static buffers: off the interrupt's stack) */
{
    const px_drive_state cs = *state;                  /* (the clippers only read it) */
    const float gain = state->gain, dck = state->dck;
    const int dcb = state->dcb, sh = os == 4 ? 2 : os == 2 ? 1 : 0;
    float dcs = state->dcs;
    switch (state->clip) {
    case CL_SOFT: DRIVE_CLIP_LOOP(CL_SOFT);
    case CL_ASYM: DRIVE_CLIP_LOOP(CL_ASYM);
    case CL_HARD: DRIVE_CLIP_LOOP(CL_HARD);
    case CL_GE: DRIVE_CLIP_LOOP(CL_GE);
    case CL_LED: DRIVE_CLIP_LOOP(CL_LED);
    case CL_MOS: DRIVE_CLIP_LOOP(CL_MOS);
    case CL_MUFF: DRIVE_CLIP_LOOP(CL_MUFF);
    case CL_FUZZ: DRIVE_CLIP_LOOP(CL_FUZZ);
    case CL_OCTA: DRIVE_CLIP_LOOP(CL_OCTA);
    case CL_FUZZ_FACE: DRIVE_CLIP_LOOP(CL_FUZZ_FACE);
    default: DRIVE_CLIP_LOOP(-1);
    }
    state->dcs = dcs;
    if (state->tm == TM_MUFF) {
        memcpy(h, t, (unsigned)n * sizeof(float));
        bq_block(&state->t1, t, n);
        bq_block(&state->t2, h, n);
        for (int i = 0; i < n; i++) t[i] = t[i] + (h[i] - t[i]) * state->mix;
    } else if (state->np & 2) {
        bq_block2(&state->t1, &state->t2, t, n);
    } else bq_block(&state->t1, t, n);
    if (state->np & 4) bq_block(&state->t3, t, n);
    for (int i = 0; i < n; i++) u[i] = t[i] * state->level + u[i] * state->blend;
}
/* POLY OCT FUZZ's clipper over a block, oversampled (shares px_os_* with VALVE) */
static __attribute__((noinline)) void drive_buffer(px_drive_state *state, px_hb *filters, float *samples, int n, int os)
{
    float *up = px_os_u, *tone = px_os_t, *middle = px_os_m, *exchange = px_os_d;
    for (int i = 0; i < n; ++i) samples[i] = drive_pre(state, samples[i]);
    os_up(filters, samples, up, n, os, middle, exchange);
    drive_block(state, up, os * n, os, tone, exchange);
    os_down(filters, up, samples, n, os, middle, exchange);
}

/* v98: the pitch shifters', the shimmer's and the modulation's rings are 16-bit, PX_RG_Q a unit (+-2.0), as the delay */
#define PX_RG_Q 16384.0f
static inline int16_t rg_q(float v)                    /* rounded, clamped */
{
    v = v * PX_RG_Q + (v >= 0.0f ? 0.5f : -0.5f);
    if (v > 32767.0f) v = 32767.0f; else if (v < -32767.0f) v = -32767.0f;
    return (int16_t)v;
}
