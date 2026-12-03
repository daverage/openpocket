# Watchdog diagnostic v2 (OP_WDTV2): design, risks and test procedure

Status: built, not flashed. Research branch `research/io-latency`. All of it is under `OP_WDTV2` (with `OP_WDTEXC`, `OP_REGDUMP`, `OP_C1DIAG`); a build without it is byte-identical to before (`regdumpq372` rebuilt and compared).

## Why v1 captured nothing

The SDK's `wdt_init` (cpu.a `wdt.c`, decoded from bitcode) is: `WDT_CON = 0`; `WDT_CON = t & 15`; `wdt_set_irq(1)`: `WDT_CON |= 0x20`, `WDT_CON |= 0x40`, `VLD_KEEP bit 6 = 1`; `wdt_enable`: `WDT_CON |= 0x10`; then a 32-bit `*(0x13E04) |= 0x10`. `wdt_reset_enable()` clears bits 5 and 6 and ORs 0x40: the interrupt bit goes off and the expiry is a direct reset (the SDK doc says "without going through the exception function"). Our `fm1_wdt_arm` never set 0x20, so v1 was in reset mode whatever `WDT_EXPT_EN` said. `0x13E04` is an undocumented system-side register. Its purpose is not established and is not assumed.

## What the build does

- `fm1_wdt_arm` (fm1_sys.h) reproduces the SDK order above. Static check on the built image: P33 ops in the order write 0, write t, or 0x20, or 0x40, `VLD_KEEP` or 0x40, or 0x10, then one 32-bit `[0x13E04] |= 0x10`.
- `fm1_irq.h`: `fm1_fault_c` calls `op_wd_enter(f)` first. It stores the vector, the time and a marker with plain stores, before any other code.
- `op_wd_route` (after `fm1_irq_init`): vector 10 enabled in ICFG at priority 7. VEC[10] stays the fatal stub, so a watchdog interrupt reaches `fm1_fault_c` with a full register frame and the existing capture and CPU reset. The SDK's own `wdt_isr` does not acknowledge anything either: it prints and spins. Our handler never returns; it resets the CPU (PWR_CON bit 4), as `fm1_fault` already does under `OP_WDTEXC`.
- Reset-loop guard: each handler entry adds a strike; 30 s of main loop clears them. At 3 strikes the next boot arms the watchdog in reset mode (SDK `wdt_set_irq(0)` then `wdt_reset_enable`, no vector 10, no `0x13E04`), a plain hardware reset. The existing boot guard (2 failed boots, update mode) is unchanged.
- Retained record `op_wd` (fm1_sys.h): 248 bytes in `.noinit` at 0x01C7C2FC, between `op_bs` and the BLE area, outside the write-protected top. Each boot copies `cur` to `prev` and starts a new `cur`, so the boot after a reset can read both. Contents: `WDT_CON`, `VLD_KEEP`, `0x13E04` before and after configuration; ICFG words and VEC entries of vectors 10 and 1; progress markers (one bit per arm step, route, main, loop, test, handler entry, vector 10 or 1, captured, fallback); P33 `RST_SRC` and `0x100C0` at boot; last feed time and count; loop, block, stage and CPU1 job counters every 100 ms; handler entry time and vector.
- Cost in the loop: one P33 feed gains two stores; every 100 ms about 10 stores. No new waits.
- Reader: `tools/research/iolat/wxdump.mjs` now reads 10 pages (the exception record, then `prev` and `cur`) and decodes them. Old builds still read.

## Images (docs/firmware/<dir>/, BlackBox_1006.fwsc)

| Image | OP_WDTTEST | What it does at 20 s uptime, once per power-up |
| --- | --- | --- |
| `wdtv2` | none | nothing: normal watchdog feeding (tests 1 and 5) |
| `wdtv2irqoff` | 1 | CPU0 stalls with interrupts off, no feeding |
| `wdtv2irqon` | 3 | CPU0 stalls with interrupts on, no feeding |
| `wdtv2fault` | 4 | write to address 0: the bus guard raises the CPU exception (vector 1), independent of the watchdog |

All at 372 MHz (`OP_CPU_MULT=279u`), supplies and regulator as the boot loader leaves them, CPU1 on, as `regdump372`.

## Footprint

`wdtv2` image 242,980 bytes against 242,800 for `regdumpq372` (same flags, no v2): +180 bytes of code. RAM 56,900 of 98,304 unchanged in the report. `.noinit`: +248 bytes (`op_wd`), at 0x01C7C2FC, inside NOINIT (0x01C7C000, 15,696 bytes).

## Risks

1. `0x13E04` bit 4 is an undocumented write. The SDK does it in `wdt_init`, but stock firmware may have prerequisites we do not know. Effect on the pedal is unknown until observed; `wdtv2` records its value before and after.
2. The interrupt may never be taken: it may arrive on vector 1 instead, or be blocked while a core is hung with interrupts off. Both are recorded; the hardware reset is still the last resort only if the reset path survives while the interrupt is enabled. That is not known and is exactly what `wdtv2irqoff` shows. If the pedal then never resets, unplug it fully, flash a known image and report it.
3. The handler resets the CPU (PWR_CON), not the chip. The next boot reads `RST_SRC` sticky and `0x100C0` = 0x20; a true watchdog reset reads 0x01 there with `RST_SRC` 0x04.
4. A watchdog interrupt arriving before `fm1_irq_init` (not possible: the timeout is 8 s and the interrupt controller is off until `fm1_irq_enable_all`).
5. P33 register bits for `WDT_CON` come from decompiled SDK code, not a datasheet table. A wrong guess shows up as a missing capture, not damage.
6. `fm1_wdt_feed_inl` (BLE trim) is not instrumented; it is not used in these images.

## Test procedure (one image at a time, each flashed only with explicit approval)

Between images: unplug fully, since the updater restores supplies to 3/11 and clears `.noinit`. Read with `node tools/research/iolat/wxdump.mjs` from the worktree. The reader needs the pedal not to be reset in between.

1. **Normal boot, `wdtv2`.** Wait 60 s. `this boot` must show markers arm through `0x13E04 done`, irq init, vec10 routed, main, loop; `WDT_CON` after = 0x3x with bits 4 and 5 set; `VLD_KEEP` bit 6 set; ICFG(10) enabled; feeds counting; no handler entry; strikes 0. Play audio, change presets: the sound must be as with `regdump372`. 10 minutes is enough. Unplug.
2. **Deliberate timeout, interrupts off, `wdtv2irqoff`.** At 20 s CPU0 stalls. Expected, in order of likelihood: (a) vector 10 or 1 handler runs, record shows it, the pedal resets within about 8 s of the last feed and comes back; (b) the hardware resets without the handler (as v1): the next boot's `previous boot` shows markers without `handler entered`, a last feed time, and `0x100C0` = 0x01. Either way the record must be readable after the reset.
3. **Retrieval.** After the reset, run `wxdump.mjs`: the exception record (if captured) and `previous boot` (the stalled boot's last markers, last feed, progress counters). Check that `this boot` has seq + 1 and strikes behave (1 after a capture, 0 after 30 s).
4. **Interrupts on, `wdtv2irqon`.** Same, with the stall taking interrupts (the audio interrupt keeps running). Shows whether the interrupt is only taken with interrupts enabled.
5. **Independent CPU exception, `wdtv2fault`.** The null-page write must produce vector 1 with the full frame and DBG_MSG, with the watchdog healthy (it is fed until the fault). Proves the capture path without involving the watchdog.
6. **Regression, `wdtv2`.** After 2 to 5 flash `wdtv2` again: 10-minute run with audio, no captures, strikes 0, same load figures as `regdump372` (PING).
7. **Reset-loop check.** Not forced on hardware. Static: three strikes switch the next boot to reset mode; verify by reading `previous boot`/`this boot` flags only if a test ever produces three captures in a row.

Success criterion: after a deliberate timeout the record shows the exact stage reached and the reset cause, whether or not the interrupt fired.
