# UltraRig Alpha 14: clock, power and dual-core stability (interim, string-level evidence)

> **Status note 2026-12-05:** the authoritative status, ranking and task register is [MASTER-REGISTER.md](MASTER-REGISTER.md). Where this document disagrees (stale CPU1 statements, rankings, 'nothing validated', SOLA location), the master register governs. Detail below is retained as the historical record.


Scope: read-only. No code copied, no voltages changed, nothing flashed for this part. Input: `ultrarig-a14-app.bin` (686,376 B, the extracted app;
the brief's offsets match this file, `ultrarig-a14-decoded.bin` is the same content shifted by 0x120). Flash-region address = 0x02000120 + offset.

## Verified from the binary (strings, exact offsets)

| Offset | Text | What it shows |
|---|---|---|
| 0x5FCD4, 0x5FE57 | `CLKTEST`, `CLKTEST?` | a text command that starts / queries a clock test |
| 0x5FE4E, 0x62025 | `CLKSTATE`; `ERR CLKSTATE bad argument (BAD\|RESET\|RETRY\|HOLD\|CRASH)` | a command that reads the clock state and takes five verbs (mark bad, reset, retry, hold, record a crash) |
| 0x6296F | `CLKTEST started (the USB port goes away during the test and comes back at the end)` | the test disturbs USB, so it runs with the connection down and finishes by itself |
| 0x612B1, 0x61DE5, 0x61E47 | `ERR CLKTEST out of memory`, `... bluetooth still starting, try again` | it needs a scratch buffer and refuses while Bluetooth start-up is running |
| 0x6308E | `CLKTEST mhz= s= runs= err= result= state= rc= c0=a/b c1=a/b live=a/b blk= und= save= now= best= tested=` | per-core pass/total counts (c0 and c1), the frequency under test, the best so far, the list tested, and a save result |
| 0x633FC | `CLKSTATE mhz= state= why= target= hi= safe= boot= prev= prev_ok= ck= cr= best= steps= crash_step= bud= lim= base= eng= strike=a:b hold=` | a state machine: a target, a high step, a safe fallback, the previous boot's result, the clock register values (`ck`, `cr`), the ladder of steps, the step that crashed, a strike counter and a hold flag |
| 0x6301D | `VMON sysvdd= vdc14= vddio= vbat= ldo5v= vtemp= mV vbg_raw= lvd_en= lvd_rst= lvd_pnd=` | it reads SYSVDD, VDC14, VDDIO, battery, 5 V LDO and chip temperature in mV, and the low-voltage-detect enable, reset and pending bits |
| 0x62678, 0x627E6 | `CRASH <why> cpu= dbg= emu= reti= rets= other_pc=` and `CRASH prev ...` | a crash record that names the faulting core and the other core's PC, and keeps the previous boot's |
| 0x61E79 | `ETM c0 ... c1 ...` | trace words for both cores |
| 0x62D55 | `DSP ... c1_ok= c1_to= jobs= ...` | CPU1 job outcomes and timeouts counted |

## What this supports (inference from the strings, not yet from code)

1. The frequency is chosen per unit by a measured test, not fixed: a ladder of steps, per-core pass counts, a best result and a persisted outcome (`save=`).
2. Both cores are exercised and counted separately (`c0=`, `c1=`), and a crash during a step is remembered (`crash_step`, `strike`, `prev_ok`, `hold`) so the next boot does not repeat the failed step.
3. Voltage is monitored and a low-voltage reset path is visible (`lvd_*`), which suggests the clock decision is tied to supply margin.
4. The earlier recovered CPU1 worker (0x9812E, checksum passes over a 512-word array against a fixed value) fits a compute/RAM check on CPU1 inside that test.

## Not established (needs code tracing)

The questions in the brief that need register values (items 1 to 9, and the exact test procedure, step list, selection rule and storage location in 10 to 13) are **not answered**.
Reason: none of the CLK/VMON/CRASH strings is reached by an absolute 32-bit literal in the traversed flash code (a scan of every 2-byte-aligned literal finds
none pointing at or inside them). Many other strings are reached through a base literal `0x0205F670` plus an offset, so the handlers are probably reached
through that pool and through indirect tables the current index (`alpha14-index.json`, 31 unresolved stops) does not follow. Next step: extend the traversal
to track pool-base-plus-offset and the command table at 0x63CD0, then read the handlers. The public JieLi SDK files in `tools/` can then name the registers.

## Comparison with OpenPocket v106 (from this repo's source)

- OpenPocket sets 396 MHz unconditionally at boot (`fm1_clock_set_mult(297)`), checks only that the registers read back, and falls back to stock if they do not.
  It has no per-unit test, no persisted choice, and no crash-step memory.
- On the BlackBox in this study, v106 at 396 MHz crashed CPU0 3 to 11 s after a cold boot with CPU1 running; v42 (360 MHz) and v106 built at 360 MHz
  (`OP_CPU_MULT=270`) ran two cores without a crash for several minutes (warm boot for the 360 MHz build). That is consistent with a unit-specific clock margin,
  which is the problem a per-unit test addresses. It is a correlation on one unit, not proof.

## Code-level findings so far (decoder at 058b89b; addresses are file offset / runtime)

- All 115 command and reply strings in 0x60000-0x64000, including the CLK/VMON/CRASH ones, have **no absolute 32-bit literal references**. They are reached as
  pool base `0x0205F670` plus an offset (verified once: the `CLKTEST ... result=` formatter at 0x91A2 / 0x020092C2 loads the base and adds 0x3B3E, then calls a
  printf-style routine with about 20 stack arguments). That is the CLKTEST status printer; the routines that produce its values are not yet traced.
- 0x35CC: the clock getter. It reads the system clock source (0x10014, low nibble 6 = PLL1) and PLL1 CON1 (0x119AC) and returns ((mult << 2) & 0x3FFC) + 8) / 3.
  At mult 297 that is 396 MHz. It matches OpenPocket's PLL arithmetic (24 MHz / 12 x mult x 2/3).
- 0x6B97C-0x6B994: the CPU1 start. Entry word `0x01C7FFF8` is written, a ready byte is cleared, CPU1's control register `0x01EEE004` gets bit 3 set and bit 1 cleared,
  then CPU0 waits on the ready byte. The register writes are the same as `fm1_cpu1_start()` in OpenPocket. This part does not explain a stability difference.
- Not yet found: where PLL1 is written to (PLL1 CON0 `0x119A8` has no literal in the app), the voltage programming (it goes through the P33 indirect interface,
  so register indexes, not addresses, must be traced), and the CLKTEST step list and selection rule.

## Traced since the first note (decoder at 058b89b; file offset / runtime address)

- **Ladder (verified, data):** the halfword table at pool offset +1916 (file 0x5FCCC) is `360, 372, 384, 396` MHz. CLKTEST code indexes it by step (0x8EF4-0x8F1A).
  Steps are 12 MHz = PLL1 multiplier 270, 279, 288, 297 (the setter takes MHz and uses mult = MHz x 3 / 4).
- **Set-clock function (0x6BCE / 0x02006CEE), verified:** accepts 300 to 400 MHz only (else returns -3), requires the system clock source to be PLL1, does nothing if unchanged,
  and logs through event ids 403/405. For targets >= 360 MHz it first writes the P33 power register 6 field [2:0] = 7 (VDC14 level 7), waits 1 ms, then register 9 field [3:0] = 15
  (SYSVDD level 15), waits 1 ms, then calls the live PLL routine, then checks the result up to twice against a timer-based frequency measurement.
  **CORRECTION (2026-12-03):** OpenPocket production v106 does *not* do this. Commit 06e87d8, `firmware/openpocket.c` lines 968-974: v33 reverted v30's power settings; v106 only reads
  `vdc0 = fm1_vdc14(); sys0 = fm1_sysvdd(); dcdc = 0;` and leaves the boot loader's levels (documented as VDC14 3, SYSVDD 11, LDO). So at 396 MHz v106 runs on lower supply levels than UltraRig sets before it
  raises the clock. This is a real architectural difference and a leading suspect for this unit's CPU0 crashes at 396 MHz. Not yet measured on this BlackBox (see the register report plan).
  History: v30 (bddb272) set VDC14 7, SYSVDD 15, CON9 bit 4, the 1.3 V supply on the DC-DC, CON5 0x74, CON7 0xA5, CON8 0x96. v33 (cd6a627) reverted it because on a Pocket X with v32 the DSP ran about 25 % slower
  (DOOM SLUDGE 61 % -> 77 %) and crackled; the v33 note says the Pocket X re-test was still pending and named the code cache as the next suspect. The v30 change set was broader than UltraRig's two writes.
- **Live PLL1 routine (RAM, file 0x9922A / 0x01C0576A), verified:** a runtime reprogram. It asks CPU1 to park through a mailbox and waits for the acknowledgement (bounded by about 4 million polls), masks
  interrupts, waits for a CPU1 status bit (0x01EEE008 bit 14), pauses the flash/XIP controller (0x40200), writes the new multiplier into PLL1 CON1 (keeping the upper bits), waits through
  fixed delay loops, restores the flash controller, re-enables interrupts, releases CPU1 and returns the multiplier it reads back. It runs from RAM because the flash is paused.
  OpenPocket changes the clock only at boot, before CPU1 and interrupts, so it never needs this.
- **Callers of set-clock:** 0x8F1A and 0x9110 (the CLKTEST engine, next to its status printer at 0x91A2), and 0x18A20, 0x23748, 0x237D4 (not yet read).
- **CPU1 exercise worker (0x9812E, RAM), verified:** fills a 512-word buffer (pointer held in global state, from the `CLKTEST out of memory` allocation) with a linear congruential sequence, makes four
  passes of data-dependent indexed loads, 64-bit multiply-accumulate, rotate and xor writes back into the same buffer, compares one final checksum to a fixed constant, and adds to a run count and an error count.
  It repeats four times per call. This is a compute-and-RAM check with a golden result, run through CPU1.
- **Still not traced:** whether CPU0 runs the same kernel (the `c0=` counters suggest it), what `live=` and `blk=` measure, the pass/fail rule per step, the CLKSTATE boot decision, the saved format
  and where it is stored, and whether units differ. Items 11 to 13 of the brief remain open.

## What can be implemented independently in OpenPocket (design only, nothing built)

1. Per-unit clock step instead of a fixed 396: a stored step (360, 372, 384, 396) in the preset store's settings, read at boot before the PLL is set.
2. Qualification without a live PLL change: a user-started test reboots into a candidate step with a "testing" flag and a strike counter in `.noinit`; the boot runs a golden-checksum kernel on both cores
   (written independently, not copied) for a few seconds; a pass commits the step, and a crash or reset leaves the strike set so the next boot uses the step below and records the bad one.
3. Keep every existing protection: the CPU1 retire/bar logic, the boot guard and the safe mode stay as they are, and no voltage is changed (see the correction above: v106 does not currently raise VDC14 or SYSVDD, and any change to them needs separate approval).

## Remaining callers and the startup decision (read from the decoded code; paraphrased, not copied)

- The set-clock function has five callers: 0x8F1A and 0x9110 (the CLKTEST engine), 0x23748 and 0x237D4 (inside the **application start-up function**, which begins at 0x2337E), and 0x18A20 (not read yet).
- The start-up function reads a **state word at RAM 0x01C7FDD8** (next to OpenPocket's protected boot-state words at 0x01C7FD80 and 0x01C7FD88, so RAM that survives a warm reset, not a power loss).
  It checks a 12-bit magic (0xD06) in the top bits and a 0x1000 marker in bits 19:12, runs a validity check on the whole word, and unpacks a step index, flag bits (including bits 10 and 11) and a second index.
  The CLKSTATE strings `prev=`, `prev_ok=`, `ck=`, `cr=` correspond to this word, its validity and the clock check words.
- It loads a per-step state array (one byte per ladder step; the `steps=` string) from persistent storage into a local buffer, chooses the step index as the minimum of the stored index and the number of steps,
  turns the array into a target in MHz, caps the default target at **396**, logs the choice (event id 23), and calls set-clock. Step states seen in the code: 7, 8 and 9 (with 8 and 9 treated alike).
  A step in state 8/9 is promoted to 1 and the loop advances to the next step; a step not yet in state 7 is marked 7 when it is selected. I have not decoded the meaning of each state value.
- Only if the clock reads back as requested does it record the new frequency. If the start-up word is missing or fails its check, the code takes a different path (not yet read in full).
- **Persistence (inferred, not fully read):** the step array comes from persistent storage (the `CLKSTATE save %d` error implies a write); the RAM word records the attempt in progress across a warm reset.
  That is a design that survives a crash but a RAM word alone would not survive a power loss; the persistent array is what does.
- **Per-unit (inferred):** the stored array is per device, so units can end at different steps. Not demonstrated on more than the one image.
- **Clock sharing (item 7):** the set-clock function writes one PLL1 multiplier and the clock getter returns one frequency; no per-core divider write was found. HSB and LSB dividers live in `0x10008`
  ([17:16] and [10:8]); the CPU1 start touches the same register temporarily (bit 3), as OpenPocket does. The register report build records `0x10008` and `0x1EEE004` to confirm on hardware.
- **Still open:** the CPU0 side of the test, the pass rule per step, the meaning of the step state values, the storage backend and format, the caller at 0x18A20, and the path taken when the start-up word is invalid.

## UltraRig power preparation (decoded; Alpha 14 BlackBox image only, 2026-12-03)

- P33 field-write helper at 0x01C00F4A (args: register, start bit, width, value); 37 call sites traced.
- **Start-up power init (file 0x10B4-0x114A):** VDC14 (reg 6 [2:0]) = 7; if ANA_CON0 bit 3 (DC-DC) is not already set: LDO on (bit 2) -> wait -> DC-DC on (bit 3) -> wait -> LDO off (bit 2), each wait a 1000-count loop;
  then ANA_CON7 = 0xA5, ANA_CON8 = 0x96, SYSVDD (reg 9 [3:0]) = 15. So UltraRig **switches the 1.3 V supply from the LDO to the DC-DC** and sets the stock DC-DC tuning bytes (the same set v30 copied).
- Set-clock (0x6BCE) writes VDC14 = 7 and SYSVDD = 15 again before any target of 360 MHz or more (idempotent after the start-up init).
- Other writes seen: SYSVDD = 9 at four sites (0x1012A-0x10186, and RAM 0x98AB2), reverse switch DC-DC -> LDO at 0x105C2/0x105DC (bit 2 on, bit 3 off), RAM routines writing VDC14 with a variable value (0x988EC, 0x98B4C): a supply that follows the clock or a power state. Not yet read.
- Only a BlackBox image is available here; whether it differs on a Pocket X is **not established**.
- v30 versus v106 versus UltraRig: v30 set VDC14 7, SYSVDD 15 **and** changed the regulator mode (LDO -> DC-DC with CON7/CON8, CON5 0x74, CON9 bit 4). v33 reverted both. The Pocket X slowdown in the v33 note can therefore come from the regulator mode or the CON5/CON9 bits, not necessarily from the two level fields.

## K1 remainder (2026-12-05, static; stopped at diminishing returns)

Tooling note: the call-edge index treats `0x86E0..0x2808C` as one function, so caller attribution there is only by instruction offset; string references use a per-function base register (e.g. base `0x5F54D` gives `CLKTEST?` at `0x5FF77` from `r11 + 2602`), so strings cannot be resolved by a single constant.

**Verified (A):**
- Host text commands exist for the clock logic: `CLKTEST` (starts the test; the USB port goes away during it), and **`CLKSTATE` with an argument `BAD|RESET|RETRY|HOLD|CRASH`** (`0x62145` error text; `OK CLKSTATE CRASH` at `0x60CB7`). So the per-step state array can be set from the host, which confirms these five names as the externally settable state values (their mapping to the internal values 7/8/9 etc. is **not** decoded).
- Report strings: `CLKSTATE ... state=%s why=%s ... prev=%08x prev_ok=%d ck cr best steps crash_step bud lim base eng strike=a:b hold=` and `CLKTEST ... result=%s state=%s ... save=%d now best tested=%s`; state words `untested` (`0x5FF80`) and `same` (`0x5FF89`) are among the names. `ERR CLKSTATE save %d` means a persistence write whose return code is reported.
- **Caller `0x18A20`:** inside a text-command handler: it parses up to three decimal digits from the command line, clamps against the literal 396 (`0x189A0`), takes a pre-call at `0x18A0E`, calls set-clock (`0x6BCE`, `r1 = 0`) at `0x18A20`, then makes a matching post-call with the saved value (`0x18A26`). Reading: a **manual host "set clock to N MHz" path (N <= 396)**, bracketed by a save/restore pair (probably a stall/lock around the live PLL change). The command name is **U**. B.

**Not recovered (and why):** the per-step pass rule, the numeric meaning of states 7/8/9, the storage backend and format of the step array, and the invalid-start-up-word path. Each needs following the 12-bit-magic word handler (`0x01C7FDD8`) and the persistent-store driver through the oversized `0x86E0` region, where the index gives no call-graph help; the cost is high and the output would not change an OpenPocket decision, because the transferable idea (per-unit measured step with strike/hold and a safe fallback) is already established.

**Implication (unchanged):** the clock ladder (360/372/384/396), live PLL change with CPU1 parked and flash paused, and host-settable step states are the UltraRig technique; OpenPocket's independent version remains a design note only (see above). K1 is therefore marked **partial; remaining items deferred**.
