/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef RM_STABILITY_MODEL_H
#define RM_STABILITY_MODEL_H

#include "candidate.h"
#include "solver.h"

typedef struct {
    double inductance, input_nf, source_ohms, highpass_hz, load_hz, shelf_hz, shelf_mix;
    double drive, unbypassed_ohms, emitter_ohms, emitter_uf, collector_ohms, collector_dc, supply;
    double input_lowpass_hz;
} rm_parts;

typedef struct {
    double volume, pickup, body, gain;
} rm_knobs;

typedef struct {
    double input_k, load_k, shelf_k, dc_k, shelf_mix, drive, level, input_lp_k;
} rm_filters;

typedef struct {
    rm_ports ports;
    double gL, gC, gE, Rtot, Rpar, Re, invGe, Vth, supply, RV, Rbb, vc_dc;
    double i, vL, vC, ve, iE;
    rm_filters filters;
    double input_state, load_state, shelf_state, dc_state, input_lp_state;
} rm_reference;

static const rm_parts RM_STOCK_PARTS = {2.5, 5, 6000, 0, 0, 0, 0, 2, 0, 3900, 47, 10000, 0, 9, 0};
static const rm_parts RM_EQ_PARTS = {2.0445, 24.168, 7500, 208.9, 4534, 480, 0, 2, 0, 3900, 47, 10000, 0, 9, 0};
static const rm_parts RM_FIT_PARTS = {1.1484, 66.22, 9737, 209.43, 7879, 462.42, .88905,
                                    6.6359, 12.25, 3900, 1.0099, 14710, 4.3661, 9, 0};
static const rm_parts RM_OLD_PARTS = {6.88, 6.42, 7700, 248, 11000, 480, .945, 32.5, 0, 3900, .054, 33000, 4.31, 9, 0};

static inline double rm_target_bias(rm_parts p, double rbb)
{
    if (p.collector_dc <= 0) return p.supply * (68000.0 / 538000.0);
    const double ic = (p.supply - p.collector_dc) / p.collector_ohms;
    return RM_VT * log1p(ic / RM_IS)
        + ic * (p.emitter_ohms * (1 + 1 / RM_BF) + rbb / RM_BF);
}

static inline float rm_drive_factor(float gain)
{
    static const float values[5] = {.10f, .35f, 1, 1.652f, 1.968f};
    static const float slopes[5] = {.05f, .361111f, .650998f, .425686f, .148f};
    return rm_curve(gain, values, slopes);
}

static inline double rm_taper(double volume)
{
    static const float values[5] = {0, .300262f, 1, 1.755901f, 2.225871f};
    static const float slopes[5] = {.100523f, .420209f, .726736f, .579589f, .327005f};
    return rm_curve((float)volume, values, slopes);
}

static inline double rm_load_1k(double sr, double lowpass, double shelf, double mix)
{
    const double w = tan(3.141592653589793 * 1000 / sr);
    const double p = w / tan(3.141592653589793 * lowpass / sr);
    const double q = shelf ? w / tan(3.141592653589793 * shelf / sr) : 0;
    const double high = q * (1 - mix);
    return sqrt((1 + high * high) / ((1 + p * p) * (1 + q * q)));
}

static inline rm_filters rm_filters_make(rm_parts p, rm_knobs k, double sr, int model, double scale)
{
    double lp = p.load_hz, mix = p.shelf_mix;
    const double body = k.body * .01;
    const double body_trim = pow(10, -.05 * pxp_rm_body_db((float)body));
    double level = scale * body_trim;
    if (model == 0) {
        const double amount = k.volume >= 50 ? (k.volume - 50) * .24 : (k.volume - 50) * .8;
        level *= k.volume < 1 ? 0 : pow(10, .05 * (amount - 12));
    } else {
        static const float slopes[5] = {0};
        static const float simple_lp[5] = {1.7145f, 1.7145f, 1, 1.4917f, 3.1354f};
        static const float shelf_lp[5] = {1.3366f, 1.3366f, 1, 1.2088f, 2.4423f};
        static const float brightness[5] = {.03566f, .03566f, 0, .02890f, .05235f};
        const int shelf_load = p.shelf_mix > .25;
        double adjusted_shelf = shelf_load ? mix - rm_curve((float)k.volume, brightness, slopes) : mix;
        lp *= rm_curve((float)k.volume, shelf_load ? shelf_lp : simple_lp, slopes);
        if (model == 4) {
            static const float old_lowpass[5] = {10220, 10220, 11000, 9515, 17580};
            static const float old_shelf[5] = {.8931f, .8931f, .945f, .9006f, .8788f};
            lp = rm_curve((float)k.volume, old_lowpass, slopes);
            adjusted_shelf = rm_curve((float)k.volume, old_shelf, slopes);
        }
        lp = fmin(lp, sr * .48);
        level *= rm_taper(k.volume)
            * rm_load_1k(sr, p.load_hz, p.shelf_hz, mix) / rm_load_1k(sr, lp, p.shelf_hz, adjusted_shelf);
        mix = adjusted_shelf;
    }
    const double hp = p.highpass_hz ? p.highpass_hz * pow(35 / p.highpass_hz, body) : 0;
    return (rm_filters){
        hp ? rm_pole((float)sr, (float)hp) : 0,
        lp ? rm_pole((float)sr, (float)lp) : 0,
        p.shelf_hz ? rm_pole((float)sr, (float)p.shelf_hz) : 0,
        1 - exp(-6.283185307179586 * 16 / sr),
        mix, p.drive * (model == 0 ? 1 : rm_drive_factor((float)k.gain)), level,
        p.input_lowpass_hz ? rm_pole((float)sr, (float)p.input_lowpass_hz) : 0,
    };
}

static inline void rm_reference_init(rm_reference *m, rm_parts p, rm_knobs k, double sr,
                                     int model, double scale)
{
    *m = (rm_reference){0};
    const double rbb = 470000.0 * 68000.0 / 538000.0;
    const double Vth = rm_target_bias(p, rbb), pickup = k.pickup * .01, body = k.body * .01;
    const double L = p.inductance + 3 * pickup, Rs = p.source_ohms + 3000 * pickup;
    const double input_cap = p.input_nf * pow(100 / p.input_nf, body) * 1e-9;
    m->gL = 1 / (2 * sr * L);
    m->gC = 2 * sr * input_cap;
    m->gE = 2 * sr * p.emitter_uf * 1e-6;
    m->Rtot = Rs + 1 / m->gL + 1 / m->gC;
    m->Rpar = m->Rtot * rbb / (m->Rtot + rbb);
    m->invGe = 1 / (1 / (p.emitter_ohms - p.unbypassed_ohms) + m->gE);
    m->Re = m->invGe + p.unbypassed_ohms;
    m->Rbb = rbb;
    m->Vth = Vth;
    m->RV = p.collector_ohms;
    m->supply = p.supply;
    const rm_ports dc = rm_ports_make(rbb + p.emitter_ohms, p.emitter_ohms, rbb, m->RV);
    const rm_root initial = rm_offline(&dc, Vth, Vth - m->supply);
    m->ve = (p.emitter_ohms - p.unbypassed_ohms) * (initial.ib + initial.ic);
    m->vc_dc = m->supply - m->RV * initial.ic;
    m->vC = -(Vth - rbb * initial.ib);
    m->ports = rm_ports_make(m->Rpar + m->Re, m->Re, m->Rpar, m->RV);
    m->filters = rm_filters_make(p, k, sr, model, scale);
}

static inline double rm_filter64(double sample, double k, double *state)
{
    const double v = (sample - *state) * k;
    const double y = *state + v;
    *state = y + v;
    return y;
}

static inline double rm_reference_tick(rm_reference *m, double x, rm_root *root, double *emf)
{
    const rm_filters *f = &m->filters;
    x -= rm_filter64(x, f->input_k, &m->input_state);
    if (f->input_lp_k) x = rm_filter64(x, f->input_lp_k, &m->input_lp_state);
    const double e = f->drive * x;
    const double hL = m->i + m->gL * m->vL, hC = m->i + m->gC * m->vC;
    const double hE = m->gE * m->ve + m->iE;
    const double history = hL / m->gL - hC / m->gC;
    const double Vb0 = m->Rpar * ((e + history) / m->Rtot + m->Vth / m->Rbb);
    const double Ve0 = hE * m->invGe;
    *root = rm_offline(&m->ports, Vb0 - Ve0, Vb0 - m->supply);
    *emf = e;
    const double vb = Vb0 - m->Rpar * root->ib;
    const double vc = m->supply - m->RV * root->ic;
    const double i = (e + history - vb) / m->Rtot;
    m->ve = Ve0 + (root->ib + root->ic) * m->invGe;
    m->iE = m->gE * m->ve - hE;
    m->vL = (i - hL) / m->gL;
    m->vC = (i + hC) / m->gC;
    m->i = i;
    double y = m->vc_dc - fmin(fmax(vc, -.2), m->supply + .6);
    if (f->load_k) y = rm_filter64(y, f->load_k, &m->load_state);
    if (f->shelf_mix) y += f->shelf_mix * (rm_filter64(y, f->shelf_k, &m->shelf_state) - y);
    m->dc_state += f->dc_k * (y - m->dc_state);
    return (y - m->dc_state) * f->level;
}

#endif
