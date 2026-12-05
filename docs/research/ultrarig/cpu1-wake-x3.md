# X3: how UltraRig Alpha 14 wakes CPU1 (static)

Status: static, no hardware. Decoded app, decoder pi32v2-isa 058b89b, offsets are app offsets (runtime = app + 0x02000120 in flash, RAM copies as in architecture.md).

## Chain (A: instruction facts)
1. **CPU1 worker loop** (`0x2842A`): if the job word `[0x01C1E048-block +744]` is non-zero, run the job. Otherwise set an idle flag (`+39` = 1), `csync`, re-read the job word (closes the lost-wake window), and if still empty **pend on a kernel semaphore** (object at base+5140, timeout 0, call at `0x28460`); clear the flag on return.
2. **CPU0 publish** (`0x5DC8`): store job word (`+744` = 1), `csync`, read the idle flag; **only if CPU1 is flagged idle** call the kernel semaphore post (`0x6CDCA`/`0x6CDD0`) with the same object, then a priority check (`>= 27` -> yield call `0x6B44A`). If CPU1 is still running (flag 0) there is no kernel call at all: the job is picked up by CPU1's own re-read.
3. **Kernel post** (`0x6CDD0`): `lockset` (hardware lock, nesting counter per core), increments the semaphore count, readies the waiting task, `lockclr`, then the scheduler.
4. **Scheduler cross-core pend** (`0x6B450`, loop at `0x6B5E6-0x6B622`): under `lockset`, for core i = 0, 1 it compares the core's current task with its newly selected task; if they differ it executes **`[0x01EEF1A0] |= 1 << r5`** with r5 = 7 for core 0 and r5 = 6 for core 1 (`r9 = 0x01EEF1A0` loaded at `0x6B4BE`). This is the "cross-core ILAT write not found as a literal" of the earlier passes: the bit number is a loop variable, and the same write is made by either core.
5. **Receiving side**: per-core soft IRQ handlers registered at `0x6B816` (`request_irq(0x7F-n, ..., cpu = core)`) perform the task switch; CPU1 reaches the worker via its own scheduler and IDLE1 (`idle` at `0x6DD5A`) between tasks.

## Part 2: the soft-IRQ handler, routing and comparison with OpenPocket (static)

Call targets below are relative to the *next* instruction (checked: `0x5DE2` -> post `0x6CDD0`, `0x5DF2` -> scheduler `0x6B450`).

### Verified instructions (A)
- **Registration** (`0x6B816`): `request_irq(idx = 0x7F - n, prio = 0, handler = 0x590C6 (runtime 0x020591E6), cpu = n)`; one handler for both cores. `request_irq` (`0x48C`) stores the handler in the **shared** vector table (word `[0x01C7FE00 + idx*4]`), forms the 4-bit nibble `(prio<<1)&0xE | 1` and writes it into the **per-core ICFG bank**: `0x1EEF300` for cpu != 0, `0x1EEF100` for cpu 0 (same format and banks OpenPocket uses, `fm1_cpu1.h:67,219`). So SOFT7 (idx 127) is enabled only on CPU0 and SOFT6 (idx 126) only on CPU1.
- **Handler `0x590C6`**: `cli; lockset; csync x5`; push `{r15-r0}` and `{psr, rets, reti}`; call `0x28B2E` (clears bit 3 of `0x1EEF0D0 + (cnum<<9)`: OpenPocket's `EMU_CON` bit 3, its stack-limit enable); pop, `sp = usp`, push again, **store sp into the current task record**; call the picker `0x6DC44`; load the next task's sp, restore, `usp = sp; sp = ssp`; push/pop once more around call `0x28B42` (sets `EMU_CON` bit 3 again); `lockclr; sti; rti`.
- **Picker `0x6DC44`**: `current[core] = next[core]`; **acknowledge: writes `1 << (7 - core)` to `0x1EEF1A4`** (the ILAT clear word, same address from both cores); loads the next task's stack-limit values (task record +120 and +8) into per-core registers at `0x1EEF0E0/0E4 + (cnum<<9)`.
- **Pend side** (`0x6B5E6`): `[0x1EEF1A0] |= 1 << (7 - core)` under `lockset`, from whichever core runs the scheduler (X3 part 1).
- **Wake protocol**: CPU0: store job, `csync`, read CPU1's idle flag, post only if set. CPU1: set flag, `csync`, re-read job, pend on the semaphore. This is a Dekker-style store/load pair with a fence on each side: no job can be published after CPU1's final check without CPU0 seeing the flag.

### Corroborated by running firmware, not by an instruction alone (B)
- Both cores acknowledge at the **same** address (`0x1EEF1A4`) and CPU0 pends CPU1's source through `0x1EEF1A0` bit 6. Since UltraRig runs two cores at 360-396 MHz, a write to `0x1EEF1A0` bit 6 **does** raise SOFT6 on CPU1. Consistent reading: the soft-source latch is one shared register and the per-core ICFG banks decide which core takes each source. (If the latch were banked per core, CPU0's `0x1EEF1A0` write could not reach CPU1.)
- ISA project (`hwtest`, app2-app4): soft interrupts 0..7 reach vectors 120..127 when pended by `ILAT_SET` bits; `idle` returns only with the global gates (`icfg` bits 8 and 9) on and the source enabled; with both gates off it never returns (watchdog). Tested contexts were CPU0's; **CPU1 soft-IRQ delivery is untested there**.

### Comparison with OpenPocket `c1event` (`fm1_cpu1.h:200-240`, `fm1_cpu1.S:23`)
| Item | UltraRig | OpenPocket c1event |
|---|---|---|
| Source | SOFT6 (idx 126), per-core | SOFT0 (idx 120) |
| Pend write | `0x1EEF1A0` bit 6, from CPU0 | `0x1EEF3A0` bit 0 (CPU1's bank latch by address) |
| Ack | `0x1EEF1A4`, bit `7-core` | `0x1EEF3A4` bit 0 |
| Enable | `request_irq`, nibble in `0x1EEF300` | direct nibble in `0x1EEF300`, `icfg |= 0x100`, `sti` |
| Handler | full context switch, `cli`/`lockset`, EMU limit off/on | `{r1-r0}` save, ack, `rti` |
| Sleep | `idle` in IDLE1 task context | `idle` in the job loop |
| Wake policy | only when CPU1 declared idle | every job + every 64 polls |

### Answers to the requested questions
- **SOFT6 routing / vector**: enabled by ICFG nibble in CPU1's bank, vector in the shared table. Same mechanism OpenPocket uses for SOFT0. (A)
- **Ack / pending clear**: write `1 << (7-core)` to `0x1EEF1A4`, inside the handler path (picker). OpenPocket clears with `0x1EEF3A4`. Whether `0x1EEF3A4` clears the same latch as `0x1EEF1A4` is **U**.
- **Entry/return, state preservation**: UltraRig saves `r15-r0` and `psr, rets, reti` by software because it switches tasks; OpenPocket's ISR touches only r0/r1 and calls nothing, so saving `{r1-r0}` and `rti` is sufficient **for a handler that returns to the same context** (A for the instructions; the sufficiency follows the ISA test handlers, which push the same sets). No RTOS is required for the wake itself.
- **Stack/context**: the context switch (stack swap, per-task stack limits at the EMU bank, bit 3 off during the swap) is an RTOS need. OpenPocket has one stack pair per core and sets limits once, so it does not need it.
- **Semaphore semantics**: count + waiting task + `lockset` section; wake = make task ready, pend soft IRQ if the target core's current task changes. A kernel feature, not required for a polled mailbox.
- **Missed-wake protection**: UltraRig: flag/fence/recheck/semaphore count (a post before the pend is remembered in the count). OpenPocket: re-pend while `taken != req`. Remaining OpenPocket window: pend latched between the last `request` check and `idle` is delivered before `idle` starts (the ISR runs, then `idle` sleeps) and the next re-pend only comes after up to 64 polls, so a wake can be late but not lost. (D)

### Could the earlier `c1event` failure be explained?
Evidence in the repo (`io-latency/c1sync-c1event-2026-12-04T0015Z.log`): the run ended with **`idles` = 1, `jobs` = 0, `faults` = 1, `req` = `comp` = 1, `rej` = 0**, "CPU1 LEFT" at 1.5 s. So CPU1 reached its first `idle` once and faulted around it, before running any job. **The fault record (pc, cause) is not in the preserved evidence**, so no cause can be claimed.

| Candidate | Evidence | Status |
|---|---|---|
| Wrong wake register/bit | UltraRig proves `0x1EEF1A0` bit 6 reaches CPU1; nothing proves `0x1EEF3A0` bit 0 does. A wrong register alone would give a **hang (never wakes)** with `taken` not following, not a fault | possible for a missing wake; **does not explain a fault** |
| Idle/enable configuration | ISA: `idle` needs both icfg gates; OpenPocket sets bit 8 then `sti` (bit 9 via `sti`) | plausible, untested on CPU1 |
| Stack / EMU stack limits | UltraRig's handler turns `EMU_CON` bit 3 off around stack changes and reloads limits. OpenPocket's CPU1 keeps bit 3 on with limits over both stacks; a handler entry running on a stack outside `[lo,hi]` would trap (**an exception, i.e. a fault**) | **best-fitting hypothesis for a fault at first wake**, unproven |
| ISR content | touches r0/r1, ack write, `csync`, `rti`; code is in RAM | looks sound |
| Latch semantics | if the latch is shared, CPU1's ack at `0x1EEF3A4` may not clear the source and the ISR would re-enter endlessly (stack growth -> stack-limit trap) | plausible, untested |

No root cause is claimed. A decisive step would read CPU1's fault record (`pc`, `rets`, EMU/DBG message) from the `c1event` image, which needs hardware (deferred).

## Closure
X3 static work is complete. Remaining items are **hardware-only and DEFERRED**: any wake-bit test, reading the fault record, stack-limit experiment. No scheduler design is started.
