# WP2-K6: watchdog capture v2 (ported from the research branch)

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

Results: see `WP2-FINDINGS.md`.
