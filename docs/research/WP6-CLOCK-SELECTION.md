# WP6: safe regulator operation, per-unit clock qualification, persistent selection, automatic fallback

Branch `wp6-clock-selection`, off main 9768e56. **Closed 2026-12-08: mechanism verified on hardware (H1-H5), clock qualification (H6) and the WP4 compatibility test (H7) deferred, `OP_CLKSEL` disabled by default, nothing pushed or merged.** The feature is entirely behind `OP_CLKSEL` (default 0); the flag-off build is byte-identical to main (`openpocket.bin` 27ac21d2401fb49e). Status against the original objectives: section 8; integration recommendation: section 9.

Built on the existing work and not repeated: `docs/research/io-latency/CLOCK-QUALIFICATION.md` (on `research/io-latency`, sections 1-9), `clock-stability.md` (UltraRig clock ladder and supply sequence, decoded), the regulator and datasheet findings (section 9.2/9.3 of that document), the screening results of 2026-12-03 (360 / 372 / 384 / 396 MHz, boot-loader and raised supplies), the existing images and harness (`screen.mjs`, `regdump.mjs`, `soak.sh`, `coldstart.sh`, E3, c2ping), `fm1_clock_set_mult` (research branch, reused as it is), the existing boot guard, CPU1 retirement and reset-mode watchdog.

## 1. What the existing evidence settles

| Question | Answer | Source |
|---|---|---|
| What clock does main run? | **The boot loader's: 360 MHz.** Main never sets the clock (`fm1_clock_stock` has no caller; the multiplier code, `fm1_clock_set_mult`, exists only on the research branch). WP2, WP4 and WP5 hardware figures are all at 360 MHz. | `firmware/openpocket.c`, `WP2-FINDINGS.md` |
| What clock does the pedal run now? | **372 MHz.** The restored baseline (BlackBox_1006, "C1BASE") is a research image built with `OP_CPU_MULT=279`: PLL1 field 277 in the backup's `regdump-before.txt`, supplies unchanged (VDC14 3, SYSVDD 11, LDO). Anything flashed from main runs at 360. | `evidence/wp1-hw-ab/backup/regdump-before.txt` |
| Which steps pass on this unit with the boot loader's supplies? | 360 and 372: 5/5 cold starts and two 10-minute soaks each, 0 late blocks. 372 also: 60-minute soak (1,240,337 jobs, 0 faults), three cold starts, 9-minute Poly Octaves soak. 384 on the boot loader's supplies **fails** (silent stall at 173 s and 53 s). 396 on them fails within seconds (CPU exception). | `CLOCK-QUALIFICATION.md` s8, K3, K5 |
| Does DSP time follow the clock? | Yes: load x clock is constant (26,640 / 26,784 / 26,880), so 372 MHz is a 3.3 % gain over 360, 396 would be 10 %. | s8 |
| What made 384 / 396 pass at all? | VDC14 level 7 and SYSVDD level 15, which are **above** the datasheet limits (below). Even then 396 stalled at 513 s. | s8, s9.3 |

Voltage limits (datasheets of all eight AC791N variants in the public SDK repository; the variant fitted to this unit is not known): DCVDD14 1.20 / 1.40 / **1.55 V max**, DVDD 0.87 / 1.20 / **1.32 V max**. Register levels, nominal: VDC14 level 3 = 1.40 V, level 7 = 1.60 V; SYSVDD level 11 = 1.26 V, level 15 = 1.38 V. So the boot loader's levels (3, 11) are within the limits; level 7 / 15 are not (by about 50 mV and 60 mV nominal), although stock firmware writes them. The owner's rule stands: no raised-voltage run, no 384 / 396 qualification on raised levels.

## 2. Decisions

**D1 Regulator: stay on the boot loader's configuration (LDO, VDC14 level 3, SYSVDD level 11), write nothing.** Production and every WP6 image make no regulator, DC-DC, VDC14, SYSVDD, CON5/7/8 or ANA_KEEP write. Reasons: the candidate step (372) already passes on that configuration; every step that needed more supply needed levels above the datasheet limits; the DC-DC mode is unverified on this board (inductor seen only in the FCC unit's photograph) and its images (`dcdc`, `regdumpdcdc360`, `regdumpldo360`, `regdumpv384/396`) all raise the levels to 7 / 15, so **they are not to be flashed**. The datasheet's 70 mA (LDO) versus 120 mA (DC-DC) rating remains the only argument for a DC-DC test, and it matters only above 372 MHz, which is not a requirement. A DC-DC mode at the default levels would be a separate decision with its own approval; it is not part of WP6.

**D2 Clock ladder: two steps, 360 MHz (stock, the floor) and 372 MHz (the one candidate).** 384 MHz is excluded (fails on the verified supplies); 396 MHz is not required and not pursued. No step is applied unless the supplies are exactly the verified ones (D4).

**D3 Qualification is per unit and per build; it is performed by the existing host harness, not by the pedal.** A step is qualified on a unit when the production-configuration build, at that clock, shows: 5 true power-on starts; 10 minutes each of Gig (~20 %), Ziggy (~57 %), Poly Octaves (~72 %) and the USB reamp (the `CLOCK-QUALIFICATION.md` s4 matrix); one 60-minute soak (the precedent WP1 accepted); 0 late blocks, 0 CPU1 retirements, 0 stalls or resets, all with `tools/research/iolat/screen.mjs`, `tools/research/wp4/soak.sh` and `coldstart.sh` as they are. Existing evidence for 372 is from the research images (C1BASE and the regdump series), not from a production-configuration build: it is evidence that the step is plausible, and it is not the qualification of a release. The WP4 concurrent build (flag off in production) is the electrical worst case (both cores busy); if WP4 is ever enabled, the committed clock is re-qualified with it on (one extra 10-minute Poly Octaves run on 1018-class firmware at 372 is part of the sequence below as a stress check, not as a production gate).

**D4 Supply precondition.** A candidate clock is applied only if, read at boot: VDC14 = 3, SYSVDD = 11, ANA_CON0 bit 3 (DC-DC) clear, and the clock registers are stock. The always-on P33 keeps supplies across a warm reset, so after a research image raised them the check refuses the candidate and the unit runs stock. Nothing is written.

**D5 Persistent selection: one append-only log in the flash sector 0xEF000** (changed from 0xEC000 after the first hardware step, see section 7) (`firmware/px_clksel.h`). 8-byte entries (a word and its complement) in the first 0xF00 bytes; 0xF00-0xFFF stay erased (the update loader reads that area). Entries: SELECT m, ATTEMPT, OK, HOLD, BAD m, STRIKE n. Writes happen only at the stock clock. The sector is outside the application area (a firmware update does not touch it), outside the preset store (0xF0000) and the scene extension (0xE8000-0xEC000), blank on this unit (4096 of 4096 bytes 0xFF, read with `clocksel.mjs peek`), and not covered by `FL_RANGE_OK` today: the integration widens it by exactly this sector. A full log (480 entries, 240 candidate boots) is compacted at boot to SELECT plus STRIKE.

**D6 Automatic fallback.**
- Boot at a candidate: write ATTEMPT at the stock clock, read it back, then set the clock. A failed write or read-back means the stock clock.
- OK is written once the candidate has run 20 s with audio and interrupts on and no fault.
- An unfinished ATTEMPT (crash, stall, power cut before OK): the next start runs the stock clock once (HOLD) and counts a strike; the next start tries the candidate again; a second unfinished ATTEMPT writes BAD (stock until the next SELECT). One accidental power-off in the first 20 s therefore costs one boot at 360 and nothing more.
- A start that had reached OK and ends in a warm reset (an exception, a watchdog reset): detected from a `.noinit` alive mark set when OK is written (RAM does not survive a power-off, nor the updater's reboot); BAD at once.
- Unchanged and still in force: reset-mode watchdog (8 s; the interrupt-mode capture was rejected in WP2 because it never resets), the boot guard (two failed starts enter the recovery loader), CPU1 retirement and single-core fallback, safe mode, `make rescue`, the stock-clock restore if the PLL registers do not read back (`fm1_clock_set_mult` returns -1).
- Host-tested (`tests/test_clksel.c`): 1,000 healthy boots including compaction; early failure, hold, recovery; two failures give BAD and stock for 50 further boots; late failure; refused supplies write nothing; a power cut at every byte of every write for six histories never runs a candidate on a torn mark; 20,000 random histories against a reference model. Not covered by the host test: a power cut between the erase and the writes of a compaction (the log is then empty: stock, the safe direction; a lost STRIKE is forgotten) and the hardware timing of the writes.

**D7 Selection is made by the owner, never by the pedal.** SELECT is written only by a deliberate host command (a small tool using the existing flash-write path; the choice of command is the owner's, section 4). The pedal never promotes itself from stock to 372. Commit therefore follows the host qualification of D3, and the log's ATTEMPT / OK / strike machinery is the *runtime* safety net around a selection that the harness has already passed.

**D8 WP4 compatibility.** No WP4 file is touched. The clock code runs before the second core starts and before audio, so the engine, CPU1 job mailbox and `PX_WP4_ERB` paths see only a different clock; WP4's timing claims at 360 MHz scale by 360/372 (it is a clock change). Flash writes of the log use the same path as preset saves (`st_audio_hold`, ~15 ms mute at 20 s after boot when a candidate is running; this one-off gap per power-on is a cost the owner may refuse, section 4). WP4's open items (60-minute soak, cold starts 2+3, parameter extremes, bypass and transitions, listening, helper recovery) stay attached to WP8.

## 3. What would be implemented (all behind `OP_CLKSEL`, default 0, flag-off builds byte-identical to main)
1. `fm1_clock_set_mult` and `fm1_clock_set_mult_ram` ported unchanged from the research branch (`firmware/bsp/chip/fm1_clock.h`).
2. Boot hook at the start of `app_main`: read the log with `fl_read_ram` (no plain window needed), decide, write the mark with `fl_prog_ram`, set the clock, set the alive mark after OK.
3. `FL_RANGE_OK` widened by 0xEF000-0xF0000.
4. The report: the clock multiplier, log state (selection, strikes, last decision) in the existing PING fields or E7 words, so c2ping / the harness can read them.
5. `tools/research/wp6/clocksel.mjs`: `status`, `select 372`, `clear` (host side), reading and writing only that sector.
6. Fault-injection builds (`OP_CLKSEL_FAULT=early|late`: a CPU0 stall 10 s or 40 s after boot, only while a candidate clock runs) for the fallback tests. Software fault, no electrical risk.

## 4. Decisions needed from the owner before any build or flash
a. Approve the design D1-D8, in particular D1 (no DC-DC, no voltage writes ever for this feature) and D7 (selection by explicit host command, none by the pedal).
b. Accept the ~15 ms mute 20 s after each power-on at the candidate clock (the OK write), or ask for it to be taken only at the next preset save or deferred (a longer window in which a crash is classed "early").
c. Choose the host command for SELECT: a research-only tool over the existing raw flash path (proposed), or an editor / settings-menu item later.
d. Approve the test sequence below.

## 5. Minimum hardware test sequence (needs approval; no flashing happens until then)
Preconditions: pedal on the restored 1006; presets and settings backed up (existing, hash 8f67af111f9c6dad); no regulator, voltage or recovery image among them; no DC-DC / raised-supply image; stop at the first failure and restore 1006.

| Step | Image (new, from this branch) | Action | Pass |
|---|---|---|---|
| H1 | `clksel` (OP_CLKSEL=1, real selection path) | flash; read clock and log (expect 360, empty log); `clocksel select 372`; warm reboot; read; wait 30 s; read | candidate clock 372 read back, log ATTEMPT then OK, supplies 3 / 11 unchanged, 0 late blocks |
| H2 | same | **owner**: 3 power-offs and ons; read each | 372 each time, one ATTEMPT+OK per boot |
| H3 | same | **owner**: switch off 5 s after power-on, switch on; read; reboot | first start after: stock, HOLD logged; next start 372 with OK; no BAD |
| H4 | `clksel-early` (stall 10 s after boot at the candidate clock) | flash; select 372; let it run | watchdog reset, then stock (HOLD), then a second attempt, a second reset, then BAD; stock thereafter, also after a power cycle (owner, 3 times) |
| H5 | `clksel-late` (stall 40 s after boot) | flash; select 372 | candidate, OK, reset, then BAD at once; stock thereafter |
| H6 | `clksel` | reselect 372 after H4/H5 clean-up (`clear`); then the D3 matrix: 5 cold starts, 10 min each Gig / Ziggy / Poly Octaves / reamp, one 60-minute soak, with the existing harness | 0 late, 0 retirements, 0 resets; this is the qualification of 372 on this unit with the production build |
| H7 | optional stress: 1018-class (WP4 flag on) + OP_CLKSEL at 372 | 10 min Poly Octaves | 0 late, helper recovery not required; informs a later WP4 decision only |
| H8 | restore production 1006; compare 52 presets and the state hash | | identical to the backup |

Flashes: 4 to 5 images (H1, H4, H5, optional H7, restore). Owner physical actions: H2, H3, H4 (three cold starts), H6 (cold starts). Roughly 3 hours with the 60-minute soak, plus the owner's switch-offs. Everything stays at 360 MHz or 372 MHz, on the verified supplies.

## 6. Open items (not decided here)
- Which supply variant of the AC791N this unit is (the datasheet limit is a family value); the DC-DC mode at default levels remains untested and unneeded.
- Whether 20 s is the right OK window and whether a late reset from unrelated software should demote the clock (the design chooses safety: it does, until the next SELECT).
- WP4 and WP8 items as above.

## 7. Hardware results (unit with BlackBox_1006 baseline; owner approved design and sequence 2026-12-07; run 2026-12-07/08)

Rules kept: boot-loader supplies only (VDC14 3, SYSVDD 11, LDO read at every step), no regulator or voltage write, no recovery or raised-supply image, nothing pushed. Images: `clksel` 1041 (first run), 1044 (fixes), 1047 (log sector moved), `clkearly` 1048, `clklate` 1049.

### 7.1 Findings from the first hardware step (they changed the build, not the design)
1. **The sector 0xEC000 was not blank.** `status` on 1041 read a log of 0 records but `full 1`, six times the same: the scan found no erased entry. A read-only `peek` command (added in 1044, reads 0xE5000-0xF0000, never writes) showed stock cabinet records there: header `CAB`, `WANGS212_ECM` at 0xEC000, `VOX_AC30` at 0xED000, `FRMAN112` at 0xEE000, as the handbook's stock `pd40j` range (0xBF000-0xFF000) says. OpenPocket does not read them, but they are the unit's stock leftovers, so nothing was erased. The log moved to **0xEF000**, which is fully blank and used by nothing (preset store starts at 0xF0000; the update loader's record scan sees only the erased 0xF00-0xFFF tail). The host tests could not catch this: they start from a blank sector.
2. **The runtime flash read was not interrupt-masked** (`fl_read_ram` switches the SFC off; `ota_fread` reads in 256-byte windows with interrupts off). Boot reads are unaffected (interrupts off); run-time reads (status, select, OK mark) now use the same windows. The erase command now uses `fl_erase4k` (masked), not the bare RAM function.
3. **The alive mark matched stale RAM.** On the first boot after the flash, `late` read 1: the updater's staging left the magic constant (it is a literal in the image) where `.noinit` lives. The mark now carries a check word that must match the multiplier. Reads 0 since (1044, 1047).
4. `select` now refuses to write into a sector that is not blank or full (error, nothing written).
5. **A firmware update on a qualified unit costs its selection.** After OK was written at 372 (1047 running), flashing 1048 with the normal updater ended in a warm reset that kept `.noinit`: the next start read it as a late reset and wrote BAD at once (log 12 records, selection 0, stock 360). This is the safe direction and it proves the late-reset path on the real chip, but in production a firmware update would clear a unit's 372. Fix, not built: clear the alive mark in the update path before its `fm1_reboot` (`px_usb.h`, `usb.ota_req`), which helps from the first version that has it. Decision for the owner (open item 4 below).

### 7.2 Results, H1-H5 (all as designed; flag-off build still byte-identical to main, openpocket.bin 27ac21d2401fb49e)
| Step | Result |
|---|---|
| H1 `clksel` 1047 | Before select: 360 MHz (PLL1 field 268), log empty and blank, VDC14 3, SYSVDD 11, second core on. `select 372` (record SELECT 279). After a power cycle: PLL1 field 277 (372 MHz), ATTEMPT written; after 20 s OK written; supplies unchanged; `op.mjs dsp` 20 s each: Gig 21 % / Ziggy 57 % / Poly Octaves 69 %, **0 late, 0 clip, 2 cores, no bypass**. |
| H2 | Three power cycles: 372 MHz each time, one ATTEMPT and one OK per boot (log 7 records), 0 late, strikes 0. |
| H3 | Power off about 5 s after power-on (before OK): next start stock 360, HOLD written, strikes 1, no BAD; the start after that 372 with ATTEMPT, OK, strikes 0. |
| H4 `clkearly` 1048 | Select 372, power cycle: ATTEMPT at 372, CPU0 stalls at 10 s, watchdog reset about 8 s later, start at stock with HOLD (strikes 1); power cycle: second ATTEMPT, stall, reset, **BAD** (selection cleared), stock. Three further power cycles: stock, no new record (17 records). |
| H5 `clklate` 1049 | Select 372, power cycle: ATTEMPT, **OK at 20 s**, stall at 40 s, watchdog reset, the next start writes **BAD at once** (decision LATE), stock. |

### 7.3 Deferred, not passed (owner decision 2026-12-08)
**H6** (reselect, five cold starts, 10-minute soaks on Gig, Ziggy, Poly Octaves, one 60-minute soak) and **H7** (WP4 flag plus `OP_CLKSEL` at 372, 10 minutes on Poly Octaves) were **not run**. They are recorded as deferred to WP8, conditional on the feature being selected for production activation. The only load figures taken with the production-like image are the 20-second readings in H1 (0 late) and the `xrun` 0 reads after the H2/H3 starts; they are not a qualification.

### 7.4 H8, restore of BlackBox_1006 (run 2026-12-08, after the log sector was cleared)
Before the restore, on 1047: the log's last 0x100 bytes (0xEFF00-0xEFFFF, where the update loader looks for records) were read erased, then `clear` erased the log sector (4096 of 4096 bytes 0xFF afterwards). Then `BlackBox_1006` from the wp1 backup (package sha256 matches its manifest) was flashed.
| Check | Result |
|---|---|
| Identity, second core | BlackBox_1006 v106 C1BASE, second core ON, load 20-21 %, xrun 0 |
| 52 presets | **byte-identical** to `presets-before.json` (all 52 slots read back and compared), `presetsSha256` 8f67af111f9c6dad as before |
| Global settings, slot, USB audio | tuner 440, HPF 80, EQ 0 x5, limiter 0, tuner lights 1, lights on; current slot 26; USB audio on, reamp off (the same as the backup where the backup records them) |
| Clock and regulator registers | identical to `regdump-before.txt` in every register: SYS_CLK_CON 0x6, CLK_MUX 0x1C1, HSB/LSB_DIV 0x10200, PLL1_CON0 0x0940022B, PLL1_CON1 0x07503115 (field 277: mult 279, 372 MHz), PLL0_CON0 0x45400203, FLASH_DIV 1, C1_CON 0x01000000; P33 ANA_CON0..9 0x77 0x60 0x18 0x00 0x00 0x47 0x0B 0x00 0x00 0x1B (bit 3 of ANA_CON0 clear: DC-DC off, LDO); VDC14 level 3 and SYSVDD level 11, at boot and now. The only difference is the reset-source byte (0x04 now, 0x01 in the backup): it records the updater's chip reset, not a power-on; the pedal ran normally. This is a register read of the research image's report; the 372 MHz figure is the multiplier field, as in the backup. |
| Persisted clock-selection state | The log sector 0xEF000 is blank (nothing left). 1006 contains no selection code and never reads it. It lies outside the application area (0x4000-0xA3000) that the update loader rewrites, and the loader's record scan (0xA3000-0xFF000, 4 KiB boundary minus 256) sees only 0xEFF00-0xEFFFF, which stays erased by design and was read erased on the unit with a populated log. So the log can neither be erased by an update nor be taken for an update record. What does persist across an update is a populated log: a later `OP_CLKSEL` build would find it, which is why a late warm reset after an update demotes the clock to stock (7.1 item 5). |
Evidence files (state, presets and register dump after the restore) are kept in the owner's private evidence archive, not in this repository.

## 8. Status against the original WP6 objectives
| Objective | Status | What is and is not shown |
|---|---|---|
| **Safe regulator operation** | **No regulator management was built, and none is claimed.** | Design D1: the feature never writes a voltage, a regulator or a DC-DC mode. On hardware, VDC14 3, SYSVDD 11 and the LDO (ANA_CON0 bit 3 clear) were read at every start of every image and never changed; the clock candidate is refused unless they read so (the refusal branch is host-tested only, not exercised on the unit). DC-DC mode (K4) stays deferred and untested; raised-supply images were not flashed (levels 7/15 are above the DCVDD14 1.55 V and DVDD 1.32 V limits). Nothing about regulator configurations other than the boot loader's is qualified. |
| **Per-unit clock qualification** | **Mechanism only; 372 MHz not qualified on the current firmware.** | The ladder is 360 (stock floor) and one candidate, 372, both on boot-loader supplies. 360 is what main runs (WP2/WP4/WP5 evidence). 372 has the earlier research evidence on the 1006 baseline (K3: 5 cold starts, two 10-minute soaks, 0 late) but **not** the D3 matrix on the production-like build: H6 is deferred. Seen with the selection image at 372: 20-second readings on Gig, Ziggy and Poly Octaves with 0 late, and four starts at 372 with OK each time (H1, two in H2, the recovery start in H3; `xrun` 0 at the 30-second reads). 384 MHz, 396 MHz and any raised-supply setting are not qualified here, and no claim is made for them. |
| **Persistent selection** | **Works on hardware.** | An append-only log in the blank sector 0xEF000 (SELECT, ATTEMPT, OK, HOLD, BAD, `clear`) survived power cycles, an early power-off and watchdog resets, and a firmware update (the selection itself; the clock was then demoted, see below). Shown by `status` and `peek` reads of the sector. Host-tested only, not on hardware: log compaction when full, flash write errors (E1-E4), the supply-refusal path, a power cut at every byte (the real unit saw one cut, in H3). |
| **Automatic fallback** | **Works for the faults that were injected.** | Software stalls of CPU0 at the candidate clock: 10 s after boot (before OK) gave watchdog reset, HOLD at stock, a second attempt, a second reset, BAD, stock after three power cycles (H4); 40 s after boot (after OK) gave watchdog reset and BAD at once (H5); a power-off before OK gave HOLD and no BAD (H3); a normal firmware update after OK gave BAD at once (7.1). Not shown: a failure caused by the clock itself (none occurred at 372), the interplay with the boot guard and safe mode (unchanged code, not exercised), CPU1 retirement at 372 under the selection. |

## 9. Local integration recommendation (nothing pushed, nothing merged)
1. **Keep `OP_CLKSEL` disabled by default.** Production builds stay at the boot loader's 360 MHz and are byte-identical to main without the flag. Do not activate the feature for production on this evidence.
2. **Preserve the implementation and evidence for integration review.** Commits on `wp6-clock-selection` (not merged): the design and log logic (6f946e8, with `tests/test_clksel.c`), the integration behind the flag (0dc0386), the host tool `tools/research/wp6/clocksel.mjs` (`status`, `select`, `clear`, `peek`), the fixes found on hardware (201c634: masked runtime reads, alive check word, no select into a non-blank sector, `peek`), the sector move to 0xEF000 (d4c9a73), and this document. The images 1047/1048/1049 are local and untracked (`docs/firmware/clk*`); they rebuild from the tree with the commands in `tools/op.mjs`.
3. **Updater behaviour accepted as is.** A firmware update after a qualified clock reverts the unit to 360 MHz (BAD written at the first start; the selection must be made again). `px_usb.h` was not modified for this and is not to be changed unless the owner decides otherwise.
4. **If the feature is ever selected for production**, WP8 holds the conditions: H6 (the D3 matrix on the production build, including the 60-minute soak), H7 (the WP4 flag together with `OP_CLKSEL` at 372), the OK-mark mute (15 ms, accepted), and a hardware test of log compaction. Until then 372 stays a research clock on this unit.
5. **Not part of WP6 and not started:** WP7, regulator or DC-DC work, any higher clock, any new research task.
