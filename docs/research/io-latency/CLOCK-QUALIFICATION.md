# Clock, supply and dual-core stability: corrected comparison, diagnostic design and test plan

Status: design only. Nothing here changes voltages, forces CPU1, or flashes a new image. The one image built for this document (`package-regdump`) only reads registers and needs your approval to flash.

## 1. Corrected comparison (production v106 = 06e87d8)

| | OpenPocket v106 | UltraRig Alpha 14 (decoded) |
|---|---|---|
| Target clock | 396 MHz, fixed (`OP_CPU_MULT` 297), set at boot before CPU1 and interrupts | ladder 360 / 372 / 384 / 396 MHz, default cap 396, set at start-up and on test |
| VDC14 / SYSVDD | **not raised.** `openpocket.c` 968-974 only reads `fm1_vdc14()`, `fm1_sysvdd()`; levels stay as the boot loader leaves them (documented VDC14 3, SYSVDD 11, LDO). v30 raised them; v33 (cd6a627) reverted | writes VDC14 = 7 then SYSVDD = 15 (1 ms apart) before any target of 360 MHz or more |
| Clock change | boot only | live PLL1 reprogram from RAM with CPU1 parked, interrupts off, flash controller paused |
| Verification | registers read back; stock clock restored if not; timer check in the probe build | timer-based frequency check, up to two tries |
| Per-unit choice | none | stored per-step states, RAM state word (0x01C7FDD8) with magic and check across warm resets |
| Both-core test | none | golden-checksum kernel on CPU1 (and counters for CPU0), step by step |

The v30 to v33 history: v30 set VDC14 7, SYSVDD 15, CON9 bit 4, the 1.3 V supply on the DC-DC, CON5 0x74, CON7 0xA5 and CON8 0x96. v33 reverted all of it because on a Pocket X with v32 the DSP ran about 25 % slower
(DOOM SLUDGE 61 % to 77 %) and crackled; the v33 notes left the Pocket X re-test open and named the code cache as the next suspect. UltraRig writes only the two level fields, so v30 is a broader change than UltraRig's.
The project's own handbook already lists "whether CPU1's shared-RAM misreads depend on supply level, clock or temperature" as unknown (HARDWARE-HANDBOOK.md, open questions).

Working hypothesis (untested): at 396 MHz on boot-loader levels this BlackBox lacks supply or timing margin, and the CPU1 misreads and CPU0 exceptions are the symptom. 360 MHz (v42, and v106 built at 360) ran two cores without a crash on the same unit.

## 2. Step 1: read the supplies and clock tree on this BlackBox (needs approval to flash)

`node tools/op.mjs package-regdump` builds `docs/firmware/regdump/` (SHA-256 BlackBox `5e0634611467ecf525cb74c2b02a6c4909587cec185ea1109aa4029930eb9375`): v106 at 360 MHz (`OP_CPU_MULT=270u`) plus the CPU1 fault record plus a **read-only** report in PING.
It reads P33 ANA_CON0 to ANA_CON9 (regulator mode, DC-DC or LDO, VDDIO), PINR_CON, RST_SRC (power-on versus soft reset), the boot and current VDC14 and SYSVDD levels, and SYS_CLK_CON, CLK_MUX, HSB/LSB divider, PLL1 and PLL0 control, flash divider and CPU1 control.
`node tools/research/iolat/regdump.mjs` prints them. It writes nothing to the pedal. This answers: what levels this unit actually has, the regulator mode, whether CPU1 has a separate divisor, and the boot loader's configuration.
It is a flash of a research image, so it waits for your go-ahead; the pedal is currently on the earlier c1diag360 image.

## 3. Step 2: independent dual-core diagnostic (design)

Written from scratch, golden results computed on the host and also checked by CPU0 against a second independent implementation; no UltraRig code or constants are reused. One test image, run from a diagnostic page or editor command, never during normal use.

| Test | What it exercises | Pass rule |
|---|---|---|
| Integer | 32-bit and 64-bit multiply-accumulate, shifts, rotates, division, with data-dependent branches | checksum equals the host value on both cores, every pass |
| Floating point | the engine's real float kernels (biquad, FFT, interpolation) on fixed inputs | bit-exact against the host render of the same input |
| Shared SRAM | each core owns a buffer; walking-ones, address-in-address and pseudo-random patterns written then read back by the *other* core after a barrier | zero mismatches; any `0x00200000`-style misread logged with address |
| Concurrent buffers | both cores read and write their own buffers at full rate at the same time (as the DSP does) and verify their own data afterwards | no corruption in either buffer |
| Cache and fetch | code run from XIP flash and from RAM, loops larger than the instruction cache, jumps across the cache line and the 0x01C60000 region | results unchanged, no exception |
| Mailbox | the real job mailbox at full rate (request, check word, complete) for millions of jobs | no rejected or lost job |
| Sustained load | CPU0 and CPU1 both run the real engine on a representative preset for the whole test, with the audio interrupt live | no late block, no clip, no retirement |
| Clock | TIMER4 measurement of a fixed loop on both cores every few seconds | within tolerance of the nominal clock, equal on both cores |
| Faults | record every exception (core, PC, DBG, EMU), every CPU1 retirement reason and the reset source | counts of zero |

A few seconds of checksum testing is **not** a qualification. A candidate step needs: at least 10 minutes of the sustained test per step, repeated across at least 5 true power-on starts, plus the audio workloads below. Warm and cold starts are told apart by `P3_RST_SRC` bit 0 (power-on) and a `.noinit` magic, and recorded separately; a pass after a warm reset does not count as a cold pass.

## 4. Step 3: controlled comparison at 360, 372, 384 and 396 MHz

Four builds that differ only in `OP_CPU_MULT` (270, 279, 288, 297), same firmware, memory layout, audio configuration and inherited supply levels (no raise). Order low to high; stop at the first step that fails the criteria.

For each step: 5 true power-on starts (battery only, off at least 30 s, USB removed), 10 minutes idle with CPU1 running, then 10 minutes each of: Gig (about 20 %), Ziggy (about 57 %), POLY OCTAVE 2 with VALVE (about 78 % at 396), and the USB reamp. Record per start: reset source, CPU1 on or retired and why, crashes, late blocks, load and peak.
A step passes with zero crashes, zero retirements, zero late blocks and no load shed. Each build is a separate flash and needs approval. A second matrix (same four steps with the levels raised as UltraRig does) is a separate proposal that changes internal voltages and needs its own approval.

## 5. Step 4: per-unit qualification and recovery (design only)

Prefer boot-time selection; a live PLL change adds the CPU1 park, flash pause and RAM-resident code UltraRig needs and has no demonstrated benefit here.

- **Persistent record, not `.noinit`.** Two flash records in the settings area, written with the store's existing header-last commit: KNOWN_GOOD step (default 360, never overwritten until a candidate succeeds) and a TRIAL record. A candidate that has not committed is never the clock a power loss falls back to.
- **Boot order.** The chip starts at the boot loader's stock clock. Read the records first (at that clock). If a TRIAL exists, write one append-only attempt mark to flash **at the safe clock**, then set the candidate clock. If there is no TRIAL, set KNOWN_GOOD.
- **Bounded attempts.** One attempt per candidate. A boot that finds a TRIAL whose attempt mark exists but no COMMIT treats the candidate as bad (write BAD, use KNOWN_GOOD). This holds across crash, reset and complete power loss, because the mark is in flash. No endless loop: at most one trial boot per candidate, and BAD marks persist for the build.
- **Boot guard compatibility.** The guard enters the recovery loader after two failed starts. A failed trial counts as one; because the next boot falls back to KNOWN_GOOD, the guard never reaches two from qualification alone.
- **Commit.** Only after the full sustained qualification above passes at the candidate clock does it write COMMIT, which becomes KNOWN_GOOD. A flash write on a unit that may be unstable is done at the safe clock only, never at the candidate.
- **Kept as is:** CPU1 retirement and the bar, the boot guard, safe mode, the firmware recovery path (`make rescue`), and the existing stock-clock fallback if the PLL registers do not read back.
- **Separate reviewed change, not part of this:** the CPU1 bar build id is hardcoded (`fm1_cpu1_bar_build(403u)`, `openpocket.c:673`), so a bar survives every reflash and only a real power loss clears it. Propose deriving it from the build number so a new build gets a fresh chance, reviewed on its own because it changes when CPU1 is retried after a crash.

## 6. What is still open

The CPU0 side of UltraRig's test and its pass rule per step, the meaning of its step state values, its storage format, and the caller at 0x18A20 (see `Ultrarig/research-private/clock-stability.md`). None of those change this plan.

## 7. Measured on this BlackBox (regdump build, 360 MHz, 2026-12-03)

Read twice: after a flash (warm) and after a cold start (switched off, USB unplugged, about 30 s). The values are identical.

| Register | Value | Reading |
|---|---|---|
| P33 ANA_CON0 / 1 / 2 | 0x77 / 0x60 / 0x18 | 1.3 V supply on the LDO (bit 2 on, DC-DC bit 3 off) |
| ANA_CON5 / 7 / 8 | 0x47 / 0x00 / 0x00 | none of v30's DC-DC settings (0x74 / 0xA5 / 0x96) |
| ANA_CON6 [2:0] | 3 (0x0B) | VDC14 level 3, about 1.40 V |
| ANA_CON9 [3:0] | 11 (0x1B, bit 4 set) | SYSVDD level 11, strong-drive bit already set |
| PINR_CON, RST_SRC | 0x00, 0x01 | long-press reset off (written at boot), reset source power-on |
| SYS_CLK_CON | 6 | system clock from PLL1 x 2/3 |
| PLL1 CON0 / CON1 | 0x0940022B / 0x0750310C | multiplier 270, 360 MHz (the stock values) |
| HSB/LSB divider (0x10008) | 0x00010200 | HSB /2, LSB /3; no per-core divider found |
| Flash divider, CLK_MUX | 1, 0x1C1 | as the stock clock |
| C1_CON | 0x01000000 | CPU1 control as left after start |

Both cores share one system clock and one divider set. The supplies are the boot loader's levels (VDC14 3, SYSVDD 11, LDO), confirming v106 raises neither.
With this build (v106 at 360 MHz, boot-loader supplies) CPU1 has run from a cold start for more than 3 minutes at 22 % load with `secondCore` true, no late block and no fault record (the c1diag record reads 0/0/0/0).
That is a baseline, not a qualification: the 10-minute and multi-start criteria in section 4 are not yet met.
