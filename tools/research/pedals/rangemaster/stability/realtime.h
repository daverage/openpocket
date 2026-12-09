/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef RM_STABILITY_REALTIME_H
#define RM_STABILITY_REALTIME_H

#include "model.h"
#include "diode_table.h"
#include <stdint.h>

#define RM_RT_MAX_STEPS 8
#define RM_RT_STEP_TOLERANCE 1e-5f

typedef struct {
    float inv_A, inv_D, k, l, kl, ap, dp, log_a, log_d;
} rm_fast_ports;

static inline rm_fast_ports rm_fast_ports_make(rm_ports p)
{
    return (rm_fast_ports){1 / p.A, 1 / p.D, p.k, p.l, p.k * p.l, p.ap, p.dp, p.log_a, p.log_d};
}

/* z is positive and normal. Reducing the mantissa to [sqrt(.5), sqrt(2)]
 * keeps (m-1)/(m+1) within +/-0.172 for the odd log series. */
static inline float rm_positive_log(float z)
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

static inline float rm_hermite(float t, const float *left, const float *right, float slope_scale)
{
    const float u = 1.0f - t, d = right[0] - left[0];
    const float m0 = left[1], m1 = right[1] * slope_scale;
    return left[0] + t * (m0 + t * (d * (1.0f + 2.0f * u) - (1.0f + u) * m0 - u * m1));
}

/* The large-argument table only stores the slowly varying correction x-z. */
static inline float rm_fast_drop(float z)
{
    if (z < -12.0f) return (float)RM_VT * pxp_exp_table(z);
    if (z >= 20.0f) {
        if (z >= 16384.0f) {
            const float log_z = rm_positive_log(z);
            return (float)RM_VT * (z - log_z + log_z / z);
        }
        const union { float f; uint32_t u; } bits = {.f = z};
        const unsigned i = (bits.u >> 19) - (131u << 4);
        const float t = (float)(bits.u & 0x7ffffu) * (1.0f / 524288.0f);
        const float slope_scale = (i & 15u) == 15 && i < 159 ? .5f : 1.0f;
        return (float)RM_VT * (z + rm_hermite(t, rm_omega_correction[i],
                                               rm_omega_correction[i + 1], slope_scale));
    }
    const float index = 2.0f * (z + 12.0f);
    const unsigned i = (unsigned)index;
    /* A float immediately below 20 can round index to 64. */
    if (i >= 64) return (float)RM_VT * rm_omega_table[64][0];
    return (float)RM_VT * rm_hermite(index - (float)i, rm_omega_table[i], rm_omega_table[i + 1], 1);
}

static inline rm_root rm_fast_root(const rm_fast_ports *p, float w, float u, float reverse, float v,
                                    unsigned steps)
{
    const float f = u * p->inv_A - (float)RM_IS;
    const float g = v * p->inv_D - (float)RM_IS;
    const float ib = f * (1.0f / (float)RM_BF) + g * (1.0f / (float)RM_BR);
    const float ic = f - (1.0f + 1.0f / (float)RM_BR) * g;
    double vbe = w - u, vbc = reverse - v;
#ifdef RM_STUDY_DIAGNOSTICS
    /* Reconstruct the solved junctions from their currents for the residual
     * check. Subtracting two large float voltage drops loses junction digits. */
    if (u > 6.6e-15f) vbe = RM_VT * log((double)u * p->inv_A / RM_IS);
    if (v > 0) vbc = RM_VT * log((double)v * p->inv_D / RM_IS);
#endif
    return (rm_root){ib, ic, vbe, vbc, 0, steps};
}

static inline rm_root rm_fast_solve(const rm_fast_ports *p, float ab, float ac)
{
    const float P = ab + p->ap, Q = ac + p->dp;
    float w = P, u = 0, v = 0, reverse = 0;
    float lower = P, upper = P;
    unsigned steps = 0;
    for (; steps < RM_RT_MAX_STEPS; ++steps) {
        u = rm_fast_drop(w * (1.0f / (float)RM_VT) + p->log_a);
        reverse = Q + p->l * u;
        const float z = reverse * (1.0f / (float)RM_VT) + p->log_d;
        if (z < -9.0f) {
            v = 0;  /* Neglected drop is bounded by VT*exp(-9) = 3.2 uV. */
            break;
        }
        v = rm_fast_drop(z);
        const float h = (w - P) + p->k * v;
        if (fabsf(h) <= RM_RT_STEP_TOLERANCE || steps + 1 == RM_RT_MAX_STEPS) break;
        /* Start above the root of a convex scalar equation. A reverse-biased
         * junction can move several volts with no artificial voltage-step cap. */
        if (!steps) lower = P - p->k * v;
        if (h > 0) upper = w;
        else lower = w;
        const float diode_slope = (u + (float)RM_VT) * (v + (float)RM_VT);
        const float next = w - h * diode_slope / (diode_slope + p->kl * u * v);
        w = next >= lower && next <= upper ? next : (lower + upper) * .5f;
    }
    return rm_fast_root(p, w, u, reverse, v, steps + 1);
}

/* Linearize the forward diode-plus-resistance drop about its reverse-off
 * operating point. The reverse diode remains nonlinear, and one subsequent
 * forward evaluation restores the full signal dependence on its junction. */
static inline rm_root rm_reduced_solve(const rm_fast_ports *p, float ab, float ac)
{
    const float P = ab + p->ap, Q = ac + p->dp;
    const float u_open = rm_fast_drop(P * (1.0f / (float)RM_VT) + p->log_a);
    const float q_open = Q + p->l * u_open;
    const float reverse = q_open * (1.0f / (float)RM_VT) + p->log_d;
    if (reverse < -9.0f) return rm_fast_root(p, P, u_open, q_open, 0.0f, 1);
    const float slope = 1.0f + p->kl * (u_open / (u_open + (float)RM_VT));
    const float v = rm_fast_drop(reverse + rm_positive_log(slope)) / slope;
    const float w = P - p->k * v;
    const float u = rm_fast_drop(w * (1.0f / (float)RM_VT) + p->log_a);
    return rm_fast_root(p, w, u, Q + p->l * u, v, 3);
}

typedef struct {
    px_rm legacy;
    rm_fast_ports ports;
    float gL_inv, gC_inv, Rtot_inv, vth_over_rbb;
    float effective_re;
    float input_k, load_k, shelf_k, shelf_mix, drive, level, input_lp_k;
    float input_state, load_state, shelf_state, input_lp_state;
#ifdef RM_STUDY_DIAGNOSTICS
    rm_ports exact_ports;
#endif
} rm_realtime;

static inline void rm_realtime_init(rm_realtime *m, rm_parts p, rm_knobs k, float sr,
                                    int model, double scale)
{
    *m = (rm_realtime){0};
    px_rm *r = &m->legacy;
    pxp_rm_init(r, sr);
    if (!model) {
        pxp_rm_set(r, (float)k.volume, (float)k.pickup, (float)k.body);
        return;
    }
    const float pickup = (float)(k.pickup * .01), body = (float)(k.body * .01);
    pxp_rm_coeffs(r, sr, (float)p.source_ohms + 3000.0f * pickup,
                  (float)p.inductance + 3.0f * pickup,
                  (float)(p.input_nf * 1e-9 * pow(100 / p.input_nf, body)));
    r->x = 1;
    if (model >= 2) {
        r->Vcc = (float)p.supply;
        r->Vth = (float)rm_target_bias(p, r->Rbb);
        r->RV = (float)p.collector_ohms;
        r->R3 = (float)(p.emitter_ohms - p.unbypassed_ohms);
        r->gC3 = (float)(2 * sr * p.emitter_uf * 1e-6);
        r->Ge = 1.0f / r->R3 + r->gC3;
        r->invGe = 1.0f / r->Ge;
        const rm_ports dc = rm_ports_make(r->Rbb + p.emitter_ohms, p.emitter_ohms, r->Rbb, r->RV);
        const rm_root initial = rm_offline(&dc, r->Vth, r->Vth - r->Vcc);
        r->ve = r->R3 * (float)(initial.ib + initial.ic);
        r->vc_dc = r->Vcc - r->RV * (float)initial.ic;
        r->vC = -(r->Vth - r->Rbb * (float)initial.ib);
        r->pvbe = r->vbe = (float)initial.u;
        r->pvbc = r->vbc = (float)initial.v;
    }
    m->effective_re = r->invGe + (float)p.unbypassed_ohms;
    const rm_ports ports = rm_ports_make(r->Rpar + m->effective_re, m->effective_re, r->Rpar, r->RV);
    m->ports = rm_fast_ports_make(ports);
#ifdef RM_STUDY_DIAGNOSTICS
    m->exact_ports = ports;
#endif
    m->gL_inv = 1.0f / r->gL;
    m->gC_inv = 1.0f / r->gC1;
    m->Rtot_inv = 1.0f / r->Rtot;
    m->vth_over_rbb = r->Vth / r->Rbb;
    const rm_filters f = rm_filters_make(p, k, sr, model, scale);
    m->input_k = (float)f.input_k;
    m->load_k = (float)f.load_k;
    m->shelf_k = (float)f.shelf_k;
    m->shelf_mix = (float)f.shelf_mix;
    m->drive = (float)f.drive;
    m->level = (float)f.level;
    m->input_lp_k = (float)f.input_lp_k;
}

static inline float rm_fast_core(rm_realtime *m, float e, rm_root *root, double *ab, double *ac,
                                  int reduced)
{
    px_rm *r = &m->legacy;
    const float hL = r->i + r->gL * r->vL, hC = r->i + r->gC1 * r->vC;
    const float hE = r->gC3 * r->ve + r->iC3;
    const float history = hL * m->gL_inv - hC * m->gC_inv;
    const float Vb0 = r->Rpar * ((e + history) * m->Rtot_inv + m->vth_over_rbb);
    const float Ve0 = hE * r->invGe;
    const float base_e = Vb0 - Ve0, base_c = Vb0 - r->Vcc;
    *root = reduced ? rm_reduced_solve(&m->ports, base_e, base_c)
        : rm_fast_solve(&m->ports, base_e, base_c);
    *ab = base_e;
    *ac = base_c;
    const float ib = (float)root->ib, ic = (float)root->ic;
    const float vb = Vb0 - r->Rpar * ib, vc = r->Vcc - r->RV * ic;
    const float i = (e + history - vb) * m->Rtot_inv;
    r->ve = Ve0 + (ib + ic) * r->invGe;
    r->iC3 = r->gC3 * r->ve - hE;
    r->vL = (i - hL) * m->gL_inv;
    r->vC = (i + hC) * m->gC_inv;
    r->i = i;
    return r->vc_dc - pxp_clamp(vc, -.2f, r->Vcc + .6f);
}

static inline float rm_realtime_tick(rm_realtime *m, int model, float input,
                                      rm_root *root, double *ab, double *ac, double *emf)
{
    if (model == 0) {
        *emf = input * PXP_EMF_PER_UNIT;
        return pxp_rm_tick(&m->legacy, input);
    }
    input -= rm_lowpass(input, m->input_k, &m->input_state);
    if (m->input_lp_k > 0.0f) input = rm_lowpass(input, m->input_lp_k, &m->input_lp_state);
    const float e = m->drive * input;
    *emf = e;
    float y = model == 1 || model == 5 ? -pxp_rm_core(&m->legacy, e)
        : rm_fast_core(m, e, root, ab, ac, model == 3);
    y = rm_lowpass(y, m->load_k, &m->load_state);
    if (m->shelf_mix) y += m->shelf_mix * (rm_lowpass(y, m->shelf_k, &m->shelf_state) - y);
    px_rm *r = &m->legacy;
    r->hp_z += r->hp_k * (y - r->hp_z);
    return (y - r->hp_z) * m->level;
}
#endif
