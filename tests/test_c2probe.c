/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket WP4 contention probe: host test of the experiment's logic (firmware/px_c2probe.h): the ABBA schedule, the flip of
 * the probe / control assignment, the record's words and their PING pages, who writes what, the stop conditions, the clearing.
 *   cc -O1 -Wall -Ifirmware tests/test_c2probe.c -o build/test_c2probe && build/test_c2probe
 * (The workloads themselves, their ownership of their state and their effect on the engine: tests/engine/c2probe_test.c.)
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define C2P_HOST_WORK 1
static uint32_t now;
static uint32_t fm1_ticks(void) { return now; }
static int busy_left;
static int fm1_cpu1_busy(void) { return busy_left-- > 0; }
static int guard_ok = 1;
static int px_c2p_guard_ok(void) { return guard_ok; }
static uint32_t chunk_calls[8], chunk_dt = 1000;
static void c2p_chunk(uint32_t w);
#include "px_c2probe.h"
static void c2p_chunk(uint32_t w) { chunk_calls[w]++; now += chunk_dt; }
static uint32_t rst_log[32], rst_n;                       /* the workloads' reset calls, in order (the segment starts) */
static void c2p_w_reset(uint32_t w) { if (rst_n < 32u) rst_log[rst_n] = w; rst_n++; }

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); fails++; } } while (0)
#define BUDGET 69648u

/* one audio block as the firmware runs it: begin, publish, (the probe loop), CPU1's job, the collect, the end */
static uint32_t blocks, xrun;
static void block(uint32_t job_ticks, uint32_t sw_change, uint32_t cpu1_bad, uint32_t extra_wait)
{
    const uint32_t t0 = now;
    c2p_blk_begin(t0, BUDGET, blocks, sw_change, 0u, xrun);
    c2p_tp0 = now; now += 20;                              /* the publish */
    const uint32_t tpub = now;
    busy_left = (int)(job_ticks / (chunk_dt ? chunk_dt : 1));   /* the job runs this many chunks' time while CPU0 is in the loop */
    c2p_blk_published(BUDGET);
    if (c2p_ctx.act) {                                      /* CPU1's side (it ran beside the loop) */
        const uint32_t s1 = tpub + 3;
        c2p_c1_done(s1, s1 + job_ticks, tpub);
    }
    const uint32_t end_job = tpub + 3 + job_ticks;
    if (now < end_job) now = end_job;
    const uint32_t tw0 = now;
    now += extra_wait + 2;
    c2p_blk_end(tw0, BUDGET, cpu1_bad, xrun, 0u, blocks);
    c2p_after_send();
    blocks++;
    now = t0 + BUDGET;                                      /* the next block */
}

int main(void)
{
    /* the record: the layout covers the words, in order, and the page ids fit */
    CHECK(C2P_NWORDS > C2P_O_H16 && C2P_NPAGES < 8192u, "layout");
    CHECK(10u + 37u + C2P_NFIG < 128u, "PING figure count (ED_PROF) stays a 7-bit count even with E3's page");
    {
        const uint32_t want[10] = {0, 1, 2, 4, 3, 3, 4, 2, 1, 0};
        uint32_t ok = C2P_NSEG == 10u && C2P_NWL == 5u;
        for (uint32_t i = 0; i < 10u; i++) ok &= c2p_w_of(i) == want[i];
        CHECK(ok, "ABBA order: W0 W1 W2 W4 W3 W3 W4 W2 W1 W0 (the flash and RAM twins side by side)");
    }
    CHECK(C2P_CC_SEL == 119u && C2P_WALL == 31u, "selection constants");
    CHECK(c2p_bin(0, 96, 801) == 0 && c2p_bin(95, 96, 801) == 0 && c2p_bin(96, 96, 801) == 1 && c2p_bin(96u * 800u, 96, 801) == 800 && c2p_bin(0xFFFFFFF0u, 96, 801) == 800, "bin edges, overflow bin");

    /* who writes what: CPU1's end-of-job hook touches its own words only */
    memset(c2p_s, 0, sizeof c2p_s); memset(c2p_a, 0, sizeof c2p_a); memset(c2p_hr, 0, sizeof c2p_hr); memset(c2p_hm, 0, sizeof c2p_hm); memset(c2p_hc, 0, sizeof c2p_hc);
    static uint32_t before[C2P_NWORDS], after[C2P_NWORDS];
    for (uint32_t i = 0; i < C2P_NWORDS; i++) before[i] = c2p_word(i, 0);
    c2p_ctx.w = 1; c2p_ctx.cls = 1; c2p_ctx.asg = 1; c2p_ctx.act = 1;
    c2p_c1_done(100u, 100u + 960u, 90u);
    for (uint32_t i = 0; i < C2P_NWORDS; i++) after[i] = c2p_word(i, 0);
    uint32_t changed = 0, bad = 0;
    for (uint32_t i = C2P_O_PAR; i < C2P_NWORDS; i++) if (before[i] != after[i]) {
        changed++;
        const uint32_t sb = C2P_O_S + (1u * 2u + 1u) * SF_NF, ab = C2P_O_A + ((1u * 2u + 1u) * 2u + 1u) * AF_NF;
        const uint32_t hb = C2P_O_H16 + (((1u * 2u + 1u) * C2P_RB + 960u / C2P_RUN_BIN) / 2u);
        const int ok = (i >= sb && i < sb + SF_NF && (i - sb == SF_RUN_SUM || i - sb == SF_RUN_MAX || i - sb == SF_PICK_SUM || i - sb == SF_PICK_MAX || i - sb == SF_TURN_SUM || i - sb == SF_TURN_MAX))
                    || (i >= ab && i < ab + AF_NF) || i == hb;
        if (!ok) { bad++; printf("  CPU1 hook changed word %u\n", i); }
    }
    CHECK(bad == 0 && changed > 0, "CPU1 writes only its own words");
    CHECK(c2p_s[1][1][SF_RUN_SUM] == 960u && c2p_s[1][1][SF_PICK_SUM] == 10u && c2p_s[1][1][SF_TURN_SUM] == 970u && c2p_a[1][1][1][AF_N] == 1u && c2p_tend == 1060u, "CPU1 hook values");
    c2p_ctx.act = 0;

    /* a whole experiment: settle, ten segments, done (every workload selected: a boot selects none, see below) */
    c2p_wmask = C2P_WALL;
    c2p_state = C2P_IDLE; c2p_sw_seen = 0; blocks = 0;
    block(30000u, 1u, 0u, 0u);                              /* a full preset change: the experiment starts (settling) */
    CHECK(c2p_state == C2P_SETTLING && c2p_seq == 1u, "settling after the change");
    uint32_t settled = 0;
    while (c2p_state == C2P_SETTLING && settled < 5000u) { block(30000u, 0u, 0u, 0u); settled++; }
    CHECK(c2p_state == C2P_RUN && settled >= C2P_SETTLE - 2u && settled <= C2P_SETTLE + 2u, "running after the settle");
    uint32_t seen_probe = 0, seen_ctrl = 0;
    for (uint32_t i = 0; i < C2P_NSEG * C2P_SEG_BLOCKS + 10u; i++) {
        const uint32_t k = c2p_k, seg = c2p_seg, st = c2p_state;
        block(30000u, 0u, 0u, 0u);
        if (st == C2P_RUN && seg < C2P_NSEG) {
            const uint32_t asg = (k / C2P_FLIP) & 1u, probe = (k & 1u) ^ asg;
            if (probe) seen_probe++; else seen_ctrl++;
        }
    }
    CHECK(c2p_state == C2P_DONE, "done after ten segments");
    CHECK(rst_n == C2P_NSEG && rst_log[0] == 0 && rst_log[2] == 2 && rst_log[3] == 4 && rst_log[4] == 3 && rst_log[6] == 4 && rst_log[7] == 2 && rst_log[9] == 0, "every segment starts with its workload's reset");
    CHECK(seen_probe == seen_ctrl && seen_probe == C2P_NSEG * C2P_SEG_BLOCKS / 2u, "half the blocks probe, half control");
    for (uint32_t w = 0; w < C2P_NWL; w++) {
        CHECK(c2p_s[w][0][SF_N] == C2P_SEG_BLOCKS && c2p_s[w][1][SF_N] == C2P_SEG_BLOCKS, "two segments of each workload, half and half");
        for (uint32_t asg = 0; asg < 2; asg++)
            CHECK(c2p_a[w][asg][0][AF_N] == C2P_SEG_BLOCKS / 2u && c2p_a[w][asg][1][AF_N] == C2P_SEG_BLOCKS / 2u, "each assignment holds half of each kind: the alternation is balanced");
        CHECK(c2p_s[w][1][SF_CK_N] > 0 && c2p_s[w][1][SF_LP_N] == c2p_s[w][1][SF_CK_N], "the loop ran chunks on probe blocks");
        CHECK(c2p_s[w][0][SF_CK_N] == 0 && c2p_s[w][0][SF_LP_N] == 0, "none on control blocks");
        CHECK(c2p_s[w][0][SF_AL_N] > 0 && c2p_s[w][1][SF_AL_N] == 0, "alone samples only after control blocks");
        CHECK(c2p_s[w][0][SF_MK_LATE] == 0 && c2p_why[w] == 0, "no stop");
    }
    CHECK(c2p_amask == 0, "no workload stopped");
    if (getenv("C2P_WORDS")) {                              /* the record as the reader gets it, for tests/test_c2probe_reader.mjs */
        FILE *f = fopen(getenv("C2P_WORDS"), "w");
        for (uint32_t i = 0; f && i < C2P_NWORDS; i++) fprintf(f, "%u\n", c2p_word(i, 0x101u));
        if (f) fclose(f);
    }
    /* the flip: the first 256 blocks of a segment have the probe on odd blocks, the next 256 on even ones */
    CHECK((((0u / C2P_FLIP) & 1u) ^ 1u) == 1u && (((256u / C2P_FLIP) & 1u) ^ 1u) == 0u && (((257u / C2P_FLIP) & 1u) ^ 1u) == 0u && (((256u / C2P_FLIP) & 1u) ^ 0u) == 1u, "assignment arithmetic");

    /* the pages: status and data pages in turn, every word reconstructs */
    static uint32_t got[C2P_NWORDS]; static uint8_t have[C2P_NWORDS];
    memset(have, 0, sizeof have);
    c2p_cyc = 0; c2p_dpg = 0; c2p_lastp1 = 0;
    uint32_t status_pages = 0;
    for (uint32_t t = 0; t < 2u * C2P_NPAGES + 4u; t++) {
        c2p_snap(0x101u);
        /* the editor asks each figure twice; the same page both times */
        const uint32_t id = c2p_fig(0);
        CHECK((id & 0xF000u) == C2P_PAGE_ID, "page id range");
        const uint32_t pg = id & 0xFFFu;
        if (pg == 0u) status_pages++;
        for (uint32_t i = 0; i < C2P_PAGEW; i++) {
            const uint32_t w = c2p_fig(1u + 3u * i) | c2p_fig(2u + 3u * i) << 14 | c2p_fig(3u + 3u * i) << 28;
            const uint32_t n = pg * C2P_PAGEW + i;
            if (n < C2P_NWORDS) { got[n] = w; have[n] = 1; }
        }
    }
    uint32_t mism = 0, miss = 0;
    for (uint32_t i = 0; i < C2P_NWORDS; i++) { if (!have[i]) miss++; else if (got[i] != c2p_word(i, i == 7 ? 0x101u : 0u) && i != 7) mism++; }
    CHECK(miss == 0 && mism == 0, "every word of the record comes through the pages");
    CHECK(status_pages >= C2P_NPAGES, "the status page comes up every other PING");
    CHECK(c2p_word(0, 0) == C2P_MAGIC && c2p_word(2, 0) == C2P_DONE && c2p_word(1, 0) == 1u, "status words");

    /* a new full change clears the record, a slice a block, and starts again */
    block(30000u, 1u, 0u, 0u);
    CHECK(c2p_seq == 2u && c2p_state == C2P_SETTLING, "restart: new sequence");
    for (uint32_t i = 0; i < 80u; i++) block(30000u, 0u, 0u, 0u);
    uint32_t nz = 0;
    for (uint32_t i = C2P_O_S; i < C2P_NWORDS; i++) if (c2p_word(i, 0)) nz++;
    CHECK(nz == 0, "the record is cleared by the end of the settle");
    for (uint32_t i = 0; i < C2P_SETTLE; i++) block(30000u, 0u, 0u, 0u);

    /* stop conditions */
    for (uint32_t i = 0; i < 10u; i++) block(30000u, 0u, 0u, 0u);
    block(30000u, 0u, 0u, 80000u);                          /* a block ending past the deadline (workload 0, segment 0) */
    CHECK((c2p_amask & 1u) && (c2p_why[0] & C2P_WHY_LATE), "late block stops its workload");
    for (uint32_t i = 0; i < 3u * C2P_SEG_BLOCKS; i++) block(30000u, 0u, 0u, 0u);
    CHECK(c2p_seg >= 1u && c2p_s[0][0][SF_N] + c2p_s[0][1][SF_N] < C2P_SEG_BLOCKS && !(c2p_amask & 2u), "the other workloads go on, the stopped one is skipped");
    const uint32_t seg_before = c2p_seg;
    block(30000u, 0u, 1u, 0u);                              /* the second core retired / a misread */
    CHECK(c2p_state == C2P_ABORT && (c2p_why[c2p_w_of(seg_before)] & C2P_WHY_CPU1), "CPU1 trouble ends the experiment");
    block(30000u, 0u, 0u, 0u);
    CHECK(c2p_ctx.act == 0, "no probing after it");

    /* a restart after ABORT: a full change starts it again */
    block(30000u, 1u, 0u, 0u);
    CHECK(c2p_state == C2P_SETTLING && c2p_amask == 0, "a new change restarts after an abort");
    for (uint32_t i = 0; i < C2P_SETTLE + 80u; i++) block(30000u, 0u, 0u, 0u);
    xrun++;                                                 /* a late block elsewhere (a_xrun) */
    block(30000u, 0u, 0u, 0u);
    CHECK(c2p_amask != 0 && (c2p_why[0] & C2P_WHY_XRUN), "an xrun stops the workload");
    /* a gap above 1.25 periods */
    block(30000u, 1u, 0u, 0u);
    for (uint32_t i = 0; i < C2P_SETTLE + 80u; i++) block(30000u, 0u, 0u, 0u);
    c2p_last_t0 = now - BUDGET - BUDGET / 2u - 1u;            /* the previous a_block was 1.5 periods ago */
    block(30000u, 0u, 0u, 0u);
    CHECK(c2p_why[0] & C2P_WHY_GAP, "a gap stops the workload");
    /* a guard failure at a segment's end */
    block(30000u, 1u, 0u, 0u);
    for (uint32_t i = 0; i < C2P_SETTLE + 80u; i++) block(30000u, 0u, 0u, 0u);
    guard_ok = 0;
    for (uint32_t i = 0; i < C2P_SEG_BLOCKS + 2u; i++) block(30000u, 0u, 0u, 0u);
    CHECK(c2p_why[0] & C2P_WHY_GUARD, "a broken guard stops the workload");
    guard_ok = 1;
    /* a loop that does not end (the job never completes): it stops at 92 % of the period, never spins the interrupt on */
    block(30000u, 1u, 0u, 0u);
    for (uint32_t i = 0; i < C2P_SETTLE + 80u; i++) block(30000u, 0u, 0u, 0u);
    {
        chunk_dt = 5000u;
        uint32_t guard = 0;
        while (c2p_ctx.cls == 0u || !c2p_ctx.act) { block(30000u, 0u, 0u, 0u); if (++guard > 8) break; }
        const uint32_t t0 = now;
        c2p_blk_begin(t0, BUDGET, blocks, 0u, 0u, xrun);
        while (!c2p_ctx.cls) { block(30000u, 0u, 0u, 0u); c2p_blk_begin(now, BUDGET, blocks, 0u, 0u, xrun); }
        c2p_tp0 = now; now += 20; busy_left = 1000000;
        const uint32_t l0 = now;
        c2p_blk_published(BUDGET);
        CHECK(now - l0 <= BUDGET / 100u * C2P_LOOP_PCT + chunk_dt, "the loop is capped near 92 % of the period");
        CHECK(c2p_loop_over >= 1u && (c2p_why[c2p_ctx.w] & C2P_WHY_LOOP), "an overrunning loop stops its workload");
        chunk_dt = 1000u;
    }
    /* the boot calibration */
    chunk_dt = 777u;
    c2p_boot_cal();
    CHECK(c2p_boot[0][0] == 777u && c2p_boot[3][3] == 777u && c2p_boot[4][3] == 777u && c2p_boot[2][2] == 128u && c2p_boot[4][2] == 128u, "boot calibration: min, max, n");

    /* revision 2: the host chooses the workloads (a Control Change, taken at the next a_block); a boot selects none */
    chunk_dt = 1000u; c2p_amask = 0; c2p_wmask = 0; c2p_sel_req = 0;
    block(30000u, 1u, 0u, 0u);
    for (uint32_t i = 0; i < C2P_SETTLE + 20u; i++) block(30000u, 0u, 0u, 0u);
    CHECK(c2p_state == C2P_DONE && c2p_seg == C2P_NSEG && c2p_ctx.act == 0, "nothing selected: the experiment ends at once, no block is probed");
    {
        const uint32_t seq0 = c2p_seq; rst_n = 0;
        c2p_sel_req = 0x100u | 0x14u; c2p_sel_n++;           /* W2 and W4 */
        block(30000u, 0u, 0u, 0u);
        CHECK(c2p_wmask == 0x14u && c2p_state == C2P_SETTLING && c2p_seq == seq0 + 1u && c2p_sel_req == 0u, "a selection sets the mask and starts the experiment over");
        CHECK(c2p_word(C2P_O_F + C2P_FX_WMASK, 0) == 0x14u && c2p_word(C2P_O_F + C2P_FX_SELN, 0) == c2p_sel_n, "the mask and the selection count are in the record");
        for (uint32_t i = 0; i < C2P_SETTLE + 4u * C2P_SEG_BLOCKS + 80u; i++) block(30000u, 0u, 0u, 0u);
        CHECK(c2p_state == C2P_DONE, "W2 + W4 end after their four segments");
        CHECK(c2p_s[2][0][SF_N] == C2P_SEG_BLOCKS && c2p_s[2][1][SF_N] == C2P_SEG_BLOCKS && c2p_s[4][0][SF_N] == C2P_SEG_BLOCKS && c2p_s[4][1][SF_N] == C2P_SEG_BLOCKS, "the selected workloads got their two segments");
        CHECK(c2p_s[0][0][SF_N] + c2p_s[1][1][SF_N] + c2p_s[3][0][SF_N] + c2p_s[3][1][SF_N] == 0u, "the others got none");
        CHECK(rst_n == 4u && rst_log[0] == 2u && rst_log[1] == 4u && rst_log[2] == 4u && rst_log[3] == 2u, "ABBA of the twins: W2 W4 W4 W2");
    }
    c2p_sel_req = 0x100u | 0x1FFu; block(30000u, 0u, 0u, 0u);
    CHECK(c2p_wmask == C2P_WALL, "bits beyond the workloads are dropped");
    c2p_sel_req = 0x100u | 0x04u; block(30000u, 0u, 0u, 0u); rst_n = 0;
    for (uint32_t i = 0; i < C2P_SETTLE + 2u * C2P_SEG_BLOCKS + 80u; i++) block(30000u, 0u, 0u, 0u);
    CHECK(c2p_state == C2P_DONE && rst_n == 2u && rst_log[0] == 2u && rst_log[1] == 2u && c2p_s[2][1][SF_N] == C2P_SEG_BLOCKS, "a single workload runs its two segments alone");
    /* a stop of the second core keeps where it was and when (the F region), and ends the experiment however the mask was set */
    c2p_sel_req = 0x100u | 0x14u; block(30000u, 0u, 0u, 0u);
    for (uint32_t i = 0; i < C2P_SETTLE + 20u; i++) block(30000u, 0u, 0u, 0u);
    block(30000u, 0u, 1u, 0u);
    CHECK(c2p_state == C2P_ABORT && (c2p_why[2] & C2P_WHY_CPU1) && (c2p_where & 255u) == 2u && ((c2p_where >> 24) & C2P_WHY_CPU1), "a second-core stop is attributed to its workload");
    CHECK(c2p_word(C2P_O_F + C2P_FX_WHY + 2u, 0) & C2P_WHY_CPU1, "the stop's reason is in the F region (W2)");

    printf(fails ? "c2probe: %d FAILED\n" : "c2probe: all passed (%u words, %u pages)\n", fails ? fails : (int)C2P_NWORDS, C2P_NPAGES);
    return fails != 0;
}
