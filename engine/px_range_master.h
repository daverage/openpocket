/* SPDX-License-Identifier: GPL-3.0-or-later */
/* RANGE MASTER. The Ebers–Moll equations coupled to the trapezoidal pickup,
 * input capacitor and emitter network are reduced to one monotonic root.
 * The bounded solve uses diode inverses and a bracket, with the previous
 * operating point kept in the circuit states. The calibrated response and
 * output loading run at the audio rate. */
#ifndef PX_RANGE_MASTER_H
#define PX_RANGE_MASTER_H
#include "px_range_master_table.h"

#define PXRM_VT .02585f
#define PXRM_IS 1.8e-9f
#define PXRM_MAX_STEPS 8
#define PXRM_STEP_TOLERANCE 1e-5f
/* In voltage-drop units, U and V are the forward and reverse exponential
 * currents times their respective Thevenin resistances. The remaining
 * unknown W satisfies W + k*V(Q + l*U(W)) = P. */
typedef struct { float inv_A, inv_D, k, l, kl, ap, dp, log_a, log_d; } pxrm_ports;
typedef struct { float ib, ic; } pxrm_currents;
/* z is positive and normal. Reducing the mantissa to [sqrt(.5), sqrt(2)]
 * keeps (m-1)/(m+1) within +/-0.172 for the odd log series. */
static inline float pxrm_positive_log(float z)
{
    union { float f; uint32_t u; } bits = {.f = z};
    int exponent = (int)(bits.u >> 23) - 127;
    bits.u = (bits.u & 0x7fffffu) | 0x3f800000u;
    float m = bits.f;
    if (m > 1.41421356f) {
        m *= 0.5f;
        ++exponent;
    }
    const float x = (m - 1.0f) / (m + 1.0f), x2 = x * x;
    return (float)exponent * .69314718056f
        + 2.0f * x * (1.0f + x2 * (1.0f / 3.0f + x2 * (1.0f / 5.0f + x2 * (1.0f / 7.0f))));
}

static inline float pxrm_hermite(float t, const float *left, const float *right, float slope_scale)
{
    const float u = 1.0f - t, d = right[0] - left[0];
    const float m0 = left[1], m1 = right[1] * slope_scale;
    return left[0] + t * (m0 + t * (d * (1.0f + 2.0f * u) - (1.0f + u) * m0 - u * m1));
}

/* The large-argument table only stores the slowly varying correction x-z. */
static inline float pxrm_drop(float z)
{
    if (z < -12.0f) return (float)PXRM_VT * pxp_exp_table(z);
    if (z >= 20.0f) {
        if (z >= 16384.0f) {
            const float log_z = pxrm_positive_log(z);
            return (float)PXRM_VT * (z - log_z + log_z / z);
        }
        const union { float f; uint32_t u; } bits = {.f = z};
        const unsigned i = (bits.u >> 19) - (131u << 4);
        const float t = (float)(bits.u & 0x7ffffu) * (1.0f / 524288.0f);
        const float slope_scale = (i & 15u) == 15 && i < 159 ? .5f : 1.0f;
        return (float)PXRM_VT * (z + pxrm_hermite(t, pxrm_omega_correction[i],
                                               pxrm_omega_correction[i + 1], slope_scale));
    }
    const float index = 2.0f * (z + 12.0f);
    const unsigned i = (unsigned)index;
    /* A float immediately below 20 can round index to 64. */
    if (i >= 64) return (float)PXRM_VT * pxrm_omega_table[64][0];
    return (float)PXRM_VT * pxrm_hermite(index - (float)i, pxrm_omega_table[i], pxrm_omega_table[i + 1], 1);
}

static inline pxrm_currents pxrm_solve(const pxrm_ports *p, float ab, float ac)
{
    const float P = ab + p->ap, Q = ac + p->dp;
    float w = P, u = 0, v = 0, reverse = 0;
    float lower = P, upper = P;
    unsigned steps = 0;
    for (; steps < PXRM_MAX_STEPS; ++steps) {
        u = pxrm_drop(w * (1.0f / (float)PXRM_VT) + p->log_a);
        reverse = Q + p->l * u;
        const float z = reverse * (1.0f / (float)PXRM_VT) + p->log_d;
        if (z < -9.0f) {
            v = 0;  /* Neglected drop is bounded by VT*exp(-9) = 3.2 uV. */
            break;
        }
        v = pxrm_drop(z);
        const float h = (w - P) + p->k * v;
        if (fabsf(h) <= PXRM_STEP_TOLERANCE || steps + 1 == PXRM_MAX_STEPS) break;
        /* Start above the root of a convex scalar equation. A reverse-biased
         * junction can move several volts with no artificial voltage-step cap. */
        if (!steps) lower = P - p->k * v;
        if (h > 0) upper = w;
        else lower = w;
        const float diode_slope = (u + (float)PXRM_VT) * (v + (float)PXRM_VT);
        const float next = w - h * diode_slope / (diode_slope + p->kl * u * v);
        w = next >= lower && next <= upper ? next : (lower + upper) * .5f;
    }
    const float f = u * p->inv_A - PXRM_IS;
    const float g = v * p->inv_D - PXRM_IS;
    return (pxrm_currents){ f / 100.0f + g / 8.0f, f - 1.125f * g };
}

typedef struct {
    float drive, level, hp, lp, mix;
} pxrm_knobs;
typedef struct {
    pxrm_ports ports;
    pxrm_knobs knobs, target;
    float sr, glide, shelf, dc;
    float l, cap, emitter, l_inv, cap_inv, emitter_inv, total_inv, source, bias;
    float current, inductor, coupling, emitter_v, emitter_i;
    float input_state, load_state, shelf_state, dc_state;
    uint8_t pickup, body;
    unsigned fade;
} px_range_master;

static inline float pxrm_curve(float position, const float values[5], const float slopes[5])
{
    const float p = (position > 100.0f ? 100.0f : position < 0.0f ? 0.0f : position) * .04f;   /* v115: clamped, as px6_curve is */
    const unsigned i = p >= 4 ? 3 : (unsigned)p;
    const float t = p - (float)i, u = 1 - t;
    return values[i] * u * u * (1 + 2 * t) + values[i + 1] * t * t * (1 + 2 * u)
        + t * u * (slopes[i] * u - slopes[i + 1] * t);
}

static inline float pxrm_tangent(float sr, float hz)
{
    const float w = 3.14159265359f * hz / sr;
    return sinf(w) / cosf(w);
}

static inline float pxrm_pole(float sr, float hz)
{
    const float g = pxrm_tangent(sr, hz);
    return g / (1.0f + g);
}

static inline float pxrm_lowpass(float input, float k, float *state)
{
    const float v = (input - *state) * k;
    const float y = *state + v;
    *state = y + v;
    return y;
}

static inline float pxrm_load(float sr, float hz, float mix)
{
    const float w = pxrm_tangent(sr, 1000.0f);
    const float q = w / pxrm_tangent(sr, 462.42f);
    const float p = w / pxrm_tangent(sr, hz);
    const float shelf = q * (1.0f - mix);
    return sqrtf((1.0f + shelf * shelf) / ((1.0f + q * q) * (1.0f + p * p)));
}

static inline void pxrm_coeffs(px_range_master *r, uint8_t pickup, uint8_t body)
{
    const float sr = r->sr, p = pickup * .01f, b = body * .01f;
    const float base = (470000.0f * 68000.0f) / 538000.0f;
    const float ic_idle = (9.0f - 4.3661f) / 14710.0f;
    const float idle_ib = ic_idle * .01f - PXRM_IS / 8.0f;
    const float vbias = PXRM_VT * logf(1.0f + ic_idle / PXRM_IS)
        + ic_idle * (3900.0f * 1.01f + base * .01f);
    r->l_inv = 2.0f * sr * (1.1484f + 3.0f * p);
    r->cap = 2.0f * sr * 66.22e-9f * powf(100.0f / 66.22f, b);
    r->l = 1.0f / r->l_inv;
    r->cap_inv = 1.0f / r->cap;
    r->emitter = 2.0f * sr * 1.0099e-6f;
    r->emitter_inv = 1.0f / (1.0f / (3900.0f - 12.25f) + r->emitter);
    const float total = 9737.0f + 3000.0f * p + r->l_inv + r->cap_inv;
    r->total_inv = 1.0f / total;
    r->source = total * base / (total + base);
    r->bias = vbias / base;
    const float re = r->emitter_inv + 12.25f;
    const float a = (r->source + re) * .01f + re;
    const float z = (r->source + re) * .125f - re * 1.125f;
    const float c = r->source * .01f - 14710.0f;
    const float d = r->source * .125f + 14710.0f * 1.125f;
    r->ports = (pxrm_ports){1.0f / a, 1.0f / d, z / d, -c / a, -(z / d) * (c / a),
                              (a + z) * PXRM_IS, (c + d) * PXRM_IS,
                              logf(a * PXRM_IS / PXRM_VT), logf(d * PXRM_IS / PXRM_VT)};
    if (r->pickup == 255) {
        r->coupling = -(vbias - base * idle_ib);
        r->emitter_v = (3900.0f - 12.25f) * (idle_ib + ic_idle);
    }
    r->pickup = pickup;
    r->body = body;
}

static inline void pxrm_set(px_range_master *r, float sr, const uint8_t *q, uint8_t gain)
{
    static const float gains[5] = {.10f, .35f, 1.0f, 1.652f, 1.968f};
    static const float gain_slopes[5] = {.05f, .361111f, .650998f, .425686f, .148f};
    static const float levels[5] = {0.0f, .300262f, 1.0f, 1.755901f, 2.225871f};
    static const float level_slopes[5] = {.100523f, .420209f, .726736f, .579589f, .327005f};
    static const float volume_lp[5] = {1.3366f, 1.3366f, 1, 1.2088f, 2.4423f};
    static const float brightness[5] = {.03566f, .03566f, 0, .02890f, .05235f};
    static const float no_slopes[5] = {0};
    const int initial = r->sr != sr;   /* v115: also on a new sample rate (was !r->sr), as px6_set does */
    if (initial) {
        r->sr = sr;
        r->pickup = 255;
        r->dc = 1.0f - expf(-6.2831853f * 16.0f / sr);
        r->glide = 1.0f - expf(-100.0f / sr);
        r->shelf = pxrm_pole(sr, 462.42f);
    }
    if (r->pickup != q[1] || r->body != q[2]) pxrm_coeffs(r, q[1], q[2]);
    const float body = q[2] * .01f;
    const float lp = pxp_clamp(7879.0f * pxrm_curve(q[0], volume_lp, no_slopes), 20.0f, sr * .48f);
    const float mix = .88905f - pxrm_curve(q[0], brightness, no_slopes);
    r->target = (pxrm_knobs){
        6.6359f * pxrm_curve(gain, gains, gain_slopes),
        .0251403f * pxrm_curve(q[0], levels, level_slopes) * powf(10, -.05f * pxp_rm_body_db(body))
            * pxrm_load(sr, 7879.0f, .88905f) / pxrm_load(sr, lp, mix),
        pxrm_pole(sr, 209.43f * powf(35.0f / 209.43f, body)), pxrm_pole(sr, lp), mix
    };
    if (initial) r->knobs = r->target;
    else r->fade = (unsigned)(sr * .10f);
}

static inline float pxrm_tick(px_range_master *r, float x)
{
    pxrm_knobs *k = &r->knobs;
    if (r->fade) {
        const float a = --r->fade ? r->glide : 1.0f;
        k->drive += a * (r->target.drive - k->drive);
        k->level += a * (r->target.level - k->level);
        k->hp += a * (r->target.hp - k->hp);
        k->lp += a * (r->target.lp - k->lp);
        k->mix += a * (r->target.mix - k->mix);
    }
    const float e = k->drive * (x - pxrm_lowpass(x, k->hp, &r->input_state));
    const float hL = r->current + r->l * r->inductor;
    const float hC = r->current + r->cap * r->coupling;
    const float hE = r->emitter * r->emitter_v + r->emitter_i;
    const float history = hL * r->l_inv - hC * r->cap_inv;
    const float vB = r->source * ((e + history) * r->total_inv + r->bias);
    const float vE = hE * r->emitter_inv;
    const pxrm_currents j = pxrm_solve(&r->ports, vB - vE, vB - 9.0f);
    const float vc = 9.0f - 14710.0f * j.ic;
    const float i = (e + history - (vB - r->source * j.ib)) * r->total_inv;
    r->emitter_v = vE + (j.ib + j.ic) * r->emitter_inv;
    r->emitter_i = r->emitter * r->emitter_v - hE;
    r->inductor = (i - hL) * r->l_inv;
    r->coupling = (i + hC) * r->cap_inv;
    r->current = i;
    float y = 4.3661f - pxp_clamp(vc, -.2f, 9.6f);
    y = pxrm_lowpass(y, k->lp, &r->load_state);
    y += k->mix * (pxrm_lowpass(y, r->shelf, &r->shelf_state) - y);
    r->dc_state += r->dc * (y - r->dc_state);
    return (y - r->dc_state) * k->level;
}
#endif
