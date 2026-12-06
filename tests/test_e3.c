/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket WP2-E3: host test of the timing record (firmware/px_e3.h): max, over, the 1,024-call window and its roll,
 * the clamp, the reset, and the PING read-out (pages of figures) round trip.
 *   cc -O1 -Wall -Ifirmware tests/test_e3.c -o build/test_e3 && build/test_e3
 * Also the hook sites' own invariant: px_audio.h's A_BUDGET equals E3_PERIOD.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "px_e3.h"

static int fails;
#define CHECK(c, what) do { if (!(c)) { printf("FAIL %s\n", what); fails++; } } while (0)

int main(void)
{
    /* the period constant equals px_audio.h's A_BUDGET = A_FR * 1000000 / 44100 * FM1_TICKS_PER_US with A_FR 128, 24 ticks per us */
    CHECK(E3_PERIOD == 128u * 1000000u / 44100u * 24u && E3_PERIOD == 69648u, "period");

    /* a ramp 1..3000 on one metric, limit 2500 */
    e3_reset();
    e3_t *m = &e3_c0[E3_C0_ENC];
    for (uint32_t v = 1; v <= 3000; v++) e3_add(m, v, 2500u);
    CHECK(m->n == 3000u, "n");
    CHECK(m->max == 3000u, "max");
    CHECK(m->over == 500u, "over (2501..3000)");
    CHECK(m->nwin == 2u, "two windows completed (2048 of 3000)");
    CHECK(m->wn == 3000u - 2048u, "window fill");
    CHECK(m->lmax == 2048u, "last window max");
    uint32_t s2 = 0; for (uint32_t v = 1025; v <= 2048; v++) s2 += v;
    CHECK(m->lsum == s2, "last window sum");
    CHECK(m->lsum_max == s2, "worst window sum is the last (ramp)");
    CHECK(m->wmax == 3000u, "current window max");

    /* a spike in a middle window shows in lsum_max and lmax of its window, and in max for good */
    e3_reset();
    m = &e3_c1[E3_C1_RUN];
    for (uint32_t i = 0; i < 3u * E3_WIN; i++) e3_add(m, i == 1500u ? 90000u : 1000u, E3_LIM_RUN);
    CHECK(m->nwin == 3u && m->wn == 0u && m->wsum == 0u && m->wmax == 0u, "three whole windows, clean roll");
    CHECK(m->max == 90000u && m->over == 1u, "spike max and over");
    CHECK(m->lmax == 1000u, "the last window is quiet");
    CHECK(m->lsum_max == 1023u * 1000u + 90000u, "worst window sum holds the spike");
    CHECK(m->lsum == 1024u * 1000u, "last window sum");

    /* the clamp: a huge value cannot overflow a window's sum */
    e3_reset();
    m = &e3_c0[E3_C0_GAP];
    for (uint32_t i = 0; i < E3_WIN; i++) e3_add(m, 0xFFFFFFFFu, E3_LIM_GAP);
    CHECK(m->max == E3_CLAMP, "clamped max");
    CHECK(m->lsum == E3_WIN * E3_CLAMP && m->lsum > E3_CLAMP, "window sum of clamped values fits 32 bits");

    /* read-out: every word of the snapshot comes back from the pages' figures; page ids; 14-bit figures */
    e3_reset();
    for (uint32_t i = 0; i < 2500u; i++) {
        for (uint32_t k = 0; k < E3_NC1; k++) e3_add(&e3_c1[k], 100u * (k + 1u) + i % 7u, E3_LIM_RUN);
        for (uint32_t k = 0; k < E3_NC0; k++) e3_add(&e3_c0[k], 3000u * (k + 1u) + i % 11u, E3_LIM_WAIT);
    }
    uint32_t hdr[E3_HDR] = { E3_MAGIC, E3_WIN, E3_PERIOD, E3_NMETRIC, 123456789u, 4u, 0xDEADBEEFu, 0u };
    uint32_t got[E3_NPAGES * E3_PAGEW];
    memset(got, 0xAA, sizeof got);
    /* the editor asks every figure twice (low byte, high byte) and CPU1 keeps writing in between: 3 rounds of PINGs, the
     * second round with the words changing between the two calls, the third asking each figure once */
    for (uint32_t round = 0; round < 3u; round++) {
        e3_pg = 0; e3_lastp1 = 0;
        uint32_t snapw[E3_NWORDS];
        for (uint32_t pg = 0; pg < E3_NPAGES; pg++) {
            uint32_t f[E3_NFIG];
            for (uint32_t j = 0; j < E3_NFIG; j++) {
                const uint32_t calls = round == 2u ? 1u : 2u;
                for (uint32_t c = 0; c < calls; c++) {
                    if (c == 1u && round == 1u) e3_add(&e3_c1[E3_C1_RUN], 77u, E3_LIM_RUN);   /* CPU1 writes between the two calls */
                    if (e3_ping_start(j)) { e3_snap(hdr); for (uint32_t i = 0; i < E3_NWORDS; i++) snapw[i] = e3_word(i, hdr); }
                    const uint32_t v = e3_fig(j);
                    if (c == 0u) f[j] = v; else CHECK(v == f[j], "both calls of a figure agree");
                }
            }
            CHECK(f[0] == (E3_PAGE_ID | pg), "page id follows the data (one page per PING, in order)");
            for (uint32_t i = 0; i < E3_PAGEW; i++) {
                const uint32_t a = f[1u + 3u * i], b = f[2u + 3u * i], c = f[3u + 3u * i];
                CHECK(a < 16384u && b < 16384u && c < 16u, "figure ranges");
                got[pg * E3_PAGEW + i] = a | (b << 14) | (c << 28);
                if (pg * E3_PAGEW + i < E3_NWORDS) CHECK(got[pg * E3_PAGEW + i] == snapw[pg * E3_PAGEW + i], "figure = the word at the page's start");
            }
        }
        if (round == 0u) {          /* the first round, nothing written in between: the whole record round-trips */
            int ok = 1;
            for (uint32_t i = 0; i < E3_NWORDS; i++) if (got[i] != e3_word(i, hdr)) { ok = 0; printf("word %u: %08x vs %08x\n", i, got[i], e3_word(i, hdr)); }
            CHECK(ok, "all snapshot words round-trip");
            CHECK(got[0] == E3_MAGIC && got[6] == 0xDEADBEEFu && got[4] == 123456789u, "header words");
            CHECK(got[E3_HDR + 0 * E3_W + 0] == 2500u, "first metric's n");
            for (uint32_t i = E3_NWORDS; i < E3_NPAGES * E3_PAGEW; i++) CHECK(got[i] == 0u, "padding words are zero");
        }
    }
    CHECK(E3_NPAGES == 7u && E3_NWORDS == 78u && E3_NFIG == 37u, "layout constants");

    printf("e3: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails ? 1 : 0;
}
