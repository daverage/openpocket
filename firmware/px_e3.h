/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket WP2-E3: the per-service timing record (research flag OP_E3, default off: nothing here is compiled into
 * the production image; the header itself is plain C so tests/test_e3.c runs it on a PC).
 *
 * What it measures, with the chip's own free-running TIMER4 (24 ticks per microsecond, readable by both cores, the
 * clock fm1_ticks() and the research C1STAT counters already use; no new hardware, no new interrupt):
 *   CPU1 (written by CPU1)  C1_RUN   the job: fn(arg) on CPU1, start to end
 *                           C1_PICK  CPU0 published the job -> CPU1 started it (CPU1's scheduling latency)
 *                           C1_TURN  CPU0 published the job -> CPU1 finished it
 *   CPU0 (written by CPU0)  C0_WAIT  CPU0 blocked in fm1_cpu1_wait for the job (0 = the job was ready: the deadline held)
 *                           C0_ENC   a_block: the input block's conversion, the tuner capture, handing the job over
 *                           C0_DEC   a_send: the output block's copy, USB audio, and the wait for the job
 *                           C0_GAP   between two a_enc entries (nominally one block, A_BUDGET ticks): the audio
 *                                    interrupt's lateness, and a long stall of interrupts (a preset being set)
 * For each: n (calls), max (since boot), over (calls above the metric's limit), and a window of E3_WIN calls: the
 * window's max and sum, and for the last completed window lmax, lsum (mean = lsum / E3_WIN) and lsum_max (the worst
 * completed window's sum: the worst sustained load), nwin (windows completed). One writer per word; the reader
 * (the main loop's PING answer) copies single words, so a snapshot can straddle a window roll (one window's worth of
 * inconsistency between words); every word on its own is whole.
 * A value is clamped to E3_CLAMP ticks (174 ms) so a window's sum cannot overflow 32 bits.
 */
#pragma once
#include <stdint.h>

#define E3_WIN 1024u
#define E3_CLAMP 0x3FFFFFu
#define E3_W 10u                                /* words per metric (struct e3_t) */
#ifndef OP_E3_SPLIT
#define OP_E3_SPLIT 0
#endif
#if OP_E3_SPLIT         /* WP5: where the block's fixed cost goes (docs/research/WP5-BLOCK-OVERHEAD.md); the job's phases, written by CPU1 (needs the engine's PX_PHASES; not with OP_WP4_ERB) */
enum { E3_C1_RUN, E3_C1_PICK, E3_C1_TURN,
       E3_C1_SCOMMIT,   /* dsp_block: a_commit (global settings, shed, knob changes) */
       E3_C1_SENG,      /* both px_engine_process calls */
       E3_C1_SOUT,      /* dsp_out: the safety net, mute and fade, volume, the conversion to PCM */
       E3_C1_SLOAD,     /* dsp_load: the load figure and the shed judge */
       E3_C1_PPRE,      /* the engine's, over both calls: the block order and trims */
       E3_C1_PIN,       /* the input stage: DC block, global high-pass, hum, suppressor, triode */
       E3_C1_PBLK,      /* the blocks' loop (every block in the chain, fades included) */
       E3_C1_PPOST,     /* the output stage: global EQ, DC block, patch gain, limiters */
       E3_NC1 };
#else
enum { E3_C1_RUN, E3_C1_PICK, E3_C1_TURN, E3_NC1 };
#endif
#ifndef OP_WP4_ERB
#define OP_WP4_ERB 0
#endif
#if OP_WP4_ERB          /* WP4 design B (docs/research/WP4-IMPLEMENTATION.md): the master's own figures, one record per block the engine ran as the master */
enum { E3_C0_WAIT, E3_C0_ENC, E3_C0_DEC, E3_C0_GAP,
       E3_C0_WMAKE,     /* dsp_block's makespan on CPU0 (start of the block's DSP to its end: both passes, the serial parts, the reduction) */
       E3_C0_WJ0,       /* the master's wait at the join of pass B1 (0 = the helper was done first); WJ0, WJ1, WRED, WM: the block's second engine call */
       E3_C0_WJ1,       /* ... of pass B2 */
       E3_C0_WRED,      /* the serial tail after B2's join: the helper's terms added in band order, the closing expression, the voicing filters */
       E3_C0_WFELL,     /* passes the master had to finish itself (a post not taken, or the helper failed): 0..4 a block (two engine calls of two passes) */
       E3_C0_WM,        /* the split: the first band of the helper's range (of 36) */
#ifdef OP_WP4_CHECK
#if OP_WP4_CHECK
       E3_C0_WCHK,      /* the parity image only: CPU1's single-core re-run of a sampled call against the two-core result: n checks, over = checks that differed, max = worst (output words | 1<<16 if the state differed) */
       E3_C0_WCHKX,     /* ... samples without a verdict (CPU1 busy or retired, or a knob changed under the check) */
#endif
#endif
       E3_NC0 };
#else
enum { E3_C0_WAIT, E3_C0_ENC, E3_C0_DEC, E3_C0_GAP, E3_NC0 };
#endif
#define E3_NMETRIC (E3_NC1 + E3_NC0)

#define E3_PERIOD (128u * 1000000u / 44100u * 24u)   /* one audio block in ticks: px_audio.h A_BUDGET (69,648) */
/* the limits "over" counts calls above: RUN and TURN the block period (a job longer than that is a late block); PICK 100 us;
 * WAIT 1 us (any real wait: the job was not ready); ENC and DEC a quarter of the period; GAP a quarter late */
#define E3_LIM_RUN E3_PERIOD
#define E3_LIM_PICK (100u * 24u)
#define E3_LIM_TURN E3_PERIOD
#define E3_LIM_WAIT 24u
#define E3_LIM_ENC (E3_PERIOD / 4u)
#define E3_LIM_DEC (E3_PERIOD / 4u)
#define E3_LIM_GAP (E3_PERIOD + E3_PERIOD / 4u)

typedef struct { uint32_t n, max, over, wn, wmax, wsum, lmax, lsum, lsum_max, nwin; } e3_t;

/* the CPU1 and CPU0 metrics each on cache lines of their own (one writer per line) */
static e3_t e3_c1[E3_NC1] __attribute__((aligned(32)));
static e3_t e3_c0[E3_NC0] __attribute__((aligned(32)));
static uint32_t e3_gap_last;                    /* CPU0: the last a_enc entry (0 = none yet) */

static inline __attribute__((always_inline)) void e3_add(e3_t *m, uint32_t v, uint32_t lim)
{
    if (v > E3_CLAMP) v = E3_CLAMP;
    m->n++;
    if (v > m->max) m->max = v;
    if (v > lim) m->over++;
    m->wsum += v;
    if (v > m->wmax) m->wmax = v;
    if (++m->wn >= E3_WIN) {                    /* the window rolls */
        m->lmax = m->wmax;
        m->lsum = m->wsum;
        if (m->wsum > m->lsum_max) m->lsum_max = m->wsum;
        m->nwin++;
        m->wn = 0; m->wmax = 0; m->wsum = 0;
    }
}

static void e3_reset(void)
{
    for (uint32_t i = 0; i < E3_NC1; i++) { e3_t z = {0}; e3_c1[i] = z; }
    for (uint32_t i = 0; i < E3_NC0; i++) { e3_t z = {0}; e3_c0[i] = z; }
    e3_gap_last = 0;
}

/* ---- read-out: the snapshot is E3_HDR header words, then each metric's E3_W words in the order above (CPU1's, CPU0's) ---- */
#if OP_E3_SPLIT
#define E3_MAGIC 0x45330002u                    /* "E3", format 2: the WP5 split's metric list */
#else
#define E3_MAGIC 0x45330001u                    /* "E3", format 1 */
#endif
#define E3_HDR 8u                               /* 0 magic, 1 E3_WIN, 2 A_BUDGET (ticks), 3 metrics, 4 blocks, 5 late blocks, 6 CPU1 jobs, 7 self-measured cost (ticks x16: timer read << 16 | e3_add) */
#define E3_NWORDS (E3_HDR + E3_NMETRIC * E3_W)  /* 78 */
#define E3_PAGEW 12u                            /* words a page carries (3 PING figures each) */
#define E3_NPAGES ((E3_NWORDS + E3_PAGEW - 1u) / E3_PAGEW)   /* 7 */
#define E3_PAGE_ID 0x400u                       /* the figure that opens a page: E3_PAGE_ID | page number */

static uint32_t e3_word(uint32_t i, const uint32_t hdr[E3_HDR])
{
    if (i < E3_HDR) return hdr[i];
    i -= E3_HDR;
    const uint32_t m = i / E3_W, f = i % E3_W;
    const e3_t *e = m < E3_NC1 ? &e3_c1[m] : &e3_c0[m - E3_NC1];
    const uint32_t *w = &e->n;                  /* (the struct is ten u32 in this order) */
    return w[f];
}
/* One page a PING. The editor asks ed_prof(k) twice for every figure (the low byte, then the high byte), and the words change
 * under it (CPU1 writes them), so a page is copied once, at the start of a PING's extras, and both calls read the copy:
 * no torn figure, and the page id always belongs to the data. e3_ping_start(j) is true for the first figure's first call
 * of a PING (whether the figures are asked once or twice each). */
static uint32_t e3_pg, e3_cur, e3_lastp1, e3_buf[E3_PAGEW];
static inline uint32_t e3_ping_start(uint32_t j)
{
    const uint32_t s = (j == 0u && e3_lastp1 != 1u);
    e3_lastp1 = j + 1u;
    return s;
}
static void e3_snap(const uint32_t hdr[E3_HDR])         /* the next page's words, copied once */
{
    e3_cur = e3_pg++ % E3_NPAGES;
    for (uint32_t i = 0; i < E3_PAGEW; i++) {
        const uint32_t n = e3_cur * E3_PAGEW + i;
        e3_buf[i] = n < E3_NWORDS ? e3_word(n, hdr) : 0u;
    }
}
/* the page's figure j (0 = the page id; then 3 per word: bits 0-13, 14-27, 28-31) */
static uint32_t e3_fig(uint32_t j)
{
    if (j == 0u) return E3_PAGE_ID | e3_cur;
    const uint32_t k = j - 1u, w = e3_buf[k / 3u], part = k % 3u;
    return part == 0u ? (w & 0x3FFFu) : part == 1u ? ((w >> 14) & 0x3FFFu) : (w >> 28);
}
#define E3_NFIG (1u + 3u * E3_PAGEW)            /* the figures one PING adds: 37 */
