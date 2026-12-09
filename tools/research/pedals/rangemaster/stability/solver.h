/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef RM_STABILITY_SOLVER_H
#define RM_STABILITY_SOLVER_H

#include <float.h>
#include <math.h>

#define RM_VT 0.02585
#define RM_IS 1.8e-9
#define RM_BF 100.0
#define RM_BR 8.0

/* f and g are the non-negative exponential currents before subtracting Is.
 * [u + A f + B g = P, v + C f + D g = Q].  W = u + A f is the
 * unknown after eliminating the two monotonic diode-plus-resistor equations. */
typedef struct {
    double A, B, C, D, k, l, ap, dp, log_a, log_d;
} rm_ports;

typedef struct {
    double ib, ic, u, v, residual;
    unsigned steps;
} rm_root;

static inline rm_ports rm_ports_make(double rbb, double re, double rcb, double rv)
{
    const double A = rbb / RM_BF + re;
    const double B = rbb / RM_BR - re * (1 + 1 / RM_BR);
    const double C = rcb / RM_BF - rv;
    const double D = rcb / RM_BR + rv * (1 + 1 / RM_BR);
    return (rm_ports){A, B, C, D, B / D, -C / A,
                      (A + B) * RM_IS, (C + D) * RM_IS,
                      log(A * RM_IS / RM_VT), log(D * RM_IS / RM_VT)};
}

/* x + log(x) = z, x > 0. Newton from an analytic upper bound, in double.
 * Starting with exp(z) when z <= 0 keeps deep reverse bias well-conditioned. */
static inline double rm_omega(double z)
{
    if (z < -36) return exp(z);
    double x = z <= 0 ? exp(z) : z <= 1 ? 1 : z;
    for (unsigned i = 0; i < 14; ++i) {
        const double delta = (x + log(x) - z) * (x / (1 + x));
        x -= delta;
        if (fabs(delta) <= 4 * DBL_EPSILON * x) break;
    }
    return x;
}

/* Holds for the supported parameter box: B >= 0 and C < 0. The scalar
 * residual W + (B/D) V(Q - C*U(W)/A) - P is increasing and convex.
 * Its lower bound is P minus the reverse diode drop at W = P. */
static inline rm_root rm_offline(const rm_ports *p, double ab, double ac)
{
    const double P = ab + p->ap, Q = ac + p->dp;
    double w = P, upper = P, lower = -INFINITY;
    double u = 0, v = 0;
    unsigned steps = 0;
    for (; steps < 54; ++steps) {
        u = RM_VT * rm_omega(w / RM_VT + p->log_a);
        v = RM_VT * rm_omega((Q + p->l * u) / RM_VT + p->log_d);
        const double h = w + p->k * v - P;
        if (fabs(h) <= 2e-12) break;
        if (steps == 0) lower = P - p->k * v;
        if (h > 0) upper = w;
        else lower = w;
        const double slope = 1 + p->k * p->l * (u / (u + RM_VT)) * (v / (v + RM_VT));
        const double next = w - h / slope;
        w = next >= lower && next <= upper ? next : (lower + upper) * 0.5;
    }
    const double f = u / p->A, g = v / p->D;
    const double vbe = w - u, vbc = Q + p->l * u - v;
    const double ib = (f - RM_IS) / RM_BF + (g - RM_IS) / RM_BR;
    const double ic = (f - RM_IS) - (1 + 1 / RM_BR) * (g - RM_IS);
    /* Re-evaluate the original equations with the actual junction law. */
    const double fe = RM_IS * exp(vbe / RM_VT), ge = RM_IS * exp(vbc / RM_VT);
    const double residual = fmax(fabs(vbe + p->A * fe + p->B * ge - P),
                                 fabs(vbc + p->C * fe + p->D * ge - Q));
    return (rm_root){ib, ic, vbe, vbc, residual, steps + 1};
}

#endif
