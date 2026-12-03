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

## 8. Screening results, 2026-12-03 (this BlackBox, boot-loader supplies unless stated)

Images: `regdump360/372/384` (v106 + OP_C1DIAG + OP_REGDUMP, only OP_CPU_MULT differs: 270, 279, 288), `regdumpv384/v396` (the same plus OP_VRAISE: VDC14 7, SYSVDD 15 raised before the clock is set, regulator mode untouched). Harness: `tools/research/iolat/screen.mjs` (PING every 3 s, presets Gig 20 %, Ziggy 57 %, POLY OCTAVES 70-75 %, 60 s each; the USB reamp is not covered). Logs: `screen-*.log` in this folder.

| Step | Supplies | Measured clock (1M-loop, T4 ticks) | Cold starts | Soak | Verdict |
|---|---|---|---|---|---|
| 360 MHz | VDC14 3, SYSVDD 11, LDO | 600000 (ref) | 5 / 5 power-on, identical registers | 2 x 10 min (warm, cold), 195 polls each, 0 late blocks, max load 74-75 % | pass |
| 372 MHz | same | 580646 (1.0333 x) | 5 / 5 identical | 2 x 10 min, 0 late, max load 72 % | pass |
| 384 MHz | same | 562501 (1.0667 x) | not run | stall at 173 s, then at 53 s on a retry, both in POLY OCTAVES (load 70 %, no late blocks, no c1diag, CPU1 on) | **fail** |
| 384 MHz | VDC14 7, SYSVDD 15 | 562501 | not run | 10 min warm, 0 late, max load 70 %, peak 74 % | pass (one run) |
| 396 MHz | VDC14 7, SYSVDD 15 | 545455 (1.1 x) | not run | stall at 513 s, in Gig (20 % load, 20 s after the preset switch), POLY OCTAVES and Ziggy had run 3 times each | **fail** |

Failure signature, all three: the pedal stops answering PING, no exception screen, no "LAST START FAILED", no c1diag record, CPU1 still on in the last good poll, then the pedal is back by itself (watchdog). It is a silent stall of CPU0 (or both cores), not the vec-1 exception seen at 396 MHz on the boot-loader supplies. It did not follow DSP load: the 396 MHz stall was in the lightest preset.

Findings:
- The DSP time is constant across the clocks: load x clock = 26640 (360), 26784 (372), 26880 (384, supplies up). The raised supplies on the LDO cost nothing in DSP time on this BlackBox (the v30 slowdown, see section 9, is not reproduced by VDC14 7 + SYSVDD 15 alone).
- The raised supplies moved the 384 MHz stall from under a minute to a pass; 396 MHz with them lasted 8.5 minutes. Supply headroom is one factor, not the whole answer. The levels are at their maximum (7 and 15): there is nothing left to raise.
- **The reset source is sticky.** P33 RST_SRC read 0x01 after every power-up, 0x04 (watchdog) after the first watchdog reset, and stayed 0x04 across later warm boots and a reflash (the updater's reboot). It is not cleared by a read or by the soft reset. Only a power loss restored 0x01. So a "0x04 now" does not show a new watchdog reset. The research images therefore carry a `.noinit` boot counter (reported in the register report, and watched by the harness: a change mid-run logs "RESET SEEN"); the clearing semantics of RST_SRC itself are not documented in anything available here (no JieLi SDK headers in the toolchain) and are not tested yet.
- The supplies P33 keeps across a warm reset were the boot loader's again after a reflash: the updater's reboot restores them (read at boot: VDC14 3, SYSVDD 11 after flashing the raised image).
- Reaching 396 MHz on this unit is not shown. The best verified clock at the boot-loader supplies is 372 MHz (+3.3 % over stock).

## 9. DC-DC investigation: review before any flash (prepared 2026-12-03, nothing flashed)

**v30 (bddb272) versus v33 (cd6a627), what changed.** v30 set at start: VDC14 7, SYSVDD 15 (a level per 100 us), CON6 bit 3, CON9 bit 4 (SYSVDD strong drive), the 1.3 V supply LDO -> DC-DC (LDO on, 1 ms, DC-DC on, 1 ms, LDO off, 1 ms), CON1 0x20, CON7 0xA5, CON8 0x96, CON5 0x74, CON0 bit 7, ANA_KEEP, CON2 bit 6, WLDO12_AUTO 0xC0. v33 removed all of it because a **Pocket X** with v32 ran DOOM SLUDGE at 77 % instead of 61 % and crackled (AUDIO-SDK.md, v33). The notes themselves say the link to the supplies was never proven, and the DSP then ran from flash (the code cache change came later). v30 did boot on the BlackBox with the DC-DC (boot OK at 6 s; its reset was the long-press pin, fixed in v31), so the BlackBox runs on the DC-DC. v30 changed levels and regulator together; nothing isolated them.

**What this session isolates.** VDC14 7 + SYSVDD 15 on the LDO, no other change (`OP_VRAISE`): no DSP slowdown on this BlackBox (load x clock constant to 1 % at 360/372/384). So the 25 % slowdown is not from the levels. Remaining v30 suspects: the regulator mode, CON5 0x74 (VDDIO drive), CON1/CON2/ANA_KEEP/CON0 bit 7, WLDO12_AUTO, or the Pocket X itself.

**Hardware.** Both official images (BlackBox_020, PocketX_016) run the same power init (AUDIO-SDK.md, v30): LDO on, DC-DC on, LDO off, then CON7 0xA5, CON8 0x96. UltraRig Alpha 14 on the BlackBox does the same (decoded, clock-stability.md). So the BlackBox's stock firmware, v30 and UltraRig all use the DC-DC on this hardware, with the stock transition order and tuning. What I cannot establish from software or from any file here: the inductor and capacitors on the board (needs the schematic or a board inspection), and the board revision of this unit. Not in the notes: how UltraRig's reverse switch (DC-DC -> LDO at 0x105C2/0x105DC) is used. The public JieLi SDK headers are not in the toolchain, so the register meanings come from our own decoding, not from vendor documentation: a gap.

**Candidate (built, not flashed).** Two images that differ in exactly one thing, both 360 MHz (OP_CPU_MULT 270), both with VDC14 7 + SYSVDD 15 raised before the clock, everything else identical, both with the register report and boot counter:
- `docs/firmware/regdumpldo360` (control): raised levels, LDO.
- `docs/firmware/regdumpdcdc360` (candidate): the same plus `OP_DCDC`: only if ANA_CON0 bit 3 is clear, LDO on, 1 ms, DC-DC on, 1 ms, LDO off, 1 ms (the SDK's order, done before audio and before CPU1 start so no mute is needed); then ANA_CON7 = 0xA5, ANA_CON8 = 0x96. **Not included** (to keep it isolated): CON5 0x74, CON1, CON2, ANA_KEEP, CON0 bit 7, WLDO12_AUTO, CON6 bit 3 and CON9 bit 4 (these two are already set at the boot loader's values: ANA_CON6 0x0B, ANA_CON9 0x1B).
- The expected report for the candidate: ANA_CON0 bit 2 clear, bit 3 set (0x7B-class), CON7 0xA5, CON8 0x96, VDC14 7, SYSVDD 15.

**Comparison plan (ldo360 versus dcdc360, 5 cold starts each, then 30 minutes each).** Measured by the harness: load and peak per preset (DSP time), late blocks, CPU1 state, boot counter, USB link drops (PING errors), reset events. Not measurable by the pedal: audio noise floor (needs a loopback recording with the interface; compare the two images' silence floor and the crackle by ear), temperature and supply current (a USB power meter and a thermometer on the board, by the user). The DC-DC is a switching regulator, so a noise-floor check on the audio output with and without it is the most likely place for a regression, and was the reported symptom (crackle).

**Gate.** If dcdc360 shows no regression against ldo360 (same loads to 1 %, no late blocks, no resets, clean noise floor), propose dcdc at 384 MHz, then at 396. Supply levels stay at 7 and 15. No CPU1 safety mechanism is touched.

### 9.1 Pre-flash verification (2026-12-03)

**Transition sequence.** Stock BlackBox/PocketX (AUDIO-SDK.md v30 notes): LDO on, DC-DC on, LDO off, 1 ms apart, then CON7 0xA5, CON8 0x96. UltraRig Alpha 14 (BlackBox image, decoded 37 call sites of its P33 field-write helper): at 0x10B4-0x114A VDC14 = 7; if ANA_CON0 bit 3 is clear, bit 2 = 1, bit 3 = 1, bit 2 = 0; CON7 and CON8 written; SYSVDD = 15. The candidate repeats exactly this, in this order, before the clock is set. The public JieLi SDK headers for the WL82 are not available here and two web searches found none; the public documents of other JieLi families only say that the core supply has an LDO mode and a DC-DC mode, that the LDO is weak and runs hot, and that the DC-DC mode needs the external DC-DC parts on the board ([AW31 low-power page](https://doc.zh-jieli.com/AW31/zh-cn/master/other/lowpower/index.html), [AC792 PMU page](https://doc.zh-jieli.com/AC792/zh-cn/wifi_video_master/module_example/system/pmu.html)). Those are different chips: they do not verify the WL82 register order. **The sequence is verified against two firmware sources (stock, UltraRig), not against the SDK.**

**Omitted writes: are any prerequisites?** In UltraRig's own start-up the switch block (0x10B4-0x114A) contains only VDC14, the switch, CON7, CON8 and SYSVDD. Its later start-up function (0x2337E) writes the other things separately, after the switch: ANA_KEEP [5:0] = 0 (reg 22), CON5 [3:0] = 4 and [5:4] = 3 (VDDIOM and VDDIOW, the 0x74 value), and a reg 17 field. Writes to CON1, CON2 and CON0 bit 7 were not found through that helper (they may be whole-register writes, not decoded). So the I/O supplies and the keep register are ordered after the switch, not inside it: no evidence that the DC-DC needs them first, and no evidence that it does not. v30 ran them all together on the BlackBox and booted. The candidate leaves them out as instructed; if it misbehaves, that is the first thing to retest (separately).

**Reverse switch.** UltraRig also has a DC-DC to LDO path (bit 2 on, bit 3 off at 0x105C2 and 0x105DC); its caller was not decoded. Not used by the candidate.

**Hardware revision.** Not established. The unit identifies as BlackBox_1006 (our package identity); the stock images carry BlackBox_020 / 021; no board revision or part marking is readable from software, and no schematic is in the files. The stock BlackBox firmware, v30 (on this BlackBox hardware class) and UltraRig all run the DC-DC, which is strong circumstantial evidence the board has the DC-DC parts. It is not confirmation for this unit. **A board photo (the inductor near the chip) or the schematic would close it.**

**Builds differ only in the regulator.** Both images share the same source and flags except `-DOP_DCDC=1`; the build flags in `tools/op.mjs` differ only by `-DOP_DCDC=1` (and the channel name), and `OP_DCDC` guards exactly one block in `firmware/openpocket.c` (grep: one use). A byte comparison of the two binaries is not useful: the block's 112 bytes shift every later call offset (about 168k bytes differ), so the source-level guard is the evidence.

### 9.2 Public AC79 SDK and manufacturer documents (2026-12-03, commit e30b1ee of msr002/fw-AC79_AIoT_SDK)

Sources read: `include_lib/driver/cpu/wl82/asm/p33.h`, `power_interface.h`, `system_reset_reason.h`, `apps/common/system/system_reset_reason.c` (source), `cpu/wl82/liba/cpu.a` (LLVM bitcode: `power_hw.c.o` has `__hw_power_init`, `power_dcdc_ldo_config`, `power_vdc14_dcdc_ldo_set`, `power_set_mode`; this machine's LLVM rejects its debug metadata, so the function bodies were **not** re-decoded here; the sequence in `fm1_sys.h` is from the project's earlier read of that library), the datasheet `AC7911B_Datasheet_V1.4.pdf` and `AC791N硬件设计指南20220212.pdf` (same repository), and the AC79 documentation page 7.42 "VDDIO_SYSVDD_DCDC14 system voltage configuration", 7.24 WDT, 7.28 SYSTEM_RESET_REASON (doc.zh-jieli.com/AC79). Caveat: these describe the AC791N family; the part number of this unit is not known (our chip key reads 0x980F, "WL82"). The datasheet is the AC7911B's.

**What the regulator is.** P3_ANA_CON0 bit 2 is `LDO13_EN`, bit 3 `DCDC13_EN` (p33.h). The documentation says the DC-DC is the **internal 1.4 V DC-DC (VDC14)**: `vdc14_dcdc = TRUE` "turns on the internal DC-DC 1.4 V, which powers the Wi-Fi and Bluetooth hardware; generally it should be on (otherwise Wi-Fi initialisation can draw a sudden large current and hang the system)"; with it FALSE the internal LDO-1.4 V is used; and **`vdc14_lev` "is valid only when `vdc14_dcdc` = TRUE"**. SDK defaults: VDC14 1.40 V (level 3), SYSVDD 1.26 V (level 11). These are exactly the boot-loader levels this unit shows, so the boot loader leaves the SDK default levels but the **LDO** (ANA_CON0 0x77), while the SDK's default board configuration is DC-DC. The "1.3 V supply" wording in earlier notes (v30, AUDIO-SDK.md, fm1_sys.h) follows the register names `LDO13`/`DCDC13`; the documents call the rail VDC14.
- Consequence to test, not a finding: if VDC14's level field only acts in DC-DC mode, then in our LDO runs the VDC14 3 to 7 write may not have changed the rail, and the 384 MHz improvement may have come from SYSVDD alone (or from the VDC14 rail anyway). A SYSVDD-only build (`OP_VRAISE_VDC14 3`) separates the two. The PMU ADC can read the real VDC14 and SYSVDD rails (ANA_CON4 `ADC_CHANNEL_SEL_VDC14/SYSVDD`, p33.h), which would replace register readbacks by measurements; not built yet.

**Datasheet (AC7911B V1.4) and hardware guide.** DCVDD14: min 1.2, typ 1.4, **max 1.55 V**, "LDO mode: 70 mA loading, DC-DC mode: 120 mA loading". The on-chip DC-DC needs an **external 10 uH wound power inductor (rated above 500 mA) on the SW pin, VBAT as its input with two filter capacitors, the output returning to DCVDD14** (feedback); the same 1.4 V feeds WFVDD14 through a 0 ohm resistor R13. Two things follow: (1) in LDO mode the rail is specified for little more than half the current; at 384 and 396 MHz with both cores the core current is unknown, so a droop in LDO mode is a plausible, unproven, cause of silent stalls that do not follow DSP load. (2) The stock and SDK level 7 is 1.60 V, above the 1.55 V datasheet maximum; levels are not to go beyond 7 and 15 (your instruction), and the stock firmware itself runs at 7.

**CON7 0xA5 and CON8 0x96 decoded (p33.h field names, `BTDCDC_*`).** CON7 0xA5 = 1010 0101: BIAS_HD_SEL [1:0] = 1 (2 uA), DUTY_SEL [3:2] = 1, OSC_SEL = 2 (enum "1030MHz": the header names eight steps 0537...2360 but its macro writes a 2-bit field [5:4]; value 2 either way), bit 7 set (no field in the header). CON8 0x96 = 1001 0110: V2I_RES [7:6] = 2, ISEN_HD [5:4] = 1, COMP_HD [3:2] = 1, ZERO_EN bit 1 = 1, RAMP_EN bit 0 = 0. (The header's `BTDCDC_ZERO_EN` and `RAMP_EN` macros ignore their argument and always write 1: a header defect, irrelevant to the raw writes the stock firmware makes.) The block is named for the Bluetooth DC-DC: it is the same converter. These are tuning values for the converter, taken verbatim from stock and UltraRig; nothing in the headers says they have to be written before enabling it or after.

**Omitted v30 writes, with their field meaning (p33.h).**
| write | field meaning | related to the DC-DC? |
|---|---|---|
| CON1 = 0x20 (boot value 0x60) | bit 5 MAIN_VDD_LOAD_EN set; bit 6 SYSVDD_RES_SHORT_EN cleared; bit 4 WEAK_LOAD_EN, bit 3 WLDO06_EN, bit 7 SYSVDD_BYPASS_EN clear | no (SYSVDD and a load); semantics not documented. It changes the core supply path, so it is a separate stability candidate, not part of the regulator test |
| CON2 bit 6 | VDDOK_DIS (VDD-OK detector disabled) | no |
| CON0 bit 7 | RC_250k_EN (an oscillator) | no |
| CON5 0x74 (boot 0x47) | VDDIOM 3.5 V to 3.2 V, VDDIOW 2.1 V to 3.2 V, drive field 1 to 1 | no (I/O supplies) |
| ANA_KEEP, WLDO12_AUTO | keep register; Wi-Fi 1.2 V regulator | no |
No header or document names any of them as a prerequisite of the DC-DC. In UltraRig they are written by a later function than the switch.

**Reset source (documented semantics).** `system_reset_reason.c` reads `JL_SYSTEM->RST_SRC` (our 0x100C0; bit 5 soft, bit 6 port wake-up), `P3_RST_SRC` (0x12), `R3_WKUP_SRC`, `P3_WKUP_PND` and `P3_PMU_CON1`, decodes with the priority alarm wake, port wake, soft (RST_SRC bit 5 or P3_RST_SRC bit 6), then the individual P3_RST_SRC bits (bit 0 power-on, 1 VDDIO low, 2 WDT, 3 VCM, 4 long press, 5 1.2 V; several can be set, the code keeps the last), and then **clears the latched power-on flag: `p33_or_1byte(P3_PMU_CON1, BIT(6))` ("clear the power-on mark")**. Our firmware reads P3_RST_SRC but never writes P3_PMU_CON1 bit 6, which matches what we measured (0x04 staying across later warm boots, 0x01 only after power loss). So the documented way to make each boot's reason fresh is that write, once, after reading. Not yet tested on this unit; it is a PMU bookkeeping write, not a supply write, and needs your approval in a research image. The documented WDT: 7.24 says a watchdog overflow goes through the exception function unless `wdt_reset_enable` is set; our `fm1_wdt_arm` clears `WDT_EXPT_EN`, so a hang resets with no record. Enabling the exception path in a research image (reset kept as the end of the handler) would record where the stalled core was; the protections stay. Also not done.

**Board (what is and is not known).** FCC ID 2ARCP-BLACKBOX (Sinco Intelligent Technology, "Guitar Pedal"; two grants, 2024-07-11 and 2025-02-17) lists internal-photo PDFs and a schematic exhibit. The schematic row is metadata only (confidential). The two internal-photo exhibit pages answer 403 to automated clients, so I have **not** seen them; I did not retry or try mirrors. Verified board evidence: none. A photo's resolution may in any case not show which pad is the inductor. What the stock firmware does is the stronger evidence: BlackBox_020/021 execute the DC-DC switch, as does UltraRig on a BlackBox, and the datasheet says the DC-DC needs the external inductor, so a board running stock firmware without the inductor would not work. That is an inference, not a verification of this unit.

### 9.3 FCC internal photographs (user-supplied screenshot, 2026-12-03) and voltage limits

Source: the fccid.io "Internal Photos" exhibit of 2ARCP-BLACKBOX (2024-07-11), saved by the user as `~/Downloads/full-screen-grab/fccid.io-page-2026-12-03T16-23-52-828Z.png` (the site refuses automated clients; Chrome was not connected; mirrors 403). Observed (low resolution): board silk "PD40 V04 M-VAVE", two jacks, USB-C, encoder, 240x240 LCD, LiPo. Beside the photographed JieLi-logo QFN (marking not legible; about 17-19 pins a side, so consistent with a 76-pin QFN but not identified) there is a shielded SMD power inductor marked "100", 10 uH by the usual three-digit code, which is the value the hardware guide specifies for the on-chip DC-DC, and a SOT-23 part. **Consistent with the reference DC-DC circuit; not traced (no schematic, the SW pin connection is not visible); this is the FCC unit's board, not proven identical to ours.**

Voltage limits: all eight AC791N datasheets in the SDK repository (AC7911B, 12A, 13A0, 13A6, 13B8, 15A, 15B6A, 16A) give the same PMU output limits: DCVDD14 1.2 / 1.4 / **1.55 V max**, DVDD 0.87 / 1.2 / **1.32 V max**; the AC7911B absolute maximum for WFVDD14 (fed from the same 1.4 V rail) is 1.55 V. Register levels: VDC14 level 7 = 1.60 V nominal, SYSVDD level 15 = 1.38 V nominal, so the runs at VDC14 7 / SYSVDD 15 (v384, v396, qv384) were above those limits by about 50 mV and 60 mV nominal (if SYSVDD is the datasheet's DVDD, not confirmed; the register-to-voltage map is nominal and whether the VDC14 level acts in LDO mode is open). The stock firmware itself sets 7 and 15 (AUDIO-SDK.md). Decision (user, 2026-12-03): no more maximum-level qualification until the limits for the fitted variant are settled; verified baseline restored (regdump372, VDC14 3 / SYSVDD 11).

### 9.4 Diagnostic images (built in the clean worktree ../openpocket-diag, nothing flashed)
All at 372 MHz, boot-loader supplies, v106 + OP_C1DIAG + OP_REGDUMP. The two diagnostics are separate flags.
- `rstclr` (OP_RSTCLR): keeps P3_RST_SRC, P3_PMU_CON1 and JL_SYSTEM RST_SRC as read at boot for 4 boots (.noinit), then clears with P3_PMU_CON1 |= BIT(6) as the SDK does, then re-reads. `rsttest` adds OP_RSTTEST: per power-up, boot 1 does a CPU soft reset after 20 s, boot 2 stalls CPU0 with interrupts off until the 8 s watchdog, boot 3+ nothing, so one run shows power-on, soft and watchdog as read before and after the clear.
- `wdtexc` (OP_WDTEXC): WDT_EXPT_EN = 1; fm1_fault_c calls op_wx_capture (plain stores only, no screen, no waits) which records: core number, vec, reti/rete/retx/rets, sp/usp/ssp/psr/icfg, EMU_MSG of both cores, DBG_MSG, 4 ETM PCs, CPU1 mailbox request/complete/rejected/misread/jobs/ready/fn/arg, a_blocks, loops, stage, load, uptime, clock registers, supplies and reset source, r0..r15, boot counter; then a CPU reset at once. `wdttest` adds one deliberate CPU0 stall 20 s after power-up; `wdtback` (OP_WDTTEST 2) makes the handler stall forever instead of resetting, to see whether the hardware watchdog still resets the chip. Not captured: CPU1's PC (no known register), ETM trace beyond the 4 PC registers. The record is read through 5 PINGs (page figure first).
- A real fault in these images no longer draws the crash screen; the next boot's LAST START FAILED screen and the boot guard still apply.
- Still to do: a reader for the page-wise records (tools/research/iolat), then test in the order rstclr, rsttest, wdttest, wdtback, each flashed only after approval.
