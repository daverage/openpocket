/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket WP2-E7: read-only on-device diagnostics (research flag OP_E7, default off: nothing here is compiled into the
 * production image; the header is plain C so tests/test_e7.c runs it on a PC).
 *
 * One record of E7_NW words, gathered in one go (openpocket.c e7_collect) when the reader starts a round, then handed out a
 * page a PING in the PING extras (after the blocks' shares, and after E3's page when OP_E3 is on): E7_NPAGES pages of
 * E7_PAGEW words, 3 figures a word (14, 14, 4 bits), a page's first figure 0x500|page. Everything is READ: the crash record
 * (.noinit, as the last crash left it), the boot-time supply levels and reset source, the live supply levels and the P33's
 * analog registers, the clock registers (system clock source, mux, dividers, PLL1, PLL0, flash divider, CPU1 control), the
 * second core's state and mailbox, the audio loop's own record and the last crash's register frame. No register is written,
 * no clock, voltage or interrupt priority is touched. E7 times its own collection (E7_W_COST: ticks, the largest since boot)
 * so what the read-out costs is on the record.
 *
 * Word map (index: content):
 *   0 magic E7_MAGIC; 1 uptime ms; 2 audio blocks; 3 largest collection (ticks); 4 collections done
 *   5 CPU1 flags: bit0 on, 4-7 why it is off, 8-15 faults; 6-10 mailbox request, complete, rejected, misread, jobs
 *   11 crash: count (0 = no valid record); 12 pc; 13 rets; 14 vec; 15 emu; 16 dbg; 17 sp; 18 psr; 19 icfg; 20 uptime ms; 21 early
 *   22-25 the four ETM pcs
 *   26 stage; 27 blocks; 28 load; 29 peak; 30 nans; 31 c1; 32 loops; 33 crash_seen; 34 safe (the audio loop's record)
 *   35 boot: vdc0 | vdc1<<8 | sys0<<16 | sys1<<24 (levels); 36 boot: dcdc | rst<<8 | pinr<<16
 *   37 live: VDC14 level | SYSVDD level<<8 | P33 RST_SRC<<16 (sticky: the last reset's bits stay); 38 P33 ANA_CON0-3; 39 ANA_CON4-7; 40 ANA_CON8, 9, PINR_CON (0x94)
 *   41-48 clock registers 0x10014 SYS_CLK_CON, 0x1000C CLK_MUX, 0x10008 HSB/LSB_DIV, 0x119A8 PLL1_CON0, 0x119AC PLL1_CON1,
 *         0x119A0 PLL0_CON0, 0x40204 flash divider, 0x1EEE004 CPU1 control
 *   49 the system-side reset source (0x100C0)
 *   50 the crash frame's count (0 = none for the last crash); 51 pc; 52-67 r0-r15; 68 usp; 69 ssp
 *   70-71 spare
 *   72-95 WP3 CPU1 wake record (OP_C1W, else 0): 72-83 CPU0's words (fm1_cpu1.h: magic, cfg = level | src<<4 | boot count<<8, pends, repends, latch after the first pend,
 *         failure why/cpu/echoes/rejected, live latch 0x1EEF1A0, first CPU1 fault's EMU_MSG and DBG_MSG), 84-95 CPU1's (stage bits, handler entries, idles, idle returns, icfg after the gate and
 *         after sti, bank word, taken, failure pc, rets, fault count, stack used); 96-119 the same two groups of the boot before
 */
#pragma once
#include <stdint.h>

#define E7_MAGIC 0x45370002u                    /* "E7", format 2 (WP3: words 72-119) */
#define E7_NW 120u
#define E7_PAGEW 12u
#define E7_NPAGES (E7_NW / E7_PAGEW)            /* 10 */
#define E7_PAGE_ID 0x500u                       /* the figure that opens a page: E7_PAGE_ID | page number */
#define E7_NFIG (1u + 3u * E7_PAGEW)            /* the figures one PING adds: 37 */
#define E7_W_COST 3u

static uint32_t e7_w[E7_NW];                    /* the record, gathered at a round's first page */
static uint32_t e7_pg, e7_cur, e7_lastp1, e7_buf[E7_PAGEW];

static inline uint32_t e7_ping_start(uint32_t j)   /* true at a PING's first call for figure 0 (the editor asks each figure twice) */
{
    const uint32_t s = (j == 0u && e7_lastp1 != 1u);
    e7_lastp1 = j + 1u;
    return s;
}
/* the next page: true when it is the round's first (the caller then gathers e7_w before e7_snap) */
static inline uint32_t e7_round_start(void) { return e7_pg % E7_NPAGES == 0u; }
static void e7_snap(void)                       /* the next page's words copied once */
{
    e7_cur = e7_pg++ % E7_NPAGES;
    for (uint32_t i = 0; i < E7_PAGEW; i++) e7_buf[i] = e7_w[e7_cur * E7_PAGEW + i];
}
static uint32_t e7_fig(uint32_t j)              /* the page's figure j (0 = the page id; then 3 per word: bits 0-13, 14-27, 28-31) */
{
    if (j == 0u) return E7_PAGE_ID | e7_cur;
    const uint32_t k = j - 1u, w = e7_buf[k / 3u], part = k % 3u;
    return part == 0u ? (w & 0x3FFFu) : part == 1u ? ((w >> 14) & 0x3FFFu) : (w >> 28);
}
