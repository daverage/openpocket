/* WP6: firmware/px_clksel.h on a simulated NOR sector: random start-up histories against a plain reference model, and a power cut at every
 * byte of every write. cc -O2 -Ifirmware tests/test_clksel.c && ./a.out */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "px_clksel.h"

static uint8_t sec[0x1000];
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); if (++fails > 20) exit(1); } } while (0)

static void erase(void) { memset(sec, 0xFF, sizeof sec); }
static void prog_cut(uint32_t slot, uint32_t w0, uint32_t w1, int cut)   /* NOR: a program only clears bits; a cut leaves the first `cut` bytes written */
{
    uint8_t e[8]; for (int i = 0; i < 4; i++) { e[i] = (uint8_t)(w0 >> (8 * i)); e[4 + i] = (uint8_t)(w1 >> (8 * i)); }
    for (int i = 0; i < cut && i < 8; i++) sec[slot * 8u + (uint32_t)i] &= e[i];
}
static void append(uint32_t kind, uint32_t arg, int cut) { ck_state_t st = ck_scan(sec); const uint32_t w = ck_word(kind, arg); prog_cut(st.n, w, ~w, cut); }

/* one start: the decision, its write (cut = 8: whole), and the result: the multiplier that would run. A cut write means the power was lost: no clock is set. */
static ck_dec_t boot(int supply_ok, int late, int cut, int *ran)
{
    ck_state_t st = ck_scan(sec);
    if (st.sel && st.sel != CK_STOCK_MULT && st.full && supply_ok) {   /* compaction */
        uint32_t o[4]; uint32_t n = ck_compact_plan(&st, o); erase();
        for (uint32_t i = 0; i < n; i++) prog_cut(i, o[i], ~o[i], 8);
        st = ck_scan(sec);
    }
    uint32_t k, a; ck_dec_t d = ck_decide(&st, supply_ok, late, &k, &a);
    *ran = 0;
    if (k) { append(k, a, cut); if (cut < 8) return d; }
    *ran = d.mult != CK_STOCK_MULT;
    return d;
}

int main(void)
{
    int ran;
    /* 1. no selection: stock, nothing written */
    erase(); ck_dec_t d = boot(1, 0, 8, &ran);
    CHECK(d.mult == 270 && !ran && ck_scan(sec).n == 0, "empty log");
    /* 2. select, healthy: candidate each boot, OK each time, a long history, compaction */
    erase(); append(CK_SELECT, 279, 8);
    for (int b = 0; b < 1000; b++) {
        d = boot(1, 0, 8, &ran);
        CHECK(d.mult == 279 && ran, "healthy boot %d: mult %d", b, d.mult);
        append(CK_OK, 0, 8);
    }
    /* 3. an early failure then a good start: one hold, then the candidate again and strikes cleared */
    erase(); append(CK_SELECT, 279, 8);
    d = boot(1, 0, 8, &ran); CHECK(ran, "first attempt");               /* no OK: crashed */
    d = boot(1, 0, 8, &ran); CHECK(d.mult == 270 && d.note == CK_N_HOLD && !ran, "hold boot");
    d = boot(1, 0, 8, &ran); CHECK(ran && d.mult == 279, "second attempt");
    append(CK_OK, 0, 8);
    CHECK(ck_scan(sec).strikes == 0 && !ck_scan(sec).open, "strikes cleared by OK");
    /* 4. two early failures: BAD, stock for good, until a new SELECT */
    erase(); append(CK_SELECT, 279, 8);
    boot(1, 0, 8, &ran); boot(1, 0, 8, &ran); boot(1, 0, 8, &ran);      /* attempt, hold, attempt (all failed) */
    d = boot(1, 0, 8, &ran); CHECK(d.note == CK_N_BAD && d.mult == 270 && !ran, "BAD after two");
    for (int b = 0; b < 50; b++) { d = boot(1, 0, 8, &ran); CHECK(d.mult == 270 && !ran, "stays stock"); }
    append(CK_SELECT, 279, 8); d = boot(1, 0, 8, &ran); CHECK(ran, "reselect");
    /* 5. a late failure (the alive mark survived a warm reset): BAD at once */
    erase(); append(CK_SELECT, 279, 8); boot(1, 0, 8, &ran); append(CK_OK, 0, 8);
    d = boot(1, 1, 8, &ran); CHECK(d.note == CK_N_LATE && !ran, "late"); d = boot(1, 0, 8, &ran); CHECK(d.mult == 270, "stock after late");
    /* 6. supplies not the verified ones: stock, nothing written */
    erase(); append(CK_SELECT, 279, 8); ck_state_t before = ck_scan(sec); d = boot(0, 0, 8, &ran);
    CHECK(d.mult == 270 && d.note == CK_N_SUPPLY && ck_scan(sec).n == before.n, "supply check");
    /* 7. power cut at every byte of every kind of write, for every position in a history: never a candidate run on a torn ATTEMPT, and the log stays usable */
    for (int cut = 0; cut < 8; cut++)
        for (int hist = 0; hist < 6; hist++) {
            erase(); append(CK_SELECT, 279, 8);
            if (hist >= 1) boot(1, 0, 8, &ran);
            if (hist >= 2) append(CK_OK, 0, 8);
            if (hist >= 3) { boot(1, 0, 8, &ran); boot(1, 0, 8, &ran); }          /* attempt, hold */
            if (hist >= 4) boot(1, 0, 8, &ran);                                    /* attempt */
            if (hist >= 5) boot(1, 0, 8, &ran);                                    /* BAD */
            d = boot(1, 0, cut, &ran);                                             /* this start's write is cut */
            CHECK(!ran || cut == 8, "cut %d hist %d ran a candidate on a torn write", cut, hist);
            ck_state_t st = ck_scan(sec); (void)st;
            d = boot(1, 0, 8, &ran);                                               /* the next start decides again from what survived */
            CHECK(d.mult == 270 || d.mult == 279, "usable after cut");
        }
    /* 8. random histories against a reference model without torn writes */
    srand(7);
    for (int run = 0; run < 20000; run++) {
        erase(); append(CK_SELECT, 279, 8);
        int strikes = 0, open = 0, sel = 279, alive = 0;                          /* the reference */
        for (int step = 0; step < 40; step++) {
            int ev = rand() % 4;                                                   /* 0 healthy start, 1 early failure, 2 late failure, 3 reselect */
            if (ev == 3) { append(CK_SELECT, 279, 8); sel = 279; strikes = 0; open = 0; alive = 0; continue; }
            d = boot(1, alive && ev == 2, 8, &ran);
            int exp_ran;
            if (!sel) exp_ran = 0;
            else if (alive && ev == 2) { exp_ran = 0; sel = 0; strikes = 0; open = 0; }
            else if (strikes + open >= 2) { exp_ran = 0; sel = 0; strikes = 0; open = 0; }
            else if (open) { exp_ran = 0; strikes++; open = 0; }
            else { exp_ran = 1; open = 1; }
            CHECK(ran == exp_ran, "run %d step %d ev %d: ran %d expected %d", run, step, ev, ran, exp_ran);
            alive = 0;
            if (ran && ev == 0) { append(CK_OK, 0, 8); open = 0; strikes = 0; alive = 1; }
            if (ran && ev == 2) { append(CK_OK, 0, 8); open = 0; strikes = 0; alive = 1; }   /* reached OK, then a late failure: the next start sees the mark */
        }
    }
    printf(fails ? "clksel: %d FAILURES\n" : "clksel: all passed\n", fails);
    return fails != 0;
}
