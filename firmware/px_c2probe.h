/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket WP4 contention probe (research flag OP_C2PROBE, default off: nothing here is compiled into the production image;
 * the header itself is plain C, tests/test_c2probe.c runs its logic on a PC).
 *
 * The question it answers (docs/research/WP4-DESIGN.md section 4): when CPU0 runs real DSP-class work while CPU1 runs the
 * production job, how much does each core slow the other? That number decides whether a dual-core split (A: a pipeline over the
 * chain, B: the ERB bank's bands over both cores) can pay at all.
 *
 * How: CPU0 publishes the block's job as ever. On a "probe" block it then runs a private workload W in short chunks (about
 * 10..100 us each) for as long as CPU1's job runs, and stops as soon as the job is complete (so CPU0 never works past the point
 * it would have been waiting until anyway, plus at most one chunk). A "control" block is the same block without W. The two kinds
 * alternate block by block, and the assignment (which parity is probe) flips every C2P_FLIP blocks, so a drift or a parity bias
 * cannot pass for contention. The workloads run in the order W0 W1 W2 W4 W3 W3 W4 W2 W1 W0 (ABBA), a segment of C2P_SEG_BLOCKS blocks each.
 *   W0 erb     the production ERB bank code (erb_octaves, flash-resident) on a private state: Poly Fuzz's bank, the B candidate's kernel
 *   W1 drive   the production Fuzz Face clipper with its oversampling (drive_block, os_up / os_down) on a private state and
 *              private scratch: the A candidate's heavy block (DRIVE) and the shared px_os_* buffers it must not touch
 *   W2 flash   a straight-line float cascade in flash (not RAM code), 6 KB of code through the instruction cache both cores share
 *   W3 stream  a read-modify-write sweep over 16 KB of the POOL (bus / SRAM pressure, no code to speak of)
 *   W4 ram     (revision 2) W2's twin: the same arithmetic (one inline body), the same data, the same chunk, but the code lives in the RAM
 *              (the build puts c2p_wram in the RAM code window, as the audio path's). W2 against W4 isolates what only the flash code adds
 * Which workloads run is chosen from the host (revision 2): a Control Change (C2P_CC_SEL, value = a mask of bits W0..W4) before the preset
 * change sets c2p_wmask, 0 after a boot (nothing runs until asked). A workload that is not in the mask has no segment. W2 and W4 start every
 * segment from the same reset state and keep a checksum of their first C2P_CHK_N chunk results, the proof on the pedal that the two compute
 * the same numbers. A fault of the second core still ends the whole experiment and is never worked around: the record then holds the fault's
 * registers (C2P_FX words, filled by the main loop: openpocket.c c2p_service).
 * Nothing W touches is the engine's: private states and scratch (px_dsp.c px_c2p_*), guard words around them checked at the end of each
 * segment, the input a private noise buffer. W never writes a_in, a_out, a_res, g_eng or the mailbox.
 *
 * What it records, per workload w and per kind (control / probe), the lines of docs/research/WP4-PROBE.md:
 *   C1 (written by CPU1)  RUN the job (histogram, 4 us bins), PICK publish -> start, TURN publish -> finish, per assignment too
 *   C0 (written by CPU0)  MAKESPAN a_block entry -> the job collected in a_send (histogram, 8 us bins), PUB the cost of publishing
 *                         the job, WAIT the a_collect wait, DET the job's end -> CPU0 sees it (synchronisation latency),
 *                         CHUNK each W chunk's time while CPU1 works (histogram, 1 us bins) and while it does not (alone: after
 *                         the output is copied, on some control blocks with room; and at boot, once, before any audio)
 * STOP: on a block that ends a deadline (makespan above 97 % of the period), a late block, the shed / bypass, a gap above 1.25
 * periods, a failed guard, a loop that ran past 92 % of the period: that workload ends (its other segments are skipped) and the reason is
 * kept. A rejected job, a CPU1 fault or its retirement ends the whole experiment. The experiment runs once per full preset change
 * (a_swc), after a settle of C2P_SETTLE blocks, and then holds its record until the next one.
 *
 * Read-out (PING pages, as E3's): the record is a flat array of words (c2p_word); a PING carries one 12-word page; the pages alternate
 * the status page (page 0) and the data pages in turn. The figure that opens a page is C2P_PAGE_ID | page number (13 bits).
 */
#pragma once
#include <stdint.h>

#define C2P_MAGIC 0xC2500001u
enum { C2P_W_ERB, C2P_W_DRIVE, C2P_W_FLASH, C2P_W_STREAM, C2P_W_RAM, C2P_NWL };
#define C2P_CC_SEL 119u                          /* the Control Change that selects the workloads (a number the MIDI map leaves free) */
#define C2P_WALL ((1u << C2P_NWL) - 1u)
#ifndef C2P_SEG_BLOCKS
#define C2P_SEG_BLOCKS 3072u                     /* blocks a segment (8.9 s) */
#endif
#define C2P_FLIP 256u                            /* blocks between flips of the probe / control assignment */
#define C2P_NSEG 10u
#define C2P_SETTLE 700u                          /* blocks after a full preset change before the experiment starts (2 s) */
#define C2P_ORDER ((0u << 0) | (1u << 3) | (2u << 6) | (4u << 9) | (3u << 12) | (3u << 15) | (4u << 18) | (2u << 21) | (1u << 24) | (0u << 27))
                                                 /* the segments' workloads, 3 bits each, segment 0 lowest: 0 1 2 4 3 3 4 2 1 0 (W2 and W4 are next to each other: ABBA) */
#define C2P_CHK_N 4096u                          /* chunk results of W2 / W4 that go into a segment's checksum */
#define C2P_RUN_BIN 96u                          /* ticks (4 us) */
#define C2P_MK_BIN 192u                          /* ticks (8 us) */
#define C2P_CK_BIN 24u                           /* ticks (1 us) */
#define C2P_RB 801u                              /* the last bin takes the rest */
#define C2P_MB 401u
#define C2P_CB 257u
#define C2P_N_ERB 4u                             /* samples a chunk */
#define C2P_N_DRIVE 8u
#define C2P_N_FLASH 16u
#define C2P_STREAM_WORDS 4096u                   /* words a stream chunk sweeps (16 KB) */
#define C2P_LATE_PCT 97u
#define C2P_LOOP_PCT 92u
#define C2P_PAGE_ID 0x2000u
#define C2P_PAGEW 12u

enum { C2P_IDLE, C2P_SETTLING, C2P_RUN, C2P_DONE, C2P_ABORT };
enum { C2P_WHY_LATE = 1, C2P_WHY_XRUN = 2, C2P_WHY_SHED = 4, C2P_WHY_GAP = 8, C2P_WHY_LOOP = 16, C2P_WHY_GUARD = 32, C2P_WHY_CPU1 = 64 };
/* the scalar fields of one (workload, kind): */
enum { SF_N, SF_RUN_SUM, SF_RUN_MAX, SF_PICK_SUM, SF_PICK_MAX, SF_TURN_SUM, SF_TURN_MAX,
       SF_PUB_SUM, SF_PUB_MAX, SF_MK_SUM, SF_MK_MAX, SF_MK_O95, SF_MK_LATE, SF_DET_SUM, SF_DET_MAX, SF_WAIT_SUM, SF_WAIT_MAX,
       SF_LP_N, SF_LP_TICKS, SF_CK_N, SF_CK_SUM, SF_CK_MAX, SF_AL_N, SF_AL_SUM, SF_AL_MAX, SF_NF };
/* per (workload, assignment, kind): the job's time, to see a bias of the alternation */
enum { AF_N, AF_SUM, AF_MAX, AF_NF };

/* ---- the record ---- */
static uint32_t c2p_s[C2P_NWL][2][SF_NF];
static uint32_t c2p_a[C2P_NWL][2][2][AF_NF];
static uint16_t c2p_hr[C2P_NWL][2][C2P_RB];      /* the job's time (CPU1 writes) */
static uint16_t c2p_hm[C2P_NWL][2][C2P_MB];      /* the makespan */
static uint32_t c2p_hc[C2P_NWL][2][C2P_CB];      /* W's chunk time: [0] while CPU1 works, [1] alone */
static uint32_t c2p_boot[C2P_NWL][4];            /* the boot calibration, alone: min, sum, n, max (ticks a chunk) */
static uint32_t c2p_why[C2P_NWL], c2p_wblk[C2P_NWL];
static volatile uint32_t c2p_wmask;              /* the workloads that run (bits W0..W4); 0 after a boot */
static volatile uint32_t c2p_sel_req, c2p_sel_n; /* a selection from the host (0x100 | mask), handled at the next a_block; how many came */
static uint32_t c2p_rst, c2p_chk_cur, c2p_chk[C2P_NSEG], c2p_chkn[C2P_NSEG];   /* the segment whose reset state was set; W2 / W4 checksums by segment */
static uint32_t c2p_lp_n, c2p_lp_t, c2p_where, c2p_where_k, c2p_abort_t;   /* the last probe loop: chunks, ticks; where the last stop happened */
static void c2p_w_reset(uint32_t w);              /* a workload's reset state at the start of its segment (below; the host test's stub) */
/* the state of the experiment (CPU0's) */
static uint32_t c2p_state, c2p_seg, c2p_k, c2p_settle, c2p_seq, c2p_sw_seen, c2p_amask, c2p_xrun0, c2p_gap_max, c2p_clr;
static uint32_t c2p_t0, c2p_last_t0, c2p_tp0, c2p_tp1, c2p_alone_w, c2p_pend, c2p_loop_over;
/* what CPU0 hands CPU1 with the job (written before fm1_cpu1_run, whose csync publishes it) and what CPU1 hands back */
static struct { volatile uint32_t act, w, cls, asg; } c2p_ctx __attribute__((aligned(32)));
static volatile uint32_t c2p_tend __attribute__((aligned(32)));

static inline __attribute__((always_inline)) uint32_t c2p_w_of(uint32_t seg) { return (C2P_ORDER >> (3u * seg)) & 7u; }

/* ---- the record as words ---- */
#define C2P_O_PAR 12u
#define C2P_O_BOOT 24u
#define C2P_O_F (C2P_O_BOOT + C2P_NWL * 4u)             /* revision 2: the state and the fault's evidence, C2P_NFX words (the C2P_FX_ enum) */
#define C2P_NFX 168u
#define C2P_O_S (C2P_O_F + C2P_NFX)
#define C2P_O_A (C2P_O_S + C2P_NWL * 2u * SF_NF)
#define C2P_O_HC (C2P_O_A + C2P_NWL * 4u * AF_NF)
#define C2P_O_H16 (C2P_O_HC + C2P_NWL * 2u * C2P_CB)
#define C2P_H16_N (C2P_NWL * 2u * (C2P_RB + C2P_MB))    /* u16 values: the run bins, then the makespan's */
#define C2P_NWORDS (C2P_O_H16 + (C2P_H16_N + 1u) / 2u)
#define C2P_NPAGES ((C2P_NWORDS + C2P_PAGEW - 1u) / C2P_PAGEW)

static inline __attribute__((always_inline)) uint32_t c2p_h16(uint32_t i)
{
    if (i < C2P_NWL * 2u * C2P_RB) return (&c2p_hr[0][0][0])[i];
    i -= C2P_NWL * 2u * C2P_RB;
    return i < C2P_NWL * 2u * C2P_MB ? (&c2p_hm[0][0][0])[i] : 0u;
}
/* the F region: words 0..16 are CPU0's live state, the rest is filled by the main loop (openpocket.c c2p_service) and cleared at a new sequence */
enum {
    C2P_FX_WMASK = 0, C2P_FX_WHY = 1 /* ..5: the stop reasons of W0..W4 */, C2P_FX_WBLK = 6 /* ..10: the block each stopped at */,
    C2P_FX_SELN = 11, C2P_FX_LPN = 12, C2P_FX_LPT = 13, C2P_FX_WHERE = 14, C2P_FX_WHERE_K = 15, C2P_FX_ABORT_T = 16,
    C2P_FX_KEY = 17,                                   /* the sequence / fault count the capture below was made for */
    C2P_FX_FLT_COUNT = 18, C2P_FX_FLT_ECHO, C2P_FX_FLT_CPU, C2P_FX_FLT_DBG, C2P_FX_FLT_EMU, C2P_FX_FLT_PC, C2P_FX_FLT_RETS,
    C2P_FX_MB_REQ = 25, C2P_FX_MB_CPL, C2P_FX_MB_REJ, C2P_FX_MB_MIS, C2P_FX_MB_JOBS, C2P_FX_MB_FN, C2P_FX_C1ST, C2P_FX_STK, C2P_FX_SINK = 33, C2P_FX_RNG,
    C2P_FX_ETM0 = 35 /* 5 words: CON, PC0..3 (CPU0's, when the capture ran) */, C2P_FX_ETM1 = 40 /* 5 words: CPU1's bank (held when it was retired) */,
    C2P_FX_CAPT = 45 /* what the capture saw: bit0 fault, bit1 final state, bit2 ETM1 on */,
    C2P_FX_HW = 48 /* three snapshots of 16 words: [0] at the boot, [1] at the start of the run, [2] at the end / stop */, C2P_HW_N = 16,
    C2P_FX_CHK = 96 /* C2P_NSEG segments' checksums, then their counts */, C2P_FX_CHKN = 106,
    C2P_FX_CRASH = 128 /* 1017: the PREVIOUS boot's crash record (fm1_crash, .noinit), copied at the boot: [0] magic seen, [1] count, vec, pc, rets, emu, dbg, sp, psr, icfg, uptime_ms, early [11], etm[4] [12..15];
                          [16] ctx count, [17] ctx pc, [18..33] ctx r0..r15, [34] usp, [35] ssp (the register frame of that crash, when it is still kept) */
};
static uint32_t c2p_fx[C2P_NFX];
static uint32_t c2p_word(uint32_t i, uint32_t cpu1ok)
{
    if (i < C2P_O_PAR) {                                 /* the status page */
        switch (i) {
        case 0: return C2P_MAGIC;
        case 1: return c2p_seq;
        case 2: return c2p_state;
        case 3: return c2p_seg;
        case 4: return c2p_k;
        case 5: return c2p_amask;
        case 6: return c2p_why[0] | c2p_why[1] << 8 | c2p_why[2] << 16 | c2p_why[3] << 24;   /* (W4's: the F region) */
        case 7: return cpu1ok;
        case 8: return c2p_xrun0;
        case 9: return c2p_gap_max;
        case 10: return c2p_seq ? c2p_t0 : 0u;
        default: return c2p_loop_over;
        }
    }
    if (i < C2P_O_BOOT) {
        switch (i - C2P_O_PAR) {
        case 0: return C2P_SEG_BLOCKS;
        case 1: return C2P_FLIP;
        case 2: return C2P_NSEG;
        case 3: return C2P_RUN_BIN;
        case 4: return C2P_MK_BIN;
        case 5: return C2P_CK_BIN;
        case 6: return C2P_RB | C2P_MB << 12 | C2P_CB << 22;
        case 7: return C2P_ORDER;
        case 8: return C2P_N_ERB | C2P_N_DRIVE << 8 | C2P_N_FLASH << 16 | C2P_NWL << 24;
        case 9: return C2P_STREAM_WORDS;
        case 10: return C2P_NWORDS;
        default: return C2P_LATE_PCT | C2P_LOOP_PCT << 8;
        }
    }
    if (i < C2P_O_F) return (&c2p_boot[0][0])[i - C2P_O_BOOT];
    if (i < C2P_O_S) {
        const uint32_t k = i - C2P_O_F;
        if (k == C2P_FX_WMASK) return c2p_wmask;
        if (k >= C2P_FX_WHY && k < C2P_FX_WHY + C2P_NWL) return c2p_why[k - C2P_FX_WHY];
        if (k >= C2P_FX_WBLK && k < C2P_FX_WBLK + C2P_NWL) return c2p_wblk[k - C2P_FX_WBLK];
        switch (k) {
        case C2P_FX_SELN: return c2p_sel_n;
        case C2P_FX_LPN: return c2p_lp_n;
        case C2P_FX_LPT: return c2p_lp_t;
        case C2P_FX_WHERE: return c2p_where;
        case C2P_FX_WHERE_K: return c2p_where_k;
        case C2P_FX_ABORT_T: return c2p_abort_t;
        default: break;
        }
        if (k >= C2P_FX_CHK && k < C2P_FX_CHK + C2P_NSEG) return c2p_chk[k - C2P_FX_CHK];
        if (k >= C2P_FX_CHKN && k < C2P_FX_CHKN + C2P_NSEG) return c2p_chkn[k - C2P_FX_CHKN];
        return c2p_fx[k];
    }
    if (i < C2P_O_A) return (&c2p_s[0][0][0])[i - C2P_O_S];
    if (i < C2P_O_HC) return (&c2p_a[0][0][0][0])[i - C2P_O_A];
    if (i < C2P_O_H16) return (&c2p_hc[0][0][0])[i - C2P_O_HC];
    const uint32_t k = (i - C2P_O_H16) * 2u;
    return c2p_h16(k) | c2p_h16(k + 1u) << 16;
}
/* One page a PING, as E3's (px_e3.h): the editor asks each figure twice (low byte, high byte), so a page is copied once. Even calls
 * give the status page, odd ones the data pages in turn. */
static uint32_t c2p_cyc, c2p_dpg, c2p_cur, c2p_lastp1, c2p_buf[C2P_PAGEW];
static inline __attribute__((always_inline)) uint32_t c2p_ping_start(uint32_t j)
{
    const uint32_t s = (j == 0u && c2p_lastp1 != 1u);
    c2p_lastp1 = j + 1u;
    return s;
}
static void c2p_snap(uint32_t cpu1ok)
{
    c2p_cur = (c2p_cyc++ & 1u) == 0u ? 0u : 1u + c2p_dpg++ % (C2P_NPAGES - 1u);
    for (uint32_t i = 0; i < C2P_PAGEW; i++) {
        const uint32_t n = c2p_cur * C2P_PAGEW + i;
        c2p_buf[i] = n < C2P_NWORDS ? c2p_word(n, cpu1ok) : 0u;
    }
}
static uint32_t c2p_fig(uint32_t j)
{
    if (j == 0u) return C2P_PAGE_ID | c2p_cur;
    const uint32_t k = j - 1u, w = c2p_buf[k / 3u], part = k % 3u;
    return part == 0u ? (w & 0x3FFFu) : part == 1u ? ((w >> 14) & 0x3FFFu) : (w >> 28);
}
#define C2P_NFIG (1u + 3u * C2P_PAGEW)

/* ---- helpers ---- */
static inline __attribute__((always_inline)) uint32_t c2p_bin(uint32_t ticks, uint32_t width, uint32_t nb)
{
    const uint32_t b = ticks / width;
    return b >= nb - 1u ? nb - 1u : b;
}
static inline __attribute__((always_inline)) void c2p_inc16(uint16_t *p) { if (*p != 0xFFFFu) ++*p; }
static inline __attribute__((always_inline)) void c2p_max(uint32_t *m, uint32_t v) { if (v > *m) *m = v; }

/* CPU1, at the end of every job while the experiment runs (dsp_job): start and end of fn, from the timer */
static inline __attribute__((always_inline)) void c2p_c1_done(uint32_t t0, uint32_t t1, uint32_t tpub)
{
    const uint32_t w = c2p_ctx.w, cls = c2p_ctx.cls, asg = c2p_ctx.asg;
    const uint32_t run = t1 - t0, pick = t0 - tpub, turn = t1 - tpub;
    uint32_t *const s = c2p_s[w][cls], *const a = c2p_a[w][asg][cls];
    c2p_inc16(&c2p_hr[w][cls][c2p_bin(run, C2P_RUN_BIN, C2P_RB)]);
    s[SF_RUN_SUM] += run; c2p_max(&s[SF_RUN_MAX], run);
    s[SF_PICK_SUM] += pick; c2p_max(&s[SF_PICK_MAX], pick);
    s[SF_TURN_SUM] += turn; c2p_max(&s[SF_TURN_MAX], turn);
    a[AF_N]++; a[AF_SUM] += run; c2p_max(&a[AF_MAX], run);
    c2p_tend = t1;
}

/* ---- the experiment (CPU0) ---- */
static void c2p_clear_some(void)                       /* a slice of the record a block, so no block pays for all of it */
{
    uint32_t n = 0;
    while (n < 256u && c2p_clr < C2P_NWORDS - C2P_O_S) {
        const uint32_t i = c2p_clr++ + C2P_O_S;
        if (i < C2P_O_A) (&c2p_s[0][0][0])[i - C2P_O_S] = 0u;
        else if (i < C2P_O_HC) (&c2p_a[0][0][0][0])[i - C2P_O_A] = 0u;
        else if (i < C2P_O_H16) (&c2p_hc[0][0][0])[i - C2P_O_HC] = 0u;
        else {
            const uint32_t k = (i - C2P_O_H16) * 2u;
            for (uint32_t q = k; q < k + 2u; q++) {
                if (q < C2P_NWL * 2u * C2P_RB) (&c2p_hr[0][0][0])[q] = 0u;
                else if (q < C2P_H16_N) (&c2p_hm[0][0][0])[q - C2P_NWL * 2u * C2P_RB] = 0u;
            }
        }
        n++;
    }
}
static void c2p_restart(void)
{
    c2p_seq++;
    c2p_state = C2P_SETTLING; c2p_settle = 0; c2p_seg = 0; c2p_k = 0; c2p_amask = 0; c2p_clr = 0;
    c2p_gap_max = 0; c2p_loop_over = 0; c2p_alone_w = 0; c2p_pend = 0; c2p_rst = 0; c2p_chk_cur = 0;
    c2p_lp_n = 0; c2p_lp_t = 0; c2p_where = 0; c2p_where_k = 0; c2p_abort_t = 0;
    for (uint32_t w = 0; w < C2P_NWL; w++) { c2p_why[w] = 0; c2p_wblk[w] = 0; }
    for (uint32_t g = 0; g < C2P_NSEG; g++) { c2p_chk[g] = 0; c2p_chkn[g] = 0; }
    c2p_ctx.act = 0;
}
static void c2p_abort_w(uint32_t w, uint32_t why, uint32_t blk)
{
    c2p_why[w] |= why;
    c2p_where = w | c2p_ctx.cls << 8 | c2p_ctx.asg << 12 | c2p_seg << 16 | why << 24; c2p_where_k = c2p_k; c2p_abort_t = fm1_ticks() - c2p_t0;
    if (!(c2p_amask >> w & 1u)) c2p_wblk[w] = blk;
    c2p_amask |= 1u << w;
    c2p_ctx.act = 0;
    if (why & C2P_WHY_CPU1) c2p_state = C2P_ABORT;
}
#define C2P_GAP_LIM(budget) ((budget) + (budget) / 4u)
/* before the job is published (a_block). now: the tick of a_block's entry. Returns nothing: it sets c2p_ctx (the CPU1 side reads it) */
static inline __attribute__((always_inline)) void c2p_blk_begin(uint32_t now, uint32_t budget, uint32_t blocks, uint32_t sw_changed, uint32_t sw_busy, uint32_t xrun)
{
    const uint32_t gap = c2p_last_t0 ? now - c2p_last_t0 : 0u;
    c2p_last_t0 = now; c2p_t0 = now; c2p_ctx.act = 0; c2p_pend = 0;
    if (c2p_sel_req) { c2p_wmask = c2p_sel_req & C2P_WALL; c2p_sel_req = 0; c2p_restart(); }   /* a selection from the host: the workloads, from the top */
    if (sw_changed) c2p_restart();
    if (gap > c2p_gap_max && c2p_state == C2P_RUN) c2p_gap_max = gap;
    switch (c2p_state) {
    case C2P_SETTLING:
        c2p_clear_some();
        if (!sw_busy && ++c2p_settle >= C2P_SETTLE) { c2p_state = C2P_RUN; c2p_xrun0 = xrun; c2p_seg = 0; c2p_k = 0; }
        return;
    case C2P_RUN: break;
    default: return;
    }
    while (c2p_seg < C2P_NSEG && ((c2p_amask >> c2p_w_of(c2p_seg) & 1u) || !(c2p_wmask >> c2p_w_of(c2p_seg) & 1u))) { c2p_seg++; c2p_k = 0; }
    if (c2p_seg >= C2P_NSEG) { c2p_state = C2P_DONE; return; }
    const uint32_t w = c2p_w_of(c2p_seg);
    if (gap > C2P_GAP_LIM(budget)) { c2p_abort_w(w, C2P_WHY_GAP, blocks); return; }
    if (c2p_rst != c2p_seg + 1u) { c2p_rst = c2p_seg + 1u; c2p_chk_cur = c2p_seg; c2p_w_reset(w); }   /* each segment starts from the same state */
    const uint32_t asg = (c2p_k / C2P_FLIP) & 1u, cls = (c2p_k & 1u) ^ asg;
    c2p_ctx.w = w; c2p_ctx.cls = cls; c2p_ctx.asg = asg; c2p_ctx.act = 1; c2p_pend = 1;
}

/* ---- the workloads that live here (the engine's two are in engine/px_dsp.c: px_c2p_erb_chunk, px_c2p_drive_chunk) ---- */
#ifndef C2P_HOST_WORK
/* W2 flash: 64 biquads in a row, written out (about 6 KB of code, in the flash: no RAM_FW / RAM_DSP entry), 16 samples a chunk */
static float c2p_fz[64][2];
static uint32_t c2p_rng = 2463534242u;
#define C2P_ST(i) { const float b0 = 0.20f + 0.0013f * (float)(i), b1 = 0.35f - 0.0007f * (float)(i), a1 = -0.55f + 0.0009f * (float)(i), a2 = 0.30f - 0.0004f * (float)(i); \
    float *const z = c2p_fz[i]; const float y = b0 * x + z[0]; z[0] = b1 * x - a1 * y + z[1]; z[1] = 0.1f * x - a2 * y; x = y; }
#define C2P_ST4(i) C2P_ST(i) C2P_ST((i) + 1) C2P_ST((i) + 2) C2P_ST((i) + 3)
#define C2P_ST16(i) C2P_ST4(i) C2P_ST4((i) + 4) C2P_ST4((i) + 8) C2P_ST4((i) + 12)
/* the one body both twins expand: the same instructions, the same state (c2p_fz, c2p_rng), the same chunk. Only where the code lives differs */
#define C2P_W2_BODY \
    float acc = 0.0f; \
    for (uint32_t n = 0; n < C2P_N_FLASH; n++) { \
        c2p_rng ^= c2p_rng << 13; c2p_rng ^= c2p_rng >> 17; c2p_rng ^= c2p_rng << 5; \
        float x = (float)(int32_t)c2p_rng * 4.0e-11f + 1.0e-20f; \
        C2P_ST16(0) C2P_ST16(16) C2P_ST16(32) C2P_ST16(48) \
        acc += x * 8.0f; \
    } \
    return acc;
static __attribute__((noinline)) float c2p_wflash(void) { C2P_W2_BODY }   /* W2: in the flash, through the instruction cache both cores share */
static __attribute__((noinline)) float c2p_wram(void) { C2P_W2_BODY }     /* W4: build.sh names it in RAM_FW, so it runs from the RAM code window */
static void c2p_w_reset(uint32_t w)
{
    if (w != C2P_W_FLASH && w != C2P_W_RAM) return;
    for (uint32_t i = 0; i < 64u; i++) { c2p_fz[i][0] = 0.0f; c2p_fz[i][1] = 0.0f; }
    c2p_rng = 2463534242u;
}
static inline __attribute__((always_inline)) void c2p_note(float r)   /* the first C2P_CHK_N chunk results of a segment into its checksum */
{
    const uint32_t g = c2p_chk_cur;
    if (c2p_chkn[g] >= C2P_CHK_N) return;
    union { float f; uint32_t u; } v; v.f = r;
    c2p_chk[g] = c2p_chk[g] * 31u + v.u; c2p_chkn[g]++;
}
/* W3 stream: a read-modify-write sweep of 16 KB of the POOL, starting somewhere else each chunk */
static uint32_t c2p_stm[C2P_STREAM_WORDS] __attribute__((section(".pool.tail.c2p_stm"), aligned(8)));
static uint32_t c2p_stm_at;
static __attribute__((noinline)) uint32_t c2p_wstream(void)
{
    uint32_t acc = 0, at = c2p_stm_at;
    for (uint32_t i = 0; i < C2P_STREAM_WORDS; i++) {
        const uint32_t j = (at + i) & (C2P_STREAM_WORDS - 1u);
        const uint32_t v = c2p_stm[j] * 1664525u + 1013904223u + i;
        c2p_stm[j] = v; acc += v;
    }
    c2p_stm_at = (at + 997u) & (C2P_STREAM_WORDS - 1u);
    return acc;
}
static volatile float c2p_sink_f; static volatile uint32_t c2p_sink_u;
static inline __attribute__((always_inline)) void c2p_chunk(uint32_t w)
{
    switch (w) {
    case C2P_W_ERB: px_c2p_erb_chunk(C2P_ENG); break;
    case C2P_W_DRIVE: px_c2p_drive_chunk(); break;
    case C2P_W_FLASH: { const float r = c2p_wflash(); c2p_sink_f = r; c2p_note(r); break; }
    case C2P_W_RAM: { const float r = c2p_wram(); c2p_sink_f = r; c2p_note(r); break; }
    default: c2p_sink_u = c2p_wstream(); break;
    }
}
#endif

/* after the job is published (a_block): on a probe block, W until the job is complete. now_ticks: fm1_ticks as a function */
static inline __attribute__((always_inline)) void c2p_blk_published(uint32_t budget)
{
    c2p_tp1 = fm1_ticks();
    if (!c2p_ctx.act || !c2p_ctx.cls) return;
    const uint32_t w = c2p_ctx.w, lim = budget / 100u * C2P_LOOP_PCT;
    uint32_t *const s = c2p_s[w][1];
    const uint32_t l0 = fm1_ticks();
    uint32_t n = 0;
    while (fm1_cpu1_busy()) {
        const uint32_t a = fm1_ticks();
        c2p_chunk(w);
        const uint32_t b = fm1_ticks(), d = b - a;
        c2p_hc[w][0][c2p_bin(d, C2P_CK_BIN, C2P_CB)]++;
        s[SF_CK_N]++; s[SF_CK_SUM] += d; c2p_max(&s[SF_CK_MAX], d);
        n++;
        if (b - c2p_t0 > lim) { c2p_loop_over++; c2p_abort_w(w, C2P_WHY_LOOP, 0u); break; }
    }
    s[SF_LP_N] += n; s[SF_LP_TICKS] += fm1_ticks() - l0;
    c2p_lp_n = n; c2p_lp_t = fm1_ticks() - l0;           /* (the last probe loop: when the second core faults, this is its block) */
}
/* a_send, after a_collect: the job is in. tw0: the tick before a_collect */
static inline __attribute__((always_inline)) void c2p_blk_end(uint32_t tw0, uint32_t budget, uint32_t cpu1_bad, uint32_t xrun, uint32_t shed, uint32_t blocks)
{
    if (!c2p_pend) return;
    c2p_pend = 0;
    const uint32_t tn = fm1_ticks(), w = c2p_ctx.w, cls = c2p_ctx.cls;
    uint32_t *const s = c2p_s[w][cls];
    const uint32_t mk = tn - c2p_t0, wait = tn - tw0, det = tn - c2p_tend, pub = c2p_tp1 - c2p_tp0;
    s[SF_N]++;
    s[SF_PUB_SUM] += pub; c2p_max(&s[SF_PUB_MAX], pub);
    s[SF_MK_SUM] += mk; c2p_max(&s[SF_MK_MAX], mk);
    s[SF_WAIT_SUM] += wait; c2p_max(&s[SF_WAIT_MAX], wait);
    s[SF_DET_SUM] += det; c2p_max(&s[SF_DET_MAX], det);
    if (mk > budget / 100u * 95u) s[SF_MK_O95]++;
    if (mk > budget) s[SF_MK_LATE]++;
    c2p_inc16(&c2p_hm[w][cls][c2p_bin(mk, C2P_MK_BIN, C2P_MB)]);
    uint32_t why = 0;
    if (cpu1_bad) why |= C2P_WHY_CPU1;
    if (mk > budget / 100u * C2P_LATE_PCT) why |= C2P_WHY_LATE;
    if (xrun != c2p_xrun0) why |= C2P_WHY_XRUN;
    if (shed) why |= C2P_WHY_SHED;
    if (why) { c2p_abort_w(w, why, blocks); return; }
    if (c2p_state != C2P_RUN || (c2p_amask >> w & 1u)) return;
    if (cls == 0u && (c2p_k & 7u) == 0u && mk + 6u * c2p_boot[w][3] < budget / 100u * 80u) c2p_alone_w = w + 1u;
    if (++c2p_k >= C2P_SEG_BLOCKS) {
        c2p_k = 0; c2p_seg++;
        if (!px_c2p_guard_ok()) c2p_abort_w(w, C2P_WHY_GUARD, blocks);
    }
}
/* the end of a_send, the output copied: CPU1 is idle now. A few chunks of W alone, when the block left room (blk_end decided) */
static inline __attribute__((always_inline)) void c2p_after_send(void)
{
    if (!c2p_alone_w) return;
    const uint32_t w = c2p_alone_w - 1u;
    c2p_alone_w = 0;
    uint32_t *const s = c2p_s[w][0];
    for (uint32_t r = 0; r < 4u; r++) {
        const uint32_t a = fm1_ticks();
        c2p_chunk(w);
        const uint32_t d = fm1_ticks() - a;
        c2p_hc[w][1][c2p_bin(d, C2P_CK_BIN, C2P_CB)]++;
        s[SF_AL_N]++; s[SF_AL_SUM] += d; c2p_max(&s[SF_AL_MAX], d);
    }
}
/* at boot, after the engine's init and before audio: each workload alone (CPU1 idle in its polling loop), 16 x 8 chunks */
static void c2p_boot_cal(void)
{
    for (uint32_t w = 0; w < C2P_NWL; w++) {
        for (uint32_t r = 0; r < 4u; r++) c2p_chunk(w);
        uint32_t mn = 0xFFFFFFFFu, sum = 0, mx = 0, n = 0;
        for (uint32_t r = 0; r < 16u * 8u; r++) {
            const uint32_t a = fm1_ticks();
            c2p_chunk(w);
            const uint32_t d = fm1_ticks() - a;
            if (d < mn) mn = d;
            if (d > mx) mx = d;
            sum += d; n++;
        }
        c2p_boot[w][0] = mn; c2p_boot[w][1] = sum; c2p_boot[w][2] = n; c2p_boot[w][3] = mx;
    }
}
