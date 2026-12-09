/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Host-only Rangemaster calibration. The shipping engine is the reference. */
#ifndef RM_CANDIDATE_H
#define RM_CANDIDATE_H

#include "px_pedals.h"

#define RM_INPUT_VOLTS 32.5f
#define RM_OUTPUT_PER_VOLT 0.0116f
#define RM_COLLECTOR_RESISTANCE 33000.0f
#define RM_COLLECTOR_BIAS 4.31f
#define RM_EMITTER_CAP 54e-9f
#define RM_INPUT_CAP 6.42e-9f

typedef struct {
    float drive, level, input_hp, output_lp, shelf_mix;
    float source_r, source_l, coupling;
} rm_controls;

typedef struct {
    px_rm circuit;
    rm_controls value, target;
    float sr, input_lp_state, output_lp_state, shelf_state, shelf_k;
    unsigned knob_fade, voicing_fade;
} rm_candidate;

/* Cubic Hermite on equally spaced 0/25/50/75/100 knots. Derivatives are
 * per knot interval. The gain and level tables use shape-preserving slopes. */
static inline float rm_curve(float position, const float y[5], const float slope[5])
{
    const float p = pxp_clamp(position, 0.0f, 100.0f) * 0.04f;
    const int i = p >= 4.0f ? 3 : (int)p;
    const float t = p - (float)i, u = 1.0f - t;
    return y[i] * u * u * (1.0f + 2.0f * t) + y[i + 1] * t * t * (1.0f + 2.0f * u)
        + t * u * (slope[i] * u - slope[i + 1] * t);
}

static inline float rm_pole(float sr, float hz)
{
    const float g = tanf(3.14159265359f * hz / sr);
    return g / (1.0f + g);
}

static inline float rm_lowpass(float x, float k, float *state)
{
    const float v = (x - *state) * k;
    const float y = *state + v;
    *state = y + v;
    return y;
}

static inline float rm_loading_at_1k(float sr, float lp_hz, float shelf_mix)
{
    const float w = tanf(3.14159265359f * 1000.0f / sr);
    const float q = w / tanf(3.14159265359f * 480.0f / sr);
    const float p = w / tanf(3.14159265359f * lp_hz / sr);
    const float shelf = (1.0f - shelf_mix) * q;
    return sqrtf((1.0f + shelf * shelf) / ((1.0f + q * q) * (1.0f + p * p)));
}

static inline void rm_candidate_voicing(rm_candidate *m)
{
    px_rm *r = &m->circuit;
    const rm_controls *v = &m->value;
    pxp_rm_coeffs(r, m->sr, v->source_r, v->source_l, v->coupling);
    r->gC3 = 2.0f * m->sr * RM_EMITTER_CAP;
    r->Ge = 1.0f / r->R3 + r->gC3;
    r->invGe = 1.0f / r->Ge;
}

static inline void rm_candidate_init(rm_candidate *m, float sr)
{
    *m = (rm_candidate){0};
    m->sr = sr;
    px_rm *r = &m->circuit;
    pxp_rm_init(r, sr);
    r->x = 1.0f;
    r->RV = RM_COLLECTOR_RESISTANCE;
    const float idle_ic = (r->Vcc - RM_COLLECTOR_BIAS) / r->RV;
    r->Vth = PXP_VT * log1pf(idle_ic / r->Is)
        + idle_ic * (r->R3 * (1.0f + 1.0f / r->bf) + r->Rbb / r->bf);
    float vbe = 0.30f, vbc = -4.0f, ib, ic;
    pxp_newton(r, r->Vth, r->Rbb + r->R3, r->R3, r->Vth - r->Vcc, r->Rbb, -r->RV,
               &vbe, &vbc, &ib, &ic);
    r->ve = r->R3 * (ib + ic);
    r->vc_dc = r->Vcc - r->RV * ic;
    r->vC = -(r->Vth - r->Rbb * ib);
    r->pvbe = r->vbe = vbe;
    r->pvbc = r->vbc = vbc;
    m->shelf_k = rm_pole(sr, 480.0f);
}

/* Keep the stock control indices. GAIN is independent and can occupy slot 3. */
static inline void rm_candidate_set(rm_candidate *m, float volume, float pickup,
                                    float body, float gain, int immediate)
{
    static const float levels[5] = {0.0f, .300262f, 1.0f, 1.755901f, 2.225871f};
    static const float level_slopes[5] = {.100523f, .420209f, .726736f, .579589f, .327005f};
    static const float drives[5] = {.10f, .35f, 1.0f, 1.652f, 1.968f};
    static const float drive_slopes[5] = {.05f, .361111f, .650998f, .425686f, .148f};
    static const float lp_hz[5] = {10220.0f, 10220.0f, 11000.0f, 9515.0f, 17580.0f};
    static const float mix[5] = {.8931f, .8931f, .9450f, .9006f, .8788f};
    static const float flat[5] = {0};
    const float lp = rm_curve(volume, lp_hz, flat);
    const float shelf = rm_curve(volume, mix, flat);
    const float loading = rm_loading_at_1k(m->sr, lp_hz[2], mix[2])
        / rm_loading_at_1k(m->sr, lp, shelf);
    const float p = pxp_clamp(pickup, 0.0f, 100.0f) * .01f;
    const float b = pxp_clamp(body, 0.0f, 100.0f) * .01f;
    const rm_controls next = {
        .drive = RM_INPUT_VOLTS * rm_curve(gain, drives, drive_slopes),
        .level = RM_OUTPUT_PER_VOLT * loading * rm_curve(volume, levels, level_slopes)
            * powf(10.0f, -.05f * pxp_rm_body_db(b)),
        .input_hp = rm_pole(m->sr, 248.0f * powf(35.0f / 248.0f, b)),
        .output_lp = rm_pole(m->sr, lp),
        .shelf_mix = shelf,
        .source_r = 7700.0f + 3000.0f * p,
        .source_l = 6.88f + 3.0f * p,
        .coupling = RM_INPUT_CAP * powf(100e-9f / RM_INPUT_CAP, b),
    };
    if (immediate) {
        m->value = next;
        m->knob_fade = m->voicing_fade = 0;
        rm_candidate_voicing(m);
    } else {
        m->knob_fade = (unsigned)(m->sr * .10f);
        if (next.source_r != m->target.source_r || next.source_l != m->target.source_l
            || next.coupling != m->target.coupling) {
            /* About 50 ms, with circuit coefficients refreshed every 16 samples. */
            m->voicing_fade = (unsigned)(m->sr * .05f / 16.0f + .5f) * 16u;
        }
    }
    m->target = next;
}

static inline float rm_candidate_tick(rm_candidate *m, float x)
{
    rm_controls *v = &m->value;
    const rm_controls *t = &m->target;
    px_rm *r = &m->circuit;
    const float k = r->kx;
    if (m->knob_fade) {
        const float step = --m->knob_fade ? k : 1.0f;
        v->drive += step * (t->drive - v->drive);
        v->level += step * (t->level - v->level);
        v->input_hp += step * (t->input_hp - v->input_hp);
        v->output_lp += step * (t->output_lp - v->output_lp);
        v->shelf_mix += step * (t->shelf_mix - v->shelf_mix);
    }
    if (m->voicing_fade && !(--m->voicing_fade & 15u)) {
        const float step = 16.0f * k;
        v->source_r += step * (t->source_r - v->source_r);
        v->source_l += step * (t->source_l - v->source_l);
        v->coupling += step * (t->coupling - v->coupling);
        if (!m->voicing_fade) {
            v->source_r = t->source_r;
            v->source_l = t->source_l;
            v->coupling = t->coupling;
        }
        rm_candidate_voicing(m);
    }
    x -= rm_lowpass(x, v->input_hp, &m->input_lp_state);
    float y = -pxp_rm_core(r, x * v->drive);
    y = rm_lowpass(y, v->output_lp, &m->output_lp_state);
    y += v->shelf_mix * (rm_lowpass(y, m->shelf_k, &m->shelf_state) - y);
    r->hp_z += r->hp_k * (y - r->hp_z);
    return (y - r->hp_z) * v->level;
}

#endif
