/* SPDX-License-Identifier: GPL-3.0-only
 * OpenPocket: per-unit clock selection with automatic fallback (WP6, research flag OP_CLKSEL, default off).
 * Design and decisions: docs/research/WP6-CLOCK-SELECTION.md.
 *
 * One candidate clock above the stock 360 MHz (372 MHz: PLL1 multiplier 279) on the boot loader's own supplies: this code never touches a
 * voltage or the regulator. The selection and its failure history live in one append-only log in the flash sector CK_SEC (0xEF000: the
 * first 0xF00 bytes, 8-byte entries; 0xF00..0xFFF stay erased, the update loader reads that area), written only at the stock clock,
 * before the candidate is applied. A power cut inside any write leaves a valid log: an entry is a word and its complement, programmed
 * once into erased flash, and a torn entry is skipped.
 *
 *   SELECT m   the host (or the qualification image) selects candidate multiplier m; clears the history
 *   ATTEMPT    written at boot, at the stock clock, before the candidate clock is set
 *   OK         written once the candidate has run CK_OK_MS without a fault (the start is stable)
 *   HOLD       the boot that finds an unfinished ATTEMPT runs the stock clock once and records the strike
 *   BAD m      the candidate failed twice early, or once late: stock clock until the next SELECT
 *   LATE       (not stored: a late failure is written as BAD)
 *
 * Boot decision: no selection, or the supplies are not the verified ones: stock, nothing written. An unfinished ATTEMPT (a crash, a
 * stall, a power cut before OK) costs one HOLD boot at the stock clock; a second unfinished ATTEMPT writes BAD. A start that had
 * reached OK and then ends in a warm reset (the .noinit alive mark survived: a watchdog reset or an exception) writes BAD at once.
 * Power removed after OK is normal use and leaves the log as it is.
 * Pure C, no hardware: tests/test_clksel.c drives it on a simulated sector with a power cut at every program step. */
#pragma once
#include <stdint.h>

#define CK_SEC     0xEF000u
#define CK_ENT     8u
#define CK_MAXE    (0xF00u / CK_ENT)      /* 480 entries */
#define CK_MAGIC   0xC10C0000u
#define CK_STOCK_MULT 270u
#define CK_OK_MS   20000u                 /* the candidate has run this long, interrupts on, audio running, before OK is written */
enum { CK_SELECT = 1, CK_ATTEMPT = 2, CK_OK = 3, CK_HOLD = 4, CK_BAD = 5, CK_STRIKE = 6 };

static inline uint32_t ck_word(uint32_t kind, uint32_t arg) { return CK_MAGIC | (kind << 12) | (arg & 0xFFFu); }

typedef struct { uint16_t sel; uint8_t strikes, open; uint16_t n; uint8_t full; } ck_state_t;   /* n: the first erased slot */

static inline uint32_t ck_rd32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

/* the log -> its state. s: the sector's first 0xF00 bytes. */
static inline ck_state_t ck_scan(const uint8_t *s)
{
    ck_state_t st = {0, 0, 0, 0, 1};
    for (uint32_t i = 0; i < CK_MAXE; i++) {
        const uint32_t w0 = ck_rd32(s + i * CK_ENT), w1 = ck_rd32(s + i * CK_ENT + 4u);
        if (w0 == 0xFFFFFFFFu && w1 == 0xFFFFFFFFu) { st.n = (uint16_t)i; st.full = (i + 2u > CK_MAXE); break; }   /* full: no room for an ATTEMPT and its OK */
        if ((w0 & 0xFFFF0000u) != CK_MAGIC || w1 != ~w0) continue;                   /* torn or foreign: skipped */
        const uint32_t kind = (w0 >> 12) & 0xFu, arg = w0 & 0xFFFu;
        switch (kind) {
        case CK_SELECT: st.sel = (uint16_t)arg; st.strikes = 0; st.open = 0; break;
        case CK_ATTEMPT: if (st.open && st.strikes < 255u) st.strikes++; st.open = 1; break;
        case CK_OK: st.open = 0; st.strikes = 0; break;
        case CK_HOLD: if (st.open && st.strikes < 255u) st.strikes++; st.open = 0; break;
        case CK_BAD: if (arg == st.sel) st.sel = 0; st.open = 0; st.strikes = 0; break;
        case CK_STRIKE: st.strikes = (uint8_t)arg; break;                            /* compaction */
        default: break;
        }
    }
    return st;
}

typedef struct { uint16_t mult; uint8_t note; } ck_dec_t;   /* mult: the multiplier to apply (CK_STOCK_MULT = stock); note: CK_N_* */
enum { CK_N_NONE = 0, CK_N_ATTEMPT, CK_N_HOLD, CK_N_BAD, CK_N_LATE, CK_N_SUPPLY, CK_N_FULL };

/* what to write (a kind, 0 = nothing) and what to run, from the log and the facts at this boot.
 * supply_ok: VDC14 3, SYSVDD 11, LDO, the clock registers stock; late: the alive mark of the previous start survived. */
static inline ck_dec_t ck_decide(const ck_state_t *st, int supply_ok, int late, uint32_t *write_kind, uint32_t *write_arg)
{
    ck_dec_t d = {CK_STOCK_MULT, CK_N_NONE};
    *write_kind = 0; *write_arg = 0;
    if (st->sel == 0 || st->sel == CK_STOCK_MULT) return d;
    if (!supply_ok) { d.note = CK_N_SUPPLY; return d; }
    if (st->full) { d.note = CK_N_FULL; return d; }               /* compaction is a separate boot step; stock meanwhile */
    if (late) { *write_kind = CK_BAD; *write_arg = st->sel; d.note = CK_N_LATE; return d; }
    if ((uint32_t)st->strikes + st->open >= 2u) { *write_kind = CK_BAD; *write_arg = st->sel; d.note = CK_N_BAD; return d; }
    if (st->open) { *write_kind = CK_HOLD; d.note = CK_N_HOLD; return d; }
    *write_kind = CK_ATTEMPT; d.mult = st->sel; d.note = CK_N_ATTEMPT;
    return d;
}

/* the log is full (480 entries): erase the sector and write these entries (at the stock clock, at boot). A power cut between the erase and
 * the writes leaves an empty log: the stock clock until the next SELECT. An unfinished attempt is carried as a strike. Returns the count. */
static inline uint32_t ck_compact_plan(const ck_state_t *st, uint32_t out[4])
{
    uint32_t n = 0;
    out[n++] = ck_word(CK_SELECT, st->sel);
    const uint32_t eff = (uint32_t)st->strikes + st->open;
    if (eff) out[n++] = ck_word(CK_STRIKE, eff > 255u ? 255u : eff);
    return n;
}
