/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket research (OP_IRQSTAT, test channel only): what the 10 kHz USB timer (TIMER5, priority 4) costs the audio interrupt (ALNK0, priority 3).
 * Everything is counted in TIMER4 ticks (24 MHz, fm1_ticks: the clock this firmware already trusts); the core's cycle counter is not used (fm1_perf.h: not verified).
 * Plain loads and stores, 32-bit only (64-bit sums are a low and a high word: the ISRs are RAM code and may not call the compiler's helpers in flash).
 *
 *   TIMER5 ISR (px_usb.h): its own duration (body only: the wrapper's save/restore, ~30 instructions, and the interrupt entry are not in it), split into the
 *     ticks that only count (4 of 5) and the ones that run usb_poll (every 5th); the interval between entries (jitter, a lost tick).
 *   ALNK0 ISR (px_audio.h): its wall time, the time TIMER5 ran inside it (preemption), the net time, how many of its runs were preempted, the interval
 *     between its entries (min/max: the callback jitter, which includes the delay a TIMER5 run at the moment of the DMA interrupt adds).
 * Read by tools/research/irqstat.mjs (PING extras, after the register report). No effect on the shipped image. */
#pragma once
#include <stdint.h>
#include "fm1_time.h"
#define OPI_NW 28u
static struct {
    uint32_t magic;
    uint32_t t5_n, t5_sl, t5_sh, t5_max;          /* every TIMER5 ISR */
    uint32_t p_n, p_sl, p_sh, p_max;              /* the ones that ran usb_poll */
    uint32_t t5_in_alnk;                          /* TIMER5 runs that came while the ALNK0 ISR was active */
    uint32_t t5_last, t5_pmin, t5_pmax;           /* the interval between TIMER5 entries */
    uint32_t a_n, a_wsl, a_wsh, a_wmax;           /* ALNK0 ISR: wall time */
    uint32_t a_nsl, a_nsh, a_nmax;                /* net (wall - TIMER5 inside it) */
    uint32_t a_pre_n, a_pre_max;                  /* runs preempted; the most TIMER5 time inside one run */
    uint32_t a_last, a_pmin, a_pmax;              /* the interval between ALNK0 entries */
    uint32_t a_late_n;                            /* ALNK0 entries that came more than 1/8 later than the shortest interval seen (after the first 16) */
    volatile uint32_t in_alnk, pre_acc;
} opi;
static inline void opi_add(uint32_t *lo, uint32_t *hi, uint32_t d) { const uint32_t l = *lo + d; if (l < d) (*hi)++; *lo = l; }
static inline void opi_t5(uint32_t t0, uint32_t polled)      /* the end of the TIMER5 ISR; t0 = fm1_ticks() at its start */
{
    const uint32_t d = fm1_ticks() - t0;
    opi.magic = 0x49525131u;
    opi.t5_n++; opi_add(&opi.t5_sl, &opi.t5_sh, d); if (d > opi.t5_max) opi.t5_max = d;
    if (polled) { opi.p_n++; opi_add(&opi.p_sl, &opi.p_sh, d); if (d > opi.p_max) opi.p_max = d; }
    if (opi.t5_last) { const uint32_t p = t0 - opi.t5_last; if (!opi.t5_pmin || p < opi.t5_pmin) opi.t5_pmin = p; if (p > opi.t5_pmax) opi.t5_pmax = p; }
    opi.t5_last = t0;
    if (opi.in_alnk) { opi.t5_in_alnk++; opi.pre_acc += d; }
}
static inline uint32_t opi_a_in(void)                        /* the start of the ALNK0 ISR */
{
    const uint32_t t0 = fm1_ticks();
    opi.pre_acc = 0; opi.in_alnk = 1;
    if (opi.a_last) {
        const uint32_t p = t0 - opi.a_last;
        if (!opi.a_pmin || p < opi.a_pmin) opi.a_pmin = p;
        if (opi.a_n > 16u && p > opi.a_pmin + opi.a_pmin / 8u) opi.a_late_n++;
        if (p > opi.a_pmax) opi.a_pmax = p;
    }
    opi.a_last = t0;
    return t0;
}
static inline void opi_a_out(uint32_t t0)                    /* the end of the ALNK0 ISR */
{
    opi.in_alnk = 0;
    const uint32_t w = fm1_ticks() - t0, pre = opi.pre_acc, n = w > pre ? w - pre : 0u;
    opi.a_n++; opi_add(&opi.a_wsl, &opi.a_wsh, w); if (w > opi.a_wmax) opi.a_wmax = w;
    opi_add(&opi.a_nsl, &opi.a_nsh, n); if (n > opi.a_nmax) opi.a_nmax = n;
    if (pre) { opi.a_pre_n++; if (pre > opi.a_pre_max) opi.a_pre_max = pre; }
}
/* the report: 28 words, in this order */
static void opi_words(uint32_t *w)
{
    w[0] = opi.magic == 0x49525131u ? 1u : 0u; w[1] = fm1_ticks();
    w[2] = opi.t5_n; w[3] = opi.t5_sl; w[4] = opi.t5_sh; w[5] = opi.t5_max;
    w[6] = opi.p_n; w[7] = opi.p_sl; w[8] = opi.p_sh; w[9] = opi.p_max;
    w[10] = opi.t5_in_alnk; w[11] = opi.t5_pmin; w[12] = opi.t5_pmax;
    w[13] = opi.a_n; w[14] = opi.a_wsl; w[15] = opi.a_wsh; w[16] = opi.a_wmax;
    w[17] = opi.a_nsl; w[18] = opi.a_nsh; w[19] = opi.a_nmax;
    w[20] = opi.a_pre_n; w[21] = opi.a_pre_max; w[22] = opi.a_pmin; w[23] = opi.a_pmax; w[24] = opi.a_late_n;
    w[25] = 0; w[26] = 0; w[27] = 0;
}
