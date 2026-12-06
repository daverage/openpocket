/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket WP2-K6: the watchdog capture's read-out (research flag OP_K6, default off; the record itself is op_wd in fm1_sys.h:
 * 30 words for the previous boot, 30 for this one, written as plain stores by the arming code, the feed, the interrupt hook
 * and the main loop). Paged like E7: K6_NW words, one page of 12 words (3 figures each, page id 0x600|page) a PING.
 *   0 magic, 1 strikes, 2 the system-side register 0x13E04 now, 3 the deliberate-fault flag, 4 OP_K6_TEST, 5 spare
 *   6-35 the previous boot's record (op_wd.prev), 36-65 this boot's (op_wd.cur); their words are documented at op_wd in fm1_sys.h
 *   66-71 spare
 */
#pragma once
#include <stdint.h>

#define K6_MAGIC 0x4B360001u                    /* "K6", format 1 */
#define K6_NW 72u
#define K6_PAGEW 12u
#define K6_NPAGES (K6_NW / K6_PAGEW)            /* 6 */
#define K6_PAGE_ID 0x600u                       /* the figure that opens a page: K6_PAGE_ID | page number */
#define K6_NFIG (1u + 3u * K6_PAGEW)            /* the figures one PING adds: 37 */

static uint32_t k6_w[K6_NW];                    /* the record, gathered at a round's first page */
static uint32_t k6_pg, k6_cur, k6_lastp1, k6_buf[K6_PAGEW];

static inline uint32_t k6_ping_start(uint32_t j)   /* true at a PING's first call for figure 0 (the editor asks each figure twice) */
{
    const uint32_t s = (j == 0u && k6_lastp1 != 1u);
    k6_lastp1 = j + 1u;
    return s;
}
/* the next page: true when it is the round's first (the caller then gathers k6_w before k6_snap) */
static inline uint32_t k6_round_start(void) { return k6_pg % K6_NPAGES == 0u; }
static void k6_snap(void)                       /* the next page's words copied once */
{
    k6_cur = k6_pg++ % K6_NPAGES;
    for (uint32_t i = 0; i < K6_PAGEW; i++) k6_buf[i] = k6_w[k6_cur * K6_PAGEW + i];
}
static uint32_t k6_fig(uint32_t j)              /* the page's figure j (0 = the page id; then 3 per word: bits 0-13, 14-27, 28-31) */
{
    if (j == 0u) return K6_PAGE_ID | k6_cur;
    const uint32_t k = j - 1u, w = k6_buf[k / 3u], part = k % 3u;
    return part == 0u ? (w & 0x3FFFu) : part == 1u ? ((w >> 14) & 0x3FFFu) : (w >> 28);
}
