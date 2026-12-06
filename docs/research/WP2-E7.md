# WP2-E7: read-only on-device diagnostics

Research flag `OP_E7` (default 0): a build without it is byte-identical to main (checked with the E3 build, see WP2-E3.md). Images: `node tools/op.mjs package-e7` (channel `e7`, test version 108) and `package-e3e7` (both records, version 109). Never the installer default. **Nothing is written**: no clock, voltage, interrupt-priority or reset-source register is changed, and there is no CLKTEST. Every word is a read of RAM, of a clock/control register, or of the P33's analog registers (the same eight clock registers and P33 registers the WP1 regdump already read on the pedal).

## What it exposes
One record of 72 words (**WP3 update: format 2, 120 words / 10 pages, words 72-119 the CPU1 wake record of `OP_C1W`, zero otherwise; see WP3-CPU1.md**), gathered once per round (when page 0 is requested) and then served one page (12 words, 3 figures each, page id `0x500|page`) per PING, after the blocks' shares and after E3's page when both flags are on. Map (see `firmware/px_e7.h`):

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

Stack high-water already comes with every PING (`stackFree`, `irqStackFree`). The pedal also runs on a battery: the firmware reads the battery divider on PC9 every 2 s for the UI (`openpocket.c`, `draw_battery`), but **E7 does not expose the battery reading** (a gap; the supply levels above are the chip's own rails, not the battery). Battery pedal: unplugging USB does not power-cycle it, use its power switch.

## Reader
`node tools/research/e3/e7dump.mjs [--json] [--repeat N --every s]` (PING only). It decodes the words, derives the CPU clock from PLL1 (`(PLL1_CON1[11:0] + 2) * 4/3` MHz when SYS_CLK_CON selects PLL1 x 2/3), and prints the crash record and frame.

## Limits and cost
- The live P33 reads are bit-banged byte transfers shared with the watchdog feed (`fm1_wdt_feed` is a P33 operation from the same main loop, `px_usb_service`); E7 runs in that main-loop context, so the two cannot interleave. The Bluetooth test image (own feeds) is not covered.
- Static cost (BlackBox, flag on vs off): image +960 B (242,172 -> 243,132), RAM +352 B, RAM code +12 B. E3+E7: 244,480 B.
- Collection time (E7's own record, word 3): 51.9 us worst case with the CPU idle; up to 272 us wall time when audio interrupts preempted it. It runs in the main loop once per round of 6 PINGs.

## Hardware qualification (BlackBox, stock 360 MHz)
- Record read on the pedal: reset source 01 (power-on), supplies VDC14 3 / SYSVDD 11 at boot and now, ANA_CON0-9 = 77 60 18 00 00 47 0B 00 00 1B (identical to the WP1 `regdump-before`), SYS_CLK_CON 6, CLK_MUX 1C1, HSB/LSB_DIV 00010200, PLL1_CON1 0750310C (multiplier field 268 -> 360 MHz; the known-good 372 MHz build reads 277), flash divider 1, CPU1 control 01000000, no crash recorded, CPU1 on with 0 faults.
- 600 s soak with E7 read every 2 s while walking presets 8, 18, 28, 2: 293 records, no change in any word that must not change (supply levels, clock registers, P33 analog registers, crash record), 0 late blocks, CPU1 on throughout, PING load max 71 %, peak 74 %.
- Perturbation (E3+E7 image, E3 recording CPU timing while E7 collections run at the PING rate, polled every 50 ms): C0_GAP, C0_ENC, C1_RUN, C0_WAIT unchanged within 1-3 us. **C1_PICK (CPU1's pickup of a job) rises: worst window 5.8 us (120 s, Ziggy) and 10.8 us (600 s soak, 4 presets) against 0.13 us with E3 alone under identical polling (E3-only 120 s run).** Cause: the collection's P33 bit-banging and register reads from CPU0 contend with CPU1's pickup. It is research-only, only while the record is being read, 0.4 % of a block at most, and cost no late block, but it is a real effect and the reason E7 stays a flag.
