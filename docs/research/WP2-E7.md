# WP2-E7: read-only on-device diagnostics

Research flag `OP_E7` (default 0): a build without it is byte-identical to main (checked with the E3 build, see WP2-E3.md). Images: `node tools/op.mjs package-e7` (channel `e7`, test version 108) and `package-e3e7` (both records, version 109). Never the installer default. **Nothing is written**: no clock, voltage, interrupt-priority or reset-source register is changed, and there is no CLKTEST. Every word is a read of RAM, of a clock/control register, or of the P33's analog registers (the same eight clock registers and P33 registers the WP1 regdump already read on the pedal).

## What it exposes
One record of 72 words, gathered once per round (when page 0 is requested) and then served one page (12 words, 3 figures each, page id `0x500|page`) per PING, after the blocks' shares and after E3's page when both flags are on. Map (see `firmware/px_e7.h`):

| words | content |
|---|---|
| 0-4 | magic, uptime ms, audio blocks, largest collection time (ticks), rounds |
| 5-10 | CPU1: on / why off / faults; mailbox request, complete, rejected, misread, jobs |
| 11-25 | the crash record in `.noinit` as the last crash left it (count, pc, rets, vec, emu, dbg, sp, psr, icfg, uptime ms, early, 4 ETM pcs); 0 = none |
| 26-34 | the audio loop's record (stage, blocks, load, peak, NaNs, c1, loops, crash_seen, safe) |
| 35-36 | boot-time supply levels (VDC14, SYSVDD, DC-DC), reset source, pin reset |
| 37-40 | live VDC14 and SYSVDD levels, P33 RST_SRC (sticky), ANA_CON0-9, PINR_CON |
| 41-48 | SYS_CLK_CON 0x10014, CLK_MUX 0x1000C, HSB/LSB_DIV 0x10008, PLL1_CON0 0x119A8, PLL1_CON1 0x119AC, PLL0_CON0 0x119A0, flash divider 0x40204, CPU1 control 0x1EEE004 |
| 49 | system-side reset source 0x100C0 |
| 50-69 | register frame of the last crash (r0-r15, usp, ssp) when `fm1_crash_ctx` still holds it |

Stack high-water already comes with every PING (`stackFree`, `irqStackFree`). The pedal is bus/USB powered: there is no battery ADC, so "battery" is the supply levels above.

## Reader
`node tools/research/e3/e7dump.mjs [--json] [--repeat N --every s]` (PING only). It decodes the words, derives the CPU clock from PLL1 (`(PLL1_CON1[11:0] + 2) * 4/3` MHz when SYS_CLK_CON selects PLL1 x 2/3), and prints the crash record and frame.

## Limits and cost
- The live P33 reads are bit-banged byte transfers shared with the watchdog feed (`fm1_wdt_feed` is a P33 operation from the same main loop); E7 runs in the same main-loop context as the feed, so the two cannot interleave. The collection's own time is on the record (word 3) and, with E3 also on, shows up in E3's C0 metrics: see the qualification in `WP2-FINDINGS.md`.
- Static cost and hardware qualification: `WP2-FINDINGS.md`.
