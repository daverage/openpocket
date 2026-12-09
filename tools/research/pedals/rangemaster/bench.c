/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdint.h>
#include <time.h>
#ifdef __APPLE__
#include <sys/resource.h>
#include <libproc.h>
#include <unistd.h>
#endif

#ifdef RM_COUNT_NEWTON
static uint64_t rm_iterations, rm_solves, rm_cap_hits;
static unsigned rm_max_iterations;
static inline void rm_note_iterations(unsigned iterations, int hit_cap)
{
    ++rm_solves;
    rm_iterations += iterations;
    rm_cap_hits += (unsigned)hit_cap;
    if (iterations > rm_max_iterations) rm_max_iterations = iterations;
}
#endif
#include "candidate.h"

typedef struct {
    uint64_t solves, iterations, cap_hits, max_iterations;
} solver_stats;

typedef struct {
    float volume, pickup, body, gain;
} knobs;

void rm_render(int calibrated, float sr, knobs setting, const float *input, float *output,
               int length, int skip, solver_stats *stats)
{
    px_rm stock;
    rm_candidate candidate;
    if (calibrated) {
        rm_candidate_init(&candidate, sr);
        rm_candidate_set(&candidate, setting.volume, setting.pickup, setting.body, setting.gain, 1);
    } else {
        pxp_rm_init(&stock, sr);
        pxp_rm_set(&stock, setting.volume, setting.pickup, setting.body);
    }
    for (int i = 0; i < length; ++i) {
#ifdef RM_COUNT_NEWTON
        if (i == skip) {
            rm_solves = rm_iterations = rm_cap_hits = 0;
            rm_max_iterations = 0;
        }
#else
        (void)skip;
#endif
        output[i] = calibrated ? rm_candidate_tick(&candidate, input[i]) : pxp_rm_tick(&stock, input[i]);
    }
#ifdef RM_COUNT_NEWTON
    *stats = (solver_stats){rm_solves, rm_iterations, rm_cap_hits, rm_max_iterations};
#else
    *stats = (solver_stats){0};
#endif
}

void rm_edit(float sr, const float *input, float *output, int length, int interval)
{
    rm_candidate candidate;
    rm_candidate_init(&candidate, sr);
    rm_candidate_set(&candidate, 50.0f, 0.0f, 0.0f, 50.0f, 1);
    const knobs settings[] = {
        {100, 100, 100, 100}, {0, 0, 0, 0}, {100, 50, 50, 25}, {50, 0, 0, 50}
    };
    for (int i = 0; i < length; ++i) {
        if (i && !(i % interval)) {
            const knobs next = settings[(i / interval - 1) % 4];
            rm_candidate_set(&candidate, next.volume, next.pickup, next.body, next.gain, 0);
        }
        output[i] = rm_candidate_tick(&candidate, input[i]);
    }
}

static uint64_t cpu_cycles(void)
{
#ifdef __APPLE__
    struct rusage_info_v4 usage;
    if (!proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&usage)) return usage.ri_cycles;
#endif
    return 0;
}

static double thread_seconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
    return now.tv_sec + 1e-9 * now.tv_nsec;
}

/* Keep instrumented solver measurements out of the timed render. */
void rm_benchmark(int calibrated, float sample_rate, knobs setting,
                  const float *input, float *output, int length, int repeats,
                  double *ns_per_sample, double *cycles_per_sample)
{
    solver_stats stats;
    for (int i = 0; i < 3; ++i) {
        rm_render(calibrated, sample_rate, setting, input, output, length, 0, &stats);
    }
    const uint64_t first_cycle = cpu_cycles();
    const double start = thread_seconds();
    for (int i = 0; i < repeats; ++i) {
        rm_render(calibrated, sample_rate, setting, input, output, length, 0, &stats);
    }
    const double seconds = thread_seconds() - start;
    const uint64_t last_cycle = cpu_cycles();
    const double samples = (double)length * repeats;
    *ns_per_sample = 1e9 * seconds / samples;
    *cycles_per_sample = first_cycle && last_cycle > first_cycle
        ? (double)(last_cycle - first_cycle) / samples : 0.0;
}
