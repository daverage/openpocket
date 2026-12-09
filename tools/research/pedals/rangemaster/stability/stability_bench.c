/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdint.h>
#include <time.h>
#include <math.h>
#ifdef __APPLE__
#include <sys/resource.h>
#include <libproc.h>
#include <unistd.h>
#endif
#include "solver.h"

typedef struct {
    uint64_t count[55], cap_hits, failures, reverse_steps_too_far;
    double residual_max, residual_squared, emf_peak, vbe_seed_error, vbc_seed_error;
} rm_diagnostics;

#ifdef RM_STUDY_DIAGNOSTICS
static rm_diagnostics *diagnostics;
static double rm_residual(const rm_ports *p, double ab, double ac, double u, double v)
{
    const double f = RM_IS * exp(u / RM_VT), g = RM_IS * exp(v / RM_VT);
    return fmax(fabs(u + p->A * f + p->B * g - (ab + p->ap)),
                fabs(v + p->C * f + p->D * g - (ac + p->dp)));
}

static void rm_get_stats(rm_diagnostics *d, unsigned iterations, int cap, double residual)
{
    ++d->count[iterations];
    d->cap_hits += (unsigned)cap;
    if (!(residual <= .001)) ++d->failures;
    if (residual > d->residual_max) d->residual_max = residual;
    d->residual_squared += residual * residual;
}

/* Called by a temporary, instrumented copy of the stock header. Its output
 * must match the clean build bit for bit before the counts are used. */
static void rm_note_legacy(float ab, float rbb, float rbc, float ac, float rcb, float rcc,
                           float u, float v, float seed_u, float seed_v, unsigned iterations, int cap)
{
    if (!diagnostics) return;
    const rm_ports p = rm_ports_make(rbb, rbc, rcb, -rcc);
    const double residual = rm_residual(&p, ab, ac, u, v);
    rm_get_stats(diagnostics, iterations, cap, residual);
    if (cap) {
        const rm_root root = rm_offline(&p, ab, ac);
        const double u_error = fabs(root.u - seed_u), v_error = fabs(root.v - seed_v);
        diagnostics->vbe_seed_error = fmax(diagnostics->vbe_seed_error, u_error);
        diagnostics->vbc_seed_error = fmax(diagnostics->vbc_seed_error, v_error);
        diagnostics->reverse_steps_too_far += v_error > 3.0;
    }
}
#endif
#include "realtime.h"

void rm_default_parts(int model, rm_parts *out)
{
    switch (model) {
    case 0: *out = RM_STOCK_PARTS; break;
    case 1: *out = RM_EQ_PARTS; break;
    case 2: case 3: *out = RM_FIT_PARTS; break;
    case 4: case 5: *out = RM_OLD_PARTS; break;
    }
}

void rm_ref_run(const rm_parts *parts, int model, double scale, double sr, const rm_knobs *knobs,
                const float *input, float *output, int n, int skip, rm_diagnostics *d)
{
    rm_reference ref;
    rm_reference_init(&ref, *parts, *knobs, sr, model, scale);
    *d = (rm_diagnostics){0};
    for (int i = 0; i < n; ++i) {
        if (i == skip) *d = (rm_diagnostics){0};
        rm_root root;
        double emf;
        output[i] = (float)rm_reference_tick(&ref, input[i], &root, &emf);
        ++d->count[root.steps];
        if (!(root.residual < 1e-8)) ++d->failures;
        d->residual_squared += root.residual * root.residual;
        if (root.residual > d->residual_max) d->residual_max = root.residual;
        if (fabs(emf) > d->emf_peak) d->emf_peak = fabs(emf);
    }
}

static void rm_process(const rm_parts *parts, int model, double scale, float sr, const rm_knobs *knobs,
                        const float *input, float *output, int n, int skip, rm_diagnostics *d)
{
    rm_realtime device;
    rm_candidate old;
    if (model == 4) {
        rm_candidate_init(&old, sr);
        rm_candidate_set(&old, (float)knobs->volume, (float)knobs->pickup, (float)knobs->body,
                         (float)knobs->gain, 1);
    } else {
        rm_realtime_init(&device, *parts, *knobs, sr, model, scale);
    }
#ifdef RM_STUDY_DIAGNOSTICS
    *d = (rm_diagnostics){0};
#else
    (void)d;
    (void)skip;
#endif
    for (int i = 0; i < n; ++i) {
        rm_root root = {0};
        double ab = 0, ac = 0, emf;
#ifdef RM_STUDY_DIAGNOSTICS
        if (i == skip) *d = (rm_diagnostics){0};
        diagnostics = d;
#endif
        if (model == 4) {
            emf = old.value.drive * (input[i] - old.input_lp_state);
            output[i] = rm_candidate_tick(&old, input[i]);
        } else {
            output[i] = rm_realtime_tick(&device, model, input[i], &root, &ab, &ac, &emf);
        }
#ifdef RM_STUDY_DIAGNOSTICS
        if (diagnostics) {
            if (root.steps) {
                const double residual = rm_residual(&device.exact_ports, ab, ac, root.u, root.v);
                rm_get_stats(d, root.steps, root.steps >= RM_RT_MAX_STEPS, residual);
            }
            d->emf_peak = fmax(d->emf_peak, fabs(emf));
        }
#endif
    }
#ifdef RM_STUDY_DIAGNOSTICS
    diagnostics = 0;
#endif
}

void rm_study_run(const rm_parts *parts, int model, double scale, double sr, const rm_knobs *knobs,
                  const float *input, float *output, int n, int skip, rm_diagnostics *d)
{
    /* Constant model in each call keeps the dispatch outside the hot loop. */
    switch (model) {
    case 0: rm_process(parts, 0, scale, (float)sr, knobs, input, output, n, skip, d); break;
    case 1: rm_process(parts, 1, scale, (float)sr, knobs, input, output, n, skip, d); break;
    case 2: rm_process(parts, 2, scale, (float)sr, knobs, input, output, n, skip, d); break;
    case 3: rm_process(parts, 3, scale, (float)sr, knobs, input, output, n, skip, d); break;
    case 4: rm_process(parts, 4, scale, (float)sr, knobs, input, output, n, skip, d); break;
    case 5: rm_process(parts, 5, scale, (float)sr, knobs, input, output, n, skip, d); break;
    }
}

static uint64_t rm_cycles(void)
{
#ifdef __APPLE__
    struct rusage_info_v4 usage;
    if (!proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&usage)) return usage.ri_cycles;
#endif
    return 0;
}

static double rm_thread_seconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
    return now.tv_sec + 1e-9 * now.tv_nsec;
}

void rm_study_benchmark(const rm_parts *parts, int model, double scale, double sr, const rm_knobs *knobs,
                         const float *input, float *output, int n, int repeats, double result[2])
{
    rm_diagnostics d;
    rm_study_run(parts, model, scale, sr, knobs, input, output, n, 0, &d);
    const uint64_t start_cycle = rm_cycles();
    const double start = rm_thread_seconds();
    for (int i = 0; i < repeats; ++i) {
        rm_study_run(parts, model, scale, sr, knobs, input, output, n, 0, &d);
    }
    const double elapsed = rm_thread_seconds() - start;
    const uint64_t end_cycle = rm_cycles();
    const double samples = (double)n * repeats;
    result[0] = 1e9 * elapsed / samples;
    result[1] = start_cycle && end_cycle > start_cycle ? (double)(end_cycle - start_cycle) / samples : 0;
}
