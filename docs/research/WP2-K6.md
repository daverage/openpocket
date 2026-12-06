# WP2-K6: watchdog capture v2 (ported from the research branch)

**Integration decision (2026-12-06): watchdog interrupt-mode stall capture is REJECTED for production** because it removes the hardware reset and so prevents automatic recovery (two stall images froze the pedal). In the tree: `OP_K6_IRQ` (default 0) gates the interrupt-mode arming and the vector-10 route; without it `OP_K6` arms the watchdog exactly as production does (reset mode), `OP_K6_TEST` 1 and 3 are a compile error, and the `package-k6-irqoff` / `-irqon` targets are removed. The CPU-exception (vector 1) capture is retained (`package-k6`, `package-k6-fault`; research images only, not flashed in this reset-mode form: the hardware results below were taken with interrupt-mode arming, the vector-1 capture does not depend on it). The reset-mode progress-record experiment stays deferred unless WP3 needs it. Production (`OP_K6` = 0) is byte-identical to main.

Research flag `OP_K6` (default 0; `OP_K6_TEST` 0/1/3/4 for the deliberate-fault images). A build without it is byte-identical to main (`openpocket.bin` 27ac21d2..., checked after the port). Ported from `ur-research` (`docs/research/io-latency/WDT-V2.md`), which was built but never flashed; the v1 attempt captured nothing. **Research images only: they change the watchdog's arming and enable the watchdog interrupt (vector 10, priority 7), which the production firmware must not do.** They are not part of any release, and not part of WP2's "production behaviour unchanged" claim; they exist to find out what the pedal's watchdog does when the firmware hangs.

## What it does
- `fm1_wdt_arm` (fm1_sys.h): the SDK's `wdt_init` order, with a marker after each step: `WDT_CON = 0`, `= t & 15`, `|= 0x20` (interrupt), `|= 0x40`, `VLD_KEEP |= 0x40`, `WDT_CON |= 0x10`, then a 32-bit `*(0x13E04) |= 0x10` (undocumented system-side register the SDK also sets). Before and after values of WDT_CON, VLD_KEEP and 0x13E04 are recorded.
- `op_wd` (fm1_sys.h, 252 B in `.noinit`): `cur[30]` for this boot and `prev[30]` for the boot before (copied at arming), `strikes`, `tdone`. Words are listed beside the struct: markers, reset sources, WDT state, ICFG/VEC of vectors 10 and 1, the time and count of the last feed, main loops, audio blocks, CPU1 jobs, the handler's entry time and vector.
- `fm1_fault_c` (fm1_irq.h) calls `op_wd_enter` first: vector and time as plain stores, a strike. `op_wd_route` (after `fm1_irq_init`) enables vector 10 at priority 7 with the fatal stub left in `VEC[10]`, so a watchdog interrupt arrives in `fm1_fault_c` with a full register frame and the existing crash record and register frame (read with E7) are filled. Three strikes in a row switch the next boot to plain reset mode; 30 s of main loop clears the strikes.
- In K6 builds `fm1_fault` does not draw the crash screen (no waits, no LCD): it resets the CPU at once, as the research branch did.
- Read-out: `px_k6.h` pages (id `0x600|page`, 6 pages) after E7's; reader `tools/research/e3/k6dump.mjs` (and `e7dump.mjs` for the crash record and frame). K6 images are built with E7 on for that.

## Differences from the research branch
`op_wx` (the 60-word exception record) is not ported: the crash record and register frame (E7 words 11-25 and 50-69) hold the same registers. The once-per-power-up test flag is `op_wd.tdone` (the research branch used the exception count, which stays 0 when the handler never runs, so a stall would have repeated each boot). `OP_K6` needs neither `OP_REGDUMP` nor `OP_C1DIAG`.

## Images (`node tools/op.mjs package-k6[-irqoff|-irqon|-fault]`, `docs/firmware/<channel>/`, never the installer default)
| image | test | at 20 s uptime, once per power-up |
|---|---|---|
| `k6` (1010) | 0 | nothing: normal feeding |
| `k6irqoff` (1011) | 1 | CPU0 stalls with interrupts off, no feeding |
| `k6irqon` (1012) | 3 | CPU0 stalls with interrupts on, no feeding |
| `k6fault` (1013) | 4 | write to address 0: bus guard raises the CPU exception (vector 1) |

All at the stock 360 MHz, CPU1 on, supplies as the boot loader leaves them.

## Procedure
Each flash needs explicit approval. 1. `k6`: 60 s then a 600 s soak: markers arm ... `0x13E04 done`, irq init, vec10 routed, main, loop; no handler entry, strikes 0, feeds counting. 2. `k6irqoff`, 3. `k6irqon`, 4. `k6fault`: let the stall happen (20 s), wait for the reset (about 8 s after the last feed), read `k6dump` and `e7dump` as soon as the pedal answers (before any flash). 5. Regression: `k6` again, then restore the known-good package. Recovery if a stall image never resets: unplug and replug (the stall starts 20 s after power-up, which leaves time for `op.mjs flash` of the known-good package; a boot after a recorded crash is in safe mode and does not stall).

## Hardware results (BlackBox, stock 360 MHz, 2026-12-05/06)
- `k6` (1010), twice (first, and the regression after the stall tests): markers ARM..LOOP all set; WDT_CON 0C -> 3D, VLD_KEEP 20 -> 60, system register 0x13E04 E0 -> F0 (the undocumented write took effect); ICFG(10) 00000F00 (vector 10 enabled, priority 7), VEC[10] = fatal stub 02000194; no handler entry, strikes 0; two 600 s soaks (E7 read every 2 s, presets 8/18/28/2): 292 records each, no static word changed, 0 late blocks, CPU1 on, load max 72 %, peak 74 %.
- `k6irqoff` (1011): the pedal stalled at 20 s and **never reset** (still frozen after more than 80 s; recovered only by a manual power-off/on; the capture was lost with the power). With the watchdog in interrupt mode and interrupts off, there is no hardware reset.
- `k6irqon` (1012): the same, **no reset in more than 90 s** with interrupts on; the watchdog interrupt either was not taken or its handler did not complete the CPU reset; no capture (power-cycled). Because it re-stalls 20 s after every power-up, a power-cycled pedal had to be re-flashed within that window (a flash loop waiting for it worked).
- `k6fault` (1013): the null-page write at 20 s raised the CPU exception (vector 1); markers `TEST ENTER VEC1`, strikes 1 (cleared after 30 s), crash record PC 0200D390, rets 0200BF58, uptime 20,001 ms, identical to the production crash screen's report (photographed: LAST START FAILED, STOPPED AT: OK, BLOCKS 6471). The pedal restarted by itself into safe mode (effects off for that start).
- **The crash record survives a re-flash**: a pedal flashed after a crash boots in safe mode once (CPU1 off); a power cycle is needed before any soak. The research note that the updater clears `.noinit` is not right for this build.
- Conclusion: v2 arms the interrupt-mode watchdog and takes away the hardware reset, so a hung CPU0 stays hung (a production hazard, research only). Vector 1 capture works. A hang capture needs the reset-mode arming kept (as production) with only the progress record (plain stores, no interrupt route); that is an untested follow-up.

Findings overall: `WP2-FINDINGS.md`.
