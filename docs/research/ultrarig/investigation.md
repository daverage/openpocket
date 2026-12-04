# Investigation plan: what OpenPocket can learn from UltraRig Alpha 14

> **Status note 2026-12-05:** the authoritative status, ranking and task register is [MASTER-REGISTER.md](MASTER-REGISTER.md). Where this document disagrees (stale CPU1 statements, rankings, 'nothing validated', SOLA location), the master register governs. Detail below is retained as the historical record.


Written 2026-12-03 to restart from a clear context. Read this whole file first. Git and source are authoritative; check every state claim below before relying on it.

## 1. Goal

Reverse engineer UltraRig Alpha 14 (BlackBox image) and bring what is good into OpenPocket firmware. The reasons we started:

- Alpha 14 runs at a higher clock (up to 396 MHz) and is stable on the same hardware.
- It handles audio, memory and DSP better.
- Later: its pitch effects.

Working assumption (user decision): **take Alpha 14's claims as true**, and review how to get the good parts into our firmware. We will not use NAM, so any use of both cores has to be justified without it.

Rules that apply to everything below:

- Paraphrase only. Do not copy UltraRig code.
- No flashing without the user's explicit approval, one flash at a time. Say what the image does first.
- Report outcomes faithfully, including failures and anything exceeded or skipped.
- Do not change clock, voltages, regulator configuration or CPU1 safety mechanisms unless the user approves that specific change.
- Avoid destructive git. Never run bare `git stash` or `git stash pop`. The user's stash `stash@{0}` ("Park Bluetooth v85 layout and v86 notification pacing") must stay.
- `timeout` is not installed on this Mac. Do not use it.

## 2. Where things are

| What | Where |
| --- | --- |
| OpenPocket worktree (branch `research/io-latency`) | `~/Documents/GitHub/openpocket-iolat` |
| Alpha 14 research notes (private, not a git repo) | `~/Documents/GitHub/Ultrarig/research-private/` |
| Clock and stability results | `openpocket-iolat/docs/research/io-latency/CLOCK-QUALIFICATION.md` (sections 8, 9, 9.1-9.4) |
| I/O latency work | `openpocket-iolat/docs/research/io-latency/STAGE1-LATENCY.md` |
| Soak and register tools | `openpocket-iolat/tools/research/iolat/` (`screen.mjs`, `regdump.mjs`, `wxdump.mjs`, `audiotest.mjs`, `analyze_audio.py`, `chain.mjs`) |
| Alpha 14 binary and index | `Ultrarig/ultrarig-a14-decoded.bin`, `research-private/alpha14-index.json`, decoder `../pi32v2-isa` at `058b89b` |
| Alpha 14 clock notes | `research-private/clock-stability.md` |
| Alpha 14 architecture | `research-private/architecture.md` |
| Existing ranked roadmap | `research-private/openpocket-roadmap.md` |
| Pitch notes | `research-private/pitch-feasibility.md`, `pitch-shifter-pro.md` |
| SDK (AC79 mirror, commit `e30b1ee` of msr002/fw-AC79_AIoT_SDK) | durable copy of the extracts: `research-private/sdk-extracts/` (see its README); `hwi.h` and `wdt.h` still to fetch from the commit |
| Datasheets (all 8 AC791N) | in the SDK repo |

## 3. Current state (verify first)

- **Pedal:** flashed with `regdump372` (372 MHz, boot-loader supplies VDC14 3 / SYSVDD 11, LDO, CPU1 on). This is the last stable test firmware. Check with `node tools/research/iolat/regdump.mjs` from the worktree.
- **Git:** `research/io-latency` at `521b448`. The diagnostic commits (`d9d6f5d` diagnostic images and notes, `521b448` `wxdump.mjs`) were cherry-picked from the detached worktree `~/Documents/GitHub/openpocket-diag` (HEAD `f37a2ea`). The main tree was cleaned by the user after a mistaken stash pop of mine. Run `git status` before doing anything. The diag worktree is now redundant.
- **Flashing:** `cd ~/Documents/GitHub/openpocket-iolat && NATIVE=1 node tools/op.mjs flash --confirm-flash --manifest docs/firmware/<dir>/manifest.json --package docs/firmware/<dir>/BlackBox_1006.fwsc`. Builds: `node tools/op.mjs package-<name>` (no NATIVE). If the flasher says "no OpenPocket-compatible pedal found", the pedal is probably in a reset loop or hung: ask the user to unplug it fully and retry.
- **Baseline results:** 360 MHz and 372 MHz pass 5 cold starts and two 10-minute soaks. 384 MHz and 396 MHz stalled (watchdog reset) on the boot-loader supplies. Raised supplies (VDC14 7 / SYSVDD 15) made 384 MHz run for 10 minutes and a ~35-minute soak, but they exceed the datasheet limits (DCVDD14 max 1.55 V against 1.60 V for level 7; DVDD max 1.32 V against 1.38 V for level 15). **User decision: no more max-voltage qualification until the limits are settled.**

## 4. Results of the diagnostic images (2026-12-03)

- `rsttest` (flashed, read with `wxdump.mjs`): the pedal logged 3 boots.
  - Boot 1 power-on: `RST_SRC` 0x01.
  - Boot 2 soft reset at ~20 s: `RST_SRC` still 0x01 (stale), but the system reset register at `0x100C0` read 0x20. Power-on and watchdog both read 0x01 there.
  - Boot 3 watchdog: `RST_SRC` 0x04.
  - The SDK's clear (`P3_PMU_CON1` bit 6 write) did not change `RST_SRC` in any boot. `RST_SRC` is sticky and cannot be used to tell the most recent reset.
- `wdttest` (flashed): `WDT_EXPT_EN` was set and the pedal stalled and reset repeatedly (boot counter reached 5, `RST_SRC` 0x04), but **the exception record stayed empty**. `op_wx_capture` never ran. So enabling `WDT_EXPT_EN` did not route the watchdog expiry to our `fm1_fault_c` handler. Cause not yet known.
- `wdtback`: not flashed. User said to skip it. It would prove nothing until the capture path works.

## 5. Work package A: watchdog routing and a stall diagnostic (approved by the user)

Do the reading first. No flashing until the user has reviewed a candidate build.

1. **Routing.** The SDK header `include_lib/driver/cpu/wl82/asm/hwi.h` defines `IRQ_EXCEPTION_IDX = 1` and `IRQ_RTC_WDT_IDX = 10`. Find out whether vector 10 is the main watchdog or a separate RTC watchdog. `asm/wdt.h` has `wdt_reset_enable()` ("direct system reset on watchdog overflow"). Trace those implementations and establish how `WDT_EXPT_EN`, interrupt routing and the hardware reset relate. Our code: `firmware/bsp/chip/fm1_sys.h` (`fm1_wdt_arm`, P33 `WDT_CON` 0x80, `VLD_KEEP` 0x17 bit 6), `fm1_irq.h` (only vector 1 is wired, `ICFG(1)`).
2. **Validate before trusting.** Prove the corrected capture works with a *deliberately induced* watchdog timeout on the verified stable 372 MHz configuration, before trying to catch a real stall.
3. **Retained diagnostic structure.** Propose a small structure in `.noinit` holding: independent CPU0 and CPU1 progress counters, last completed audio block, last submitted and completed CPU1 job, last processing stage, last peripheral operation, interrupt entry and exit markers, the time of the last successful watchdog feed, and the clock and power configuration. Reuse existing counters (`a_blocks`, `op_diag.loops`, `op_diag.stage`, `fm1_cpu1_mb.*`, `fm1_crash_ctx`). Measure the overhead.
4. **Timer capture.** Investigate whether an independent timer interrupt could record processor state before the watchdog expires without disturbing audio.
5. **Keep the hardware watchdog as the final recovery.** No serial output, flash writes, allocation or long waits in any exception handler.
6. Submit the design and a candidate build for the user's review **before flashing**. Do not touch clock, voltages, regulator or CPU1 safety.

Open facts to settle: CPU1's PC is not captured by the current record. `wxdump.mjs` expects extras lengths 69 (`OP_RSTCLR`), 81 (`OP_WDTEXC`) or 106 (both) after the 44 base figures.

## 6. Work package B: what to adopt from Alpha 14

Take Alpha 14's claims as true. Order of work, all read-only until a flash is approved.

### B1. Measure first (what we already have)

`OP_IO64` is already in `firmware/px_audio.h` (default off): the I2S serves 64-frame halves while the DSP block stays 128 frames. It is research candidate B. Per its comment, sound leaves two blocks after capture instead of three (5.80 ms against 8.71 ms). A late CPU1 result repeats the previous chunk and counts `a_xrun`. `PING` extras report the collect wait, deadline margin, interrupt time and late chunks.

1. Read `STAGE1-LATENCY.md` and find what was measured and decided about candidate B.
2. Establish real CPU0 and CPU1 budgets on the heaviest presets (POLY OCTAVES, Gig, Ziggy; saved slots 18, 27, 28) with USB and BLE active. Use `screen.mjs` and the load figures.

### B2. Candidates to bring over

1. **Late refill and counter realignment.** Alpha 14 refills late by less than a block and realigns its service counters after a sustained mismatch. We only have the repeat-chunk fallback. Build only if `a_late_c` shows real incidence.
2. **Shared transient scratch and an arena allocator.** Alpha 14 shares scratch across Reverb, Shimmer, Spring, Rotary and Pitch, uses four arena descriptors with a heap fallback, a 16-byte end guard on every allocation, compaction under pressure, and a memory report with the largest free block. The High pitch workspace saves about 19,968 bytes per context. Compare simultaneous owners and live ranges before changing anything. Detail: `architecture.md`, "Arena and scratch ownership".
3. **Audio-coordinated saves.** A short audio transition and bounded waits instead of muting through the whole erase and write. Our atomic commit (header-last with readback) stays. This only shortens the audible gap.
4. **Per-effect crossfades.** Effect-local crossfades on mode changes. Applicability to our effects is not established.
5. **Crash and clock-state records, with a strike per clock step.** Alpha 14 keeps the faulting core, the other core's PC and the previous boot's record, and a per-step strike so a failed clock step is not retried. This is Work package A plus the clock ladder.
6. **Per-unit clock ladder (360, 372, 384, 396).** Parked: it depends on the supply question in section 7.

### B3. Using both cores without NAM

Today CPU1 runs the whole chain and CPU0 takes the I2S interrupt, USB, BLE and UI. NAM's pipelined and layer-split modes were deleted with it.

- **First question: is a split needed at all?** Decide from the measured budgets in B1, not from design preference.
- **Candidate 1: wet lanes on CPU0.** Delay, reverb and pitch lanes on CPU0 while CPU1 runs the dry chain. This is the layer-split Alpha 14 uses (A2-Lite layers on CPU1). It adds no latency because both halves work on the same block. Costs: a join and hand-off buffer, and competition with CPU0's USB, BLE and UI work.
- **Candidate 2: pitch offload to the FFT accelerator.** Staged real-FFT jobs with CPU peak work, as Alpha 14's High mode does. Measured on our hardware: 185.62 µs for a real-1024 round trip (108.70 µs of it format conversion) against the 2.902 ms callback. This is offload, not a core split.
- **Rule out pipelining the chain across cores.** It adds one block of latency per stage and would undo candidate B.
- **The user's open question (for later): do pitch effects have such a high DSP load that splitting them across the cores helps?** Pitch analysis (FFT, peaks, phase) and synthesis (shift, OLA) could be separate stages on separate cores, or the analysis could go to the accelerator while a core does synthesis. Answer it with measurements: pitch's share of the callback on the worst presets, and the join cost.

## 7. Work package C: clock and supply questions

- **Alpha 14's start-up power init (decoded):** VDC14 level 7; if the DC-DC is off, LDO on, wait, DC-DC on, wait, LDO off; `ANA_CON7 = 0xA5`; `ANA_CON8 = 0x96`; SYSVDD level 15. So UltraRig runs the 1.3/1.4 V rail on the **DC-DC**. Our 7/15 LDO runs are not comparable. Official AC79 docs say `vdc14_lev` is effective only in DC-DC mode. Datasheet: DCVDD14 70 mA in LDO mode against 120 mA in DC-DC mode, and the DC-DC needs an external 10 µH inductor. A "100" (10 µH) inductor is visible in the FCC internal photo of this product, but the exact chip variant is unknown and it is not traced on our unit.
- **Open:** whether "level 7" in DC-DC mode is within the limits we exceeded in LDO mode. Do not guess. `regdumpdcdc360` and the matched `regdumpldo360` are built and **unflashed**. They stay unflashed until the voltage limits are settled and the user approves.
- **To trace in the Alpha 14 binary** (pool-base-plus-offset string references are what blocked the decoder: base `0x0205F670` plus an offset): the `CLKSTATE` and `CRASH` handlers (strings near `0x5FE4E`, `0x62678`, command table at `0x63CD0`), the per-step pass rule, the save format and where it is stored, the caller at `0x18A20`, and the path taken when the start-up state word at RAM `0x01C7FDD8` is invalid. UltraRig's P33 write helper is at `0x01C00F4A`: 8 call sites, none writes watchdog register `0x80`, so its watchdog set-up is elsewhere (probably SDK start-up code). Extend `analyse.py`'s traversal to follow the pool-base pattern.
- **Still owed for anything above 372 MHz:** 5 true cold starts and 30-60 minute soaks with light and heavy presets, within limits. Not run for any raised-supply image.

## 8. Suggested order

1. Check state (section 3). Read this file's sections 4 to 7.
2. Work package A, steps 1-2 (read the SDK, establish the routing). No flash.
3. B1: read `STAGE1-LATENCY.md`, measure the CPU0 and CPU1 budgets. Decide from the numbers whether B3 is worth building.
4. B2.2: design the scratch and allocator change for pitch.
5. C: extend the decoder and trace the `CLKSTATE` / `CRASH` handlers.
6. Pitch effects: `pitch-feasibility.md`, `pitch-shifter-pro.md`. Evaluate by audio quality and full callback cost, with held and picked DI comparisons on identical captures.

## 9. Tooling gotchas

- The updater's reboot restores supplies to 3/11 and clears `.noinit` (the boot counter). Ask the user to fully power-cycle between diagnostic tests. P33 supply registers otherwise persist across a warm reset.
- `RST_SRC` (P33 0x12) is sticky. Use the boot counter and `0x100C0` instead.
- `regdump.mjs` needs the build's 44-figure report. For `regdump372` (older, shorter report) use a copy with the length check lowered.
- Saved presets here: 27 Gig, 28 Ziggy, 29/30 Acoustic; factory POLY OCTAVES is slot 18 (name match "POLY OCTAVES").
- The NUX audio test rig: `audiotest.mjs` (ffmpeg avfoundation input index 2, audiotoolbox output index 1, OpenPocket USB output 2/3) and `analyze_audio.py`. Written, never run. No claims on temperature, current or electrical noise from it.
- Final pedal state (user decision 2026-12-03): leave it on `regdump372`. It is the stable baseline and reports load and registers over PING. Production v106 runs 396 MHz and stalls on this unit.
