/* WP2-K6: the watchdog read-out's paging (firmware/px_k6.h): one page a PING, every figure asked twice, the words gathered once a round. */
#include <stdio.h>
#include <string.h>
#include "px_k6.h"
static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)
static uint32_t gathers;
static void gather(uint32_t seed) { gathers++; for (uint32_t i = 0; i < K6_NW; i++) k6_w[i] = (i == 0u) ? K6_MAGIC : (seed * 2654435761u) ^ (i * 40503u) ^ (i << 28); }
int main(void)
{
    CHECK(K6_NPAGES == 6u && K6_NFIG == 37u && K6_NW == K6_NPAGES * K6_PAGEW, "layout constants");
    uint32_t got[K6_NW], ref[K6_NW];
    for (uint32_t round = 0; round < 3u; round++) {     /* 3 rounds of 6 PINGs; the editor asks each figure twice (low byte, high byte) */
        for (uint32_t pg = 0; pg < K6_NPAGES; pg++) {
            uint32_t f[K6_NFIG];
            for (uint32_t j = 0; j < K6_NFIG; j++) {
                for (uint32_t c = 0; c < 2u; c++) {
                    if (k6_ping_start(j)) {
                        if (k6_round_start()) { gather(round + 1u); memcpy(ref, k6_w, sizeof ref); }
                        k6_snap();
                    }
                    const uint32_t v = k6_fig(j);
                    if (c == 0u) f[j] = v; else CHECK(v == f[j], "both calls of a figure agree");
                }
            }
            CHECK(f[0] == (K6_PAGE_ID | pg), "page id follows the data, in order");
            for (uint32_t i = 0; i < K6_PAGEW; i++) {
                const uint32_t a = f[1u + 3u * i], b = f[2u + 3u * i], c = f[3u + 3u * i];
                CHECK(a < 16384u && b < 16384u && c < 16u, "figure ranges");
                got[pg * K6_PAGEW + i] = a | (b << 14) | (c << 28);
            }
        }
        int ok = 1;
        for (uint32_t i = 0; i < K6_NW; i++) if (got[i] != ref[i]) ok = 0;
        CHECK(ok, "the six pages are one coherent record (the gather at the round's first page)");
        CHECK(got[0] == K6_MAGIC, "magic");
    }
    CHECK(gathers == 3u, "one gather a round, not a page");
    printf("k6: %s (%d failures)\n", fails ? "FAILED" : "ok", fails);
    return fails ? 1 : 0;
}
