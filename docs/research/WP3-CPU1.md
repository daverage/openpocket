# WP3: reliable CPU1 operation, wake behaviour, acknowledgement, synchronisation, fault diagnosis

Branch `wp3-cpu1-reliability` (from main 8a4b0ed = WP2 merged, local, not pushed). Research flag `OP_C1W` (default 0, with `OP_C1W_SRC`). A build without it is byte-identical to main (`openpocket.bin` sha256 27ac21d2..., `BlackBox_1005.fwsc` 7247ec2a...). **Nothing here has been flashed. Every flash below needs explicit approval.**

Scope held to: CPU1 start/run, wake, interrupt acknowledgement, mailbox synchronisation and shared-memory checking, fault diagnosis. Not touched: DSP scheduling or concurrent effect processing (WP4), the fixed 150 us per-block cost (WP5), the watchdog (production reset mode), single-core fallback, clock, voltage, regulator, UltraRig reverse engineering, pitch or engine code.

## 1. What is already known (no new analysis)
- **Production CPU1 on this unit at 360 MHz works.** WP2 soaks (600 s, E3, E3+E7, K6 normal image, all with CPU1 on): 211,271 jobs in the E3+E7 run, 0 late blocks, CPU1 never retired. The old early crashes (3.7, 11.1, 6.5 s) were at 396 MHz on boot-loader supplies; at 372 `c1base` ran 60 min (1,240,337 jobs, 0 faults). Register K5.
- **CPU1 polls the mailbox continuously** (WP2: PICK 0.12 us, CPU1 spin-polls). Idle CPU1 is 28-95 % of the period in a read loop of shared RAM. The register carries the hypothesis (H2a) that tight polling provokes the known shared-RAM misread of this chip family; the n = 1 `c1backoff` crash and the check-word design (misread = retire) are the evidence around it. Not proven either way.
- **`c1event` (soft interrupt 0 through CPU1's bank, `0x1EEF3A0` / `0x1EEF3A4`) faulted at its first sleep** (`idles` 1, `jobs` 0, `faults` 1, `req = comp = 1`, `c1sync-c1event-2026-12-04T0015Z.log`); the fault record (pc, cause) was never read.
- **UltraRig's wake (X3, static plus running-firmware corroboration):** soft interrupt 6 (vector 126), pended by `[0x1EEF1A0] |= 1 << 6` from CPU0 (one shared latch; the per-core ICFG banks decide which core takes it), enabled only in CPU1's bank, acknowledged by a write of `1 << 6` to `0x1EEF1A4`. UltraRig runs two cores at 360-396 MHz on this silicon, so this route reaches CPU1. Whether `0x1EEF3A0` bit 0 (what c1event used) reaches CPU1 is unproven. Handler saves `{psr, rets, reti}` and registers, context switch aside.

## 2. What WP3 adds (`OP_C1W`, firmware/bsp/chip/fm1_cpu1.h)
Staged, so a failure says which step failed. All levels: CPU1 arms one source in its own bank (priority 1), opens the global gate, `sti`; a stage bit is stored after each step; counters in a record that survives a reset (`.noinit`, with the previous boot's copy).

| level | CPU1 | CPU0 | what it tests |
|---|---|---|---|
| `OP_C1W=1` | interrupts configured and on, still polls | never pends | the configuration and `sti` on CPU1 (is that what faulted?) |
| `OP_C1W=2` | as 1; handler acknowledges | pends once per job, after publishing | the pend route and the acknowledge: does the write reach CPU1, does the handler enter and return, is the latch left clear, does a handler running inside a job upset it |
| `OP_C1W=3` | `idle` when no job; woken by the interrupt | as 2, plus repeats the pend every 64 looks until CPU1 has taken the job | the event-driven wake: no polling of shared RAM while idle |

`OP_C1W_SRC=0` (default): UltraRig's source (soft 6, `0x1EEF1A0` / `0x1EEF1A4` bit 6). `OP_C1W_SRC=1`: the earlier c1event's (soft 0 through CPU1's bank), kept as the discriminator if source 0 fails and for the fault record the old test never gave. The handler (RAM code, `.c1_text`, 40 bytes) saves `psr, rets, reti, r0-r2` (the old one saved only r0-r1), acknowledges, counts, `csync`, `rti`.

Lost-wake design: a pend that arrives before CPU1 sleeps is taken as an interrupt before `idle` and `idle` then sleeps; CPU0's repeat every 64 looks (about a few us) ends it. A wake can be late, not lost. A wake that never arrives ends as the existing LATE failure (8 ms, restart, crash record, safe mode next boot): single-core fallback behaviour untouched.

Record (E7 words 72-119, E7 format 2, 10 pages, `e7dump.mjs` decodes it): CPU0: config (level, source, boot count), pends, repends, latch read back after the first pend, failure reason/core/echoes/rejected, live latch, CPU1 EMU_MSG and DBG_MSG; CPU1: stage bits, handler entries, idles, idle returns, icfg after the gate and after `sti`, bank word read back, last job taken, failure pc/rets/fault count, stack depth. All reads/stores are plain; no register other than CPU1's own bank, its icfg and the soft-interrupt latch is written. Production does not change: flag off, and E3, E7, K6, C1W are all default 0.

Cost (flag-on only): ISR 40 B RAM code; 4 x 48 B record; one word in the mailbox. CPU1 poll loop at level 1-2 gains no stores (the loop stage bit is set once). E7 collection reads about 24 more words.

## 3. Hypotheses the ladder separates (HYPOTHESES, none tested)
H-a Enabling CPU1 interrupts (`icfg` gate + `sti` + an enabled source) is itself unsafe: level 1 faults.
H-b The old route (`0x1EEF3A0` bit 0) is wrong or unsafe; the shared latch route is right: level 2 / 3 pass with source 0 and fail with source 1.
H-c The acknowledge is wrong (latch not cleared, handler re-enters): level 2 shows `latch still set` or handler entries far above pends.
H-d `idle` on CPU1 is the fault (stack limits, supply): levels 1 and 2 pass, level 3 faults at the first `idle` (stage has IDLE, not IDLERET).
H-e The wake works but misread behaviour is the same or worse: rejected/misread counters rise.
Outcome records for each are in the output of `e7dump.mjs` (stage bits, entries, latch, crash record with pc/rets/dbg/emu).

Images built from this tree (BlackBox, sha256 prefix; `docs/firmware/<channel>/`, git-ignored, rebuild with `node tools/op.mjs package-...`): control `e3e7` 1009 8510ee32015cc725; `c1w1` 1014 2c43f4b14e61416a; `c1w2` 1015 805d6d400ff5df0f; `c1w3` 1016 14ef5730411d6faf; `c1w3old` 1017 8cb14313a3ba1bc6. Handler disassembly checked (40 bytes, as listed above).

## 4. Hardware test protocol (needs flash approval; stock 360 MHz as the boot loader leaves it; CPU1 as production)
Common to every image. The pedal is battery powered: its power switch is the power cycle (unplugging USB is not enough). Rule set from earlier work: full power loss before and after each flash; 600 s soaks.
1. **Backup check:** known-good is BlackBox_1006 (26f17405); restore command and verification as in WP2 (all 52 presets compared with the backup). Do not flash anything but the images below.
2. **Control (`package-e3e7`, 1009, rebuilt in this tree):** the same E3+E7 compile with no wake code. 600 s soak (`node tools/research/e3/e7dump.mjs --soak 600 --presets 8,18,28,2 --dwell 150`), then `e3dump.mjs ... --read`. This is the baseline for jobs, PICK, RUN, GAP in this tree.
3. For each image in order **c1w1 (1014), c1w2 (1015), c1w3 (1016)**; c1w3-old (1017) only after a failure of c1w3, or as the A/B on the mechanism the owner approves:
   a. power off, flash, power off, power on;
   b. **three cold starts**, each: power on, `e7dump.mjs --soak 60`, power off. The pass rule below applies to each;
   c. **600 s soak** with preset walking (`--soak 600`) and `e3dump.mjs` read-out of per-service timing (PICK = wake latency, RUN, TURN, GAP, late blocks); optionally the same under USB reamp;
   d. only if all pass, go to the next level.
4. **Pass rule** (`e7dump --soak` prints `verdict PASS` and lists `wakeProblems`): CPU1 on and never left, rejected 0 and misread 0, late blocks 0, no change in the static clock/supply words, crash count unchanged, plus per level: L1 stage MAIN BANK GATE STI LOOP TAKEN and no handler entry; L2 also ISR, entries between 1 and pends, latch clear; L3 also IDLE and IDLERET, sleeps minus returns at most 1. Timing comparison against the control: no GAP max worse than 10 us (2,915 us with USB reamp: 2,925), RUN unchanged within 1 %, PICK reported (expect larger than 0.12 us at L3; limit for continuing: stays under 100 us, the E3 `over` limit).
5. **Stop rules:** the pedal restarts, freezes, shows a crash screen, or any pass-rule line fails: stop the ladder at that image. Before any other flash read the record (`e7dump.mjs`: crash record, `wakePreviousBoot`, stage bits; the record survives a restart; the next CPU1 start moves it to the previous-boot slot, and a second start overwrites that, so read before the second boot; the crash record survives a re-flash, as WP2 found) and keep the log in `docs/research/wp3/`. A frozen pedal needs the power switch, which loses `.noinit`: read first when the pedal still answers. At most one repeat of the same image after a fail, and only to confirm; then record and stop.
6. **Restore:** flash BlackBox_1006, power cycle, verify identity and a preset spot-check as in WP2.

Expected readings: H-a/H-d show as a crash record from CPU1 with `vec 0x104` (FAULT) and pc/rets/dbg/emu, or a freeze with stage bits: IDLE without IDLERET. A route fault reads in the record's EMU/DBG words. A source that does not reach CPU1 shows as pends > 0 with entries 0 at level 2 (and the latch bit left set).

## 5. Decisions the results feed
- All of c1w1-3 pass: the event wake works; the next question (WP3 close-out) is whether it improves reliability over polling (compare rejected/misread and crash rates over long runs; WP2 saw none to improve on at 360 MHz) and its PICK cost against the 0.12 us polling pickup. No production change without a decision.
- Level 1 or 2 fails: the failure record settles H-a/H-b/H-c; polling stays the production design.
- Level 3 fails only at `idle`: H-d; the interrupt path (level 2) can still be used for nothing in production; stop.
- Whatever the outcome, production CPU1 (polling, check word, retire/restart) is unchanged unless the owner approves a change.

## 6. Not done here / limits
Nothing flashed, so no hardware result exists yet. The cause of the old c1event fault remains unexplained. One unit only. E2 (hardware lock around the mailbox) and E1 (back-off) from the earlier register are not ported: no new evidence calls for them, and the synchronisation question is answered first by the counters (rejected, misread) in the control and level runs.

## 7. Hardware results so far (2026-12-06, BlackBox, stock 360 MHz, flashed from the known-good BlackBox_1006; backup verified first: 52 presets identical to the WP1 backup, 1006 sha 26f17405)
Not yet done at any stage: the three **cold starts** (they need a physical power cycle of the battery pedal, which cannot be done from here). Every stage below was a flash (restart) followed by a 600 s soak, so all results are warm-start results.

| stage | result | evidence (`docs/research/wp3/`) |
|---|---|---|
| control `e3e7` 1009 | PASS: 211,542 jobs, 0 late, CPU1 on throughout, static words unchanged, load max 72 / peak 74 %; E3 as WP2 (PICK 0.12 us mean, GAP 2,901.33 us, WAIT = RUN - 1 us) | `control-1009-soak-*.log`, `e3-ctl-1009-*.log` |
| level 1 `c1w1` 1014 | PASS: 213,441 jobs, 0 late, no handler entry (as designed), stage MAIN+BANK+GATE+STI+LOOP+TAKEN, static words unchanged. PICK mean 0.14-0.15 us (max 0.17): interrupts on in the poll loop cost about 0.02 us. icfg after gate 0x500, after sti 0x700, bank word 0x03000000 (source enabled at priority 1) | `c1w1-1014-*` |
| level 2 `c1w2` 1015 | **FAIL**: at the first job CPU1 faulted (E7: faults 1, why 4 = FAULT, jobs 0, request = complete = 1 after the retirement), the single-core fallback retired it and the pedal kept running on CPU0 (stable over 3 further reads, load 21 %, no crash record, no restart). Record: pends 1, handler entries 0, stage MAIN+BANK+GATE+STI+LOOP (no TAKEN: CPU1 never picked the job up), latch 0 after the pend and now. Level 3 and the old route were NOT run (stop rule) | `c1w2-1015-FAIL-record-*.json` |

The level-2 fault's pc, rets, DBG and EMU were **not** exported by the image as built: the single-core fallback retires CPU1 through `fm1_cpu1_retire`, which stored them only in `fm1_cpu1_fault` (RAM, not in the record). That is a gap in this instrumentation, not in the production path. Fixed in the tree (record now written in `fm1_cpu1_fault_c`, plus the retire reason): 1015 rebuilt, sha256 prefix 30fec8ffd0fddcf4 (the failing 1015 was 805d6d400ff5df0f). Re-flashing the rebuilt 1015 once, to read the fault record, needs owner approval (the approval named the original images). Until then the cause of the level-2 fault is **not determined**; what the existing record does say: the interrupt configuration of level 1 is safe; the failure is in the pend/handler step; the handler entry counter stayed 0 (the count is after the acknowledge store in the handler, so the fault may be in the handler's first instructions, or the interrupt may never have been delivered and the fault is something else the pend did).

After the failure the pedal was restored to BlackBox_1006 (sha 26f17405, manifest-checked) and all 52 presets read back identical to the WP1 backup (`presets-post.json`).

## 8. Diagnostic flash and closure (2026-12-06)
**Diagnostic 1015 (rebuilt, sha256 30fec8ffd0fddcf4, manifest-checked) flashed once.** The first attempt showed CPU1 *barred*, not faulting: the bar (`fm1_cpu1_bar`, `.noinit`) survives flashes (main hard-codes build id 403 in `fm1_cpu1_bar_build`), a switch-off with USB attached kept the RAM alive (second look: still barred, uptime 108 s), and only a complete power loss (USB unplugged, pedal off, as the owner then did) cleared it. After that the fault recurred at the first job, as in the first run: pend 1, handler entries 0, stage MAIN+BANK+GATE+STI+LOOP (no TAKEN, no ISR), faults 1, why 4, retire reason recorded (4), single-core fallback took over, no crash record, pedal stable.

**The fault record did not come out.** failPc, failRets, failDbg, failEmu, failCpu, failEchoes and the fault count in the record were all 0, although the compiled `fm1_fault_c` (disassembled: stores to `fm1_c1w0/1` after `fm1_cpu1_fault.count++`) contains the stores, and on the CPU0 path a CPU1 fault cannot have DBG_MSG = 0. So the stores did not reach the record, or the fault was handled in a way I did not model. I can say which hardware step did **not** fail: enabling CPU1 interrupts with the source armed (level 1 passes, 213,441 jobs). I cannot say whether the fault is the interrupt entry, the stack, the handler, the acknowledge, or CPU0's write to the shared latch (`0x1EEF1A0`). No instruction, exception type or stack state was captured. **The cause is not identified.** Saved: `c1w2-1015-FAIL-record-*.json`, `c1w2-1015diag-record-*.json`, `c1w2-1015diag-FAULT-record-*.json`.

The only cheap next step (not taken): export the `fm1_cpu1_fault` struct itself (pc, rets, dbg, emu, cpu: written by the unchanged production path and known to be visible to CPU0, since `count` and the retirement are) instead of copying it into the record. It would need one flash and one full power loss (USB out) for the owner. Not recommended before WP4: polling does what the programme needs.

**Restore:** BlackBox_1006 flashed (sha256 26f17405..., manifest-checked). Verified against the WP1 backup: 52 of 52 presets identical; slot 26, global settings (tuner 440, HPF 80, EQ flat, limiter 0, tuner lights 1, lights on), USB audio on, reamp off all identical (`presets-post2.json`, `state-post.json`).

**Honest qualification record.** Stages run: control, level 1 (pass), level 2 (fail, twice reproduced: once after a flash restart, once after a full power loss). The planned **three physical cold starts per stage were not done for the control or level 1**: a flash restart is not a cold start (the RAM, the CPU1 bar and `.noinit` records survive it, as this very investigation showed). The level-2 failure itself was seen after a full power loss, so its reproducibility does not depend on that gap, but no cold-start qualification exists for control or level 1. The 60-minute standard was not reached because no candidate passed. Level 3 and the old route (1017) were not run.

**Result.** The interrupt-driven wake does not work on this unit in the form tried (level 2), for an unidentified reason. It is parked. The polling CPU1 implementation is unchanged and is the production design: in WP2 and WP3 control soaks it ran 600 s runs with 211,542 to 238,865 jobs, 0 late blocks, 0 retirements, PICK 0.12 us mean (3.33 us worst), and the single-core fallback worked in the level-2 failures (the pedal kept running on CPU0). **Reliability is not improved or degraded by anything in WP3**: WP3 produced no change to production. Idle-power or idle-bus-traffic reduction (the only thing sleep would add) is an optimisation, not a correctness need, and was not measured. Event-driven sleep/wake is **not** a prerequisite for WP4: concurrent DSP needs CPU0 to run its share and wait for CPU1's job; CPU1 can poll. Recommendation: close WP3 on the polling implementation; keep `OP_C1W` (default off) on the branch as research code, not merged; reopen only if WP4 or power work shows a specific need for CPU1 to sleep.
