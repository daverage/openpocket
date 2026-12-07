# WP8: combined core qualification and freeze (plan, candidates and hardware approval request)

Branch `wp8-combined` (local; off `main` 9768e56; nothing pushed, `main` untouched). **Status: prepared. Nothing in this document has been flashed. Every flash needs the owner's approval (section 9).**
Scope fixed by the owner: select, qualify and freeze one production core; no WP9, no change to effect algorithms, no reverse engineering, no new work packages, no new hardware optimisation, existing safe voltage and regulator settings only (the boot loader's: LDO, VDC14 level 3, SYSVDD level 11, nothing written), overclocking is never a requirement.

## 1. Decisions carried in

* **WP7 accepted as complete for integration, `OP_IOQ=64` default off.** The physical analogue round-trip latency is **outstanding**: the 2.90 ms saving (128 frames at 44,117.6 Hz) is derived from the verified buffering architecture (2 services of 64 against 2 of 128: E3 period 1451 against 2902 us, 0 late), **not measured** (the NUX interface returned two bit-identical input channels, so no reference existed; WP7 doc 8b).
* **Preferred production candidate: configuration 3** (360 MHz, 64-frame services, concurrent ERB on). Configuration 4 (372 MHz) is qualified individually and is never a requirement.
* **No tests from other configurations count as qualification of the final build.** Earlier results (1007, 1018, 1034, 1035, the WP6 research images) are used as predictions and as comparators only.

## 2. Integration record (local, gates met)

| Step | Result |
|---|---|
| WP7 merged onto `main` (9562d40) | clean merge; diff reviewed (`px_audio.h`, `openpocket.c`, `px_e3.h`, `op.mjs`, tests); research images 1034/1035 and the private evidence path left out of the tree (the WP4 merge-prep rule) |
| WP6 merged on top (b8fdee5) | `OP_CLKSEL` default 0; needed to build configuration 4. **`tools/op.mjs` conflict** (adjacent additions: WP7 `package-ioq` / `package-ioq-wp4`, WP6 `package-env`) resolved by keeping both; no other change |
| WP5 **not merged** | its own record: "no production merge" (research instrumentation: `PX_PHASES`, `OP_DSP_OPT`); it adds nothing the four configurations need. Its `package-env` command is already here through WP6 |
| WP3 not merged | research branch (CPU1 wake experiment `OP_C1W`, closed) |
| **Finding fixed:** `OP_WP4_ERB` could not be built without `OP_E3` (a `#error`, and `wp4_after()` wrote its figures into the E3 record). A production image cannot carry the research record | commit 9ec61ab guards the six telemetry calls with `OP_E3` and asks only for the second core. **No behaviour change, proven:** the plain image and all four E3 images (plain, ERB, ERB+64, ERB+64+clock selection) are byte-identical before and after; the flag-off release build is unchanged |
| Gates | full regression suite passes (Playwright page tests skipped: not installed here); flag-off release `openpocket.bin` **27ac21d2401fb49e**, identical to `main`; rebuild succeeds; builds are deterministic (repeat builds identical) |

`main` is **not** moved: fast-forwarding it to `wp8-combined` (WP7 + WP6 + the guard) is a decision for the owner at the freeze (section 7).

## 3. Candidates

Flags (`node tools/op.mjs package-env OP_CHANNEL=<ch> OP_TEST_VERSION=<v> "OP_DSP_EXTRA='<flags>'"`; ERB = `-DOP_WP4_ERB=1 -DPX_WP4_ERB=1`). P = the production code (no research record); T = the same code with `-DOP_E3=1` (the timing twin: identical behaviour, adds the per-service record). The qualification subject is P; T supplies the service-level figures.

| # | Configuration | P image | T image | Flags (P) |
|---|---|---|---|---|
| 1 | 360 MHz, 128 frames, ERB off | `wp8c1` BlackBox_1050 | `wp8c1t` 1060 | none (plain release code, different identity) |
| 2 | 360 MHz, 128 frames, ERB on | `wp8c2` 1051 | `wp8c2t` 1061 | ERB |
| 3 | **360 MHz, 64 frames, ERB on (preferred)** | `wp8c3` **1052** | `wp8c3t` 1062 | `-DOP_IOQ=64` + ERB |
| 4 | 372 MHz (selected on this unit), 64 frames, ERB on | `wp8c4` 1053 | `wp8c4t` 1063 | `-DOP_IOQ=64` + ERB + `-DOP_CLKSEL=1` (stays 360 until the owner's `select`) |

Research images at the combined configuration (each = candidate 3 or 4 code plus one research flag; never production): `wp8c3k` 1064 (on-chip bit-exact parity of the ERB bank, `OP_WP4_CHECK`), `wp8c3r1` 1065 (CPU1 hangs 12 ms once), `wp8c3r2` 1066 (CPU1 calls a null pointer), `wp8c4f1` 1067 / `wp8c4f2` 1068 (`OP_CLKSEL_FAULT` 1 / 2: a CPU0 stall 10 s / 40 s after boot at the candidate clock). Package SHA-256 prefixes (the full hashes are in each `docs/firmware/wp8c*/manifest.json`, local and untracked, rebuild with the commands above):

| image | pkg sha256 | | image | pkg sha256 |
|---|---|---|---|---|
| 1050 | 89e8da6ca8153455 | | 1060 | a312b0ec15478032 |
| 1051 | f6514c8d6e53a3b9 | | 1061 | 374bc5927e43ee47 |
| 1052 | f423740a7a5f5f00 | | 1062 | 374133fc238d8c16 |
| 1053 | e0ee307028c3fe85 | | 1063 | b505734cbdbc3c2f |
| 1064 | d04a7d3e3c06bfa1 | | 1065 | 52539da085ab2ef8 |
| 1066 | badcb7fed87f20ac | | 1067 / 1068 | ab9fa021e3a0779a / ff1fe076abb80b84 |

**Firmware size and RAM headroom (build output; the flash app area is 0x4000-0xA3000 = 651,264 B):**

| image | `openpocket.bin` | % of app area | RAM used (free) of 98,304 B | pool tail used | RAM-code window free (of 86,016 B) |
|---|---|---|---|---|---|
| 1 plain | 242,180 B | 37.2 % | 56,740 (41,564) | 1,024 | 41,688 |
| 2 ERB | 247,460 | 38.0 % | 56,840 (41,464) | 26,412 (192,236 left) | 36,720 |
| **3 ERB + 64** | **247,516** | 38.0 % | **56,088 (42,216)** | 26,412 | 36,672 |
| 4 + clock selection | 251,412 | 38.6 % | 59,960 (38,344) | 26,412 | 36,368 |
| T twins 1 / 2 / 3 / 4 | 243,872 / 249,696 / 249,760 / 253,364 | | 57,172 / 57,528 / 56,760 / 60,632 | | |

Configuration 3 uses 752 B **less** RAM than 2 (half-size I/O buffers); the worst case for headroom is configuration 4 (38,344 B free). Stack and interrupt-stack headroom at run time are read with `dsp` (`stackFree`, `irqStackFree`) in the matrix.

## 4. Method rules (so that nothing is repeated and nothing is borrowed)

1. **Two-tier images.** Stability, cold starts, soaks, safeguard, listening and the all-presets health read run on **P** (what will ship). Service timing, worst case, jitter and step/storm timing run on **T** (E3). A timing figure is never claimed for P and a health figure never for T.
2. **Staged qualification.** Configuration 3 is qualified in full first. Configurations 1 and 2 are the *comparators and fallbacks*: they get the reduced set (reference timing, reference captures, one safeguard run, one cold start) and are qualified in full **only if selected** (section 7). Configuration 4 starts only after configuration 3 passes at 360.
3. **Single pass per image.** WP7 showed the harness repeats to 0.2 % (A1 against A2); each image gets one run, plus a repeat only where a criterion is within 10 % of its limit.
4. Every state starts from a fresh flash of a hash-verified package, after `state.mjs` (52 presets, hash 8f67af111f9c6dad), and ends with `c2ping` (second core ON, xrun 0). All selects and parameter changes are RAM only. BlackBox_1006 is restored at the end of each session and verified (the WP7 restore list).
5. Stop rules (flash 1006 back at once): any late service, any E3 over-limit, a shed or bypass on a non-stress run, CPU1 retired or faulted outside the recovery tests, silence or a click train, single-service RUN above 92 % of its interval, a lost port, a freeze or a reset not caused by a test.

## 5. Consolidated test matrix

"Origin" traces every outstanding item: WP4 acceptance items 1-8, WP6 H6 / H7 / log compaction / OK-mark mute, WP7 s8b (latency, jitter).

| ID | Area | Test (tool) | Image / config | Pass criterion | Origin |
|---|---|---|---|---|---|
| M1 | Worst-case service execution, service-start jitter | `e3dump` 4 presets (18, 8, 28, 2) x 90 s, stimulus `chords.wav` by USB reamp; table of RUN mean / worst window / max, DEC, GAP | T: 1, 2, 3 | late 0, over 0 (RUN <= interval, GAP <= 1.25 x interval); worst window <= 85 %, single-service max <= 92 % of the interval; CPU1 job = services | WP4 #6/#7, WP7 |
| M2 | Jitter under activity | `e3dump` on preset 18 for 10 min with the editor connected and polling (`--poll 0.1`), the Bluetooth editor connected and a parameter sweep, and USB audio playing: record GAP max, late | T: 3 (and 2 for the comparison) | late 0, GAP over 0; GAP max reported against the quiet run (1007/1034 quiet: +10 / +114..+242 us) | WP7 observation |
| M3 | Heavy presets, parameter extremes, **all octave voicings** | `e3dump --steps tools/research/wp4/steps-extremes.json` (29 steps: every ERB eligibility corner, RANGE sweeps, single-core fall-backs, voices 0/100, LOWEST OCTAVE HQ) + `steps_report.mjs` | T: 3; **K: 3 (parity image)** | late 0, over 0, W_FELL 0 outside recovery; on the parity image **0 mismatches** over all sampled calls (WP4: 6,794 at 128 frames) | WP4 #3 |
| M4 | Preset switching, bypass, effect transitions | the steps file's storms (18/2/8/28, 18/8 wants<->single) and block toggles (pitch block on/off), run together with M3; **whole-pedal bypass and the footswitch are the owner's** (5 presses each during a 60 s run on P) | T: 3; P: 3 | late 0, no click train (`ab_audio` impulse count at the floor), no freeze | WP4 #4 |
| M5 | Direct shed and safety bypass | `shedwatch.mjs` read only on every run; **`--slot 18 --stress`** (every block on, RAM only: deliberately overloads the DSP) on P: 1 and 3 (and 2) | P: 1, 3 (2) | normal runs: shed no, bypass no, on all 52 presets (`dsp`); stress: the stages act as designed and **alike at 128 and 64 frames** (shed first, bypass after 8 over-limit judgements, time to shed within one 128-frame pair of the 128-frame result), second core stays on, reselecting the preset restores it | WP7 (not instrumented) |
| M6 | Health of every preset on the production image | `node tools/op.mjs dsp --seconds 6` (52 presets: load, peak, late, clip, bypass, stack free) | P: 1, 3 | late 0, bypass none, clip as on 1; stack and IRQ-stack free no lower than on 1 | WP4/WP6 |
| M7 | Physical cold starts | `coldstart.sh` x 3 (the owner power-cycles the pedal; the script waits for the MIDI port to vanish and return, then runs the post-boot checks) | P: 3 (x 3); P: 4 (x 5 in M12) | port back, second core ON, `state.mjs` identical, 60 s Poly Octaves 0 late | WP4 #1, WP6 H6 |
| M8 | Sustained stability | the USB reamp loop plays throughout; read with `shedwatch.mjs --slot N --seconds 600` (late blocks, shed, bypass, second core every 0.5 s; no E3 on P): 10 min each Gig (27), Ziggy (28), Poly Octaves (18), plus the reamp-only idle; **one 60 min** Poly Octaves run (`--seconds 3600`). The E3 equivalent (`soak.sh`, preset 18) runs on T in A3 | P: 3 | 0 late, 0 read errors, 0 CPU1 retirements, 0 resets, second core ON throughout | WP4 #2, WP6 D3 |
| M9 | CPU1 failure recovery | flash 1065 (hang 12 ms once: expect one late service, helper fell back, no reset) then 1066 (null-pointer CPU1: handled fault, retirement, no reset); a power cycle after each; after it the pedal runs one core | R1, R2 (config 3 code) | as the WP4 prediction; audio continues single-core; 0 resets; clean state after power cycle | WP4 #8 |
| M10 | USB audio, editor, Bluetooth | M2, plus the reamp used for every audio run; editor read/write round trips (`state.mjs`, preset get/put RAM only) at 10 Hz for 2 min | T/P: 3 | no late, no dropout, no port loss | WP6 / WP7 |
| M11 | Audio parity and listening | `capture.sh` + `ab_audio.py` of presets 28, 2, 18, 8 on 1 (reference, twice for the floor), 2 and 3; **blind A/B wavs of 1 against 3 for the owner's listening** (+ the live preset session on P: 3); on-chip bit-exact check in M3 | P: 1, 2, 3 | null of 3 against 1 no worse than 1 against 1 (about -37 to -40 dBFS); impulse count equal; the owner hears no click, dropout, zipper noise or octave glitch | WP4 #5, WP7 |
| M12 | **Clock selection and fallback (configuration 4 only)** | D3 matrix of WP6 on **P: 4**: `clocksel.mjs select` 372, **5 power-on starts** (ATTEMPT + OK each), 10 min Gig / Ziggy / Poly Octaves / reamp, one 60 min soak; **T: 4** M1 + 10 min Poly Octaves (WP6 H7: ERB + 372); **F1/F2** (1067, 1068): select 372, early stall -> watchdog reset, HOLD at stock, second attempt, BAD, stock after a power cycle; late stall -> OK, reset, BAD at once; **log compaction**: ~475 host `select` commands fill the 480-entry log, then two boots: one stock boot that compacts, then 372 with OK; `clocksel.mjs clear` and a stock restore at the end | P/T/F: 4 | 0 late, 0 CPU1 retirements, 0 stalls; fallback sequences as the WP6 design; compaction leaves one valid SELECT and the strikes; 372 reads PLL1 field 277, VDC14 3, SYSVDD 11; after `clear` the unit boots 360 | WP6 H6/H7/compaction |
| M13 | Firmware size, RAM headroom | section 3 table (build) + `dsp` stack readings in M6 | all | all headroom as the table; no image above 40 % of the app area | WP4 #9 |
| M14 | State preservation | `state.mjs` before/after every flash: 52 presets hash 8f67af111f9c6dad, global settings, slot, USB audio; fresh `preset_backup.mjs` | all | identical | WP4 #10 |
| M15 | **Physical latency** | reference-locked round trip (`rt7.mjs` / `abba7.sh` RT=1) needs an interface with **two independent input channels** (the NUX NMA-3AAP returned identical channels in the WP7 session; if its input mode can be changed to independent, it qualifies). Without it: the unlocked A-B of 2 against 3 with >= 5 repeats each is run **only** as supporting evidence | P: 2, 3 | B - A = -2.90 +- 0.15 ms, A repeat within 0.05 ms. **If no suitable equipment: recorded as outstanding, not failed** | WP7 |

## 6. Hardware sequence (order chosen to minimise flashes and owner actions)

| Stage | Flash (image) | What runs | Owner action | Time |
|---|---|---|---|---|
| 0 | none | `state.mjs`, `preset_backup.mjs`, regdump, hash checks of every package | none | 5 min |
| A1-A3 | 1060 -> 1061 -> 1062 (T: 1, 2, 3) | M1 each (370 s) + captures for M11; on 1062 also M2, M3 steps, M4 storms | none (reamp is software) | about 3 h |
| A4 | 1064 (parity image, 3) | M3 steps with on-chip parity, 20 min | none | 30 min |
| A5-A6 | 1065, 1066 (recovery) | M9, a power cycle after each | **2 power cycles** | 40 min |
| **Gate G1** | | configuration 3's service-level result decides whether stage B proceeds (section 7) | | |
| B1 | 1050 (P: 1) | M6, M5 (stress), reference captures x 2, owner listening reference | stress needs approval | 45 min |
| B2 | **1052 (P: 3)** | M6, M5 (stress), M7 (3 cold starts), M8 (4 x 10 min + 60 min), M4 footswitch/bypass, M10, M11 captures and **live listening** | **3 cold starts, footswitch, listening** | about 3.5 h |
| B3 | 1051 (P: 2), only for the stress comparison and as the fallback's capture | M5, M11 | none | 30 min |
| **Gate G2** | | selection of the production core (section 7) | | |
| C (optional, only if 3 is selected and the owner wants 372) | 1053 (P: 4), 1063 (T: 4), 1067, 1068 | M12 | **5 + 3 cold starts**, `select` and `clear` host commands, which write the clock-log sector 0xEF000 (the only flash write besides firmware, reversible by `clear`) | about 4 h |
| End of every session | BlackBox_1006 (WP1 backup package) | restore and verify: presets hash, slot 26, settings, USB audio, second core, PLL1 372 registers equal to the backup but the reset-source byte | | 15 min |

Totals: stage A 6 flashes, B 3, C 4, plus one 1006 restore per session. Stages are approved separately (section 9).

## 7. Selection and freeze

**Selection rule (G1/G2).** Configuration 3 is selected if M1-M14 all pass on it, with M15 either measured or recorded as outstanding. If a criterion specific to 64-frame services fails (late service, jitter over limit, parity), configuration 2 is qualified in full (it already holds the reduced set) and selected; if the ERB fails, configuration 1 stays the production core (and the ERB items stay open). A "360 / 64 frames / ERB off" core is **not** in the owner's priority list and is built only on request. Configuration 4 is selected only if M12 passes in full **and** it is better in a way the owner values; otherwise 372 stays a research clock and `OP_CLKSEL` stays off.

**Freeze procedure (after the owner's selection; local, no push).**
1. One commit flips the source defaults of the selected core. For configuration 3 every place that defines them: `OP_IOQ` 64 (`firmware/openpocket.c`, `firmware/px_audio.h`), `OP_WP4_ERB` 1 (`firmware/openpocket.c`, `firmware/px_e3.h`), `PX_WP4_ERB` 1 (`engine/px_dsp.h`, `engine/px_erb.h`); the host tests and `op.mjs` research commands that pass these flags explicitly keep working.
2. Rebuild with the qualified image's `OP_CHANNEL` and `OP_TEST_VERSION` and **no** `-D` flags: the package must be **byte-identical** to the qualified P image (1052). Any difference is a freeze failure.
3. Rebuild the release with the plain command and record its hash as the new release reference (it replaces 27ac21d2401fb49e); the host suite must pass; `docs/research` records the decision and the evidence index.
4. The `wp8-combined` branch (or `main`, if the owner decides to fast-forward it) is tagged locally. Research flags that were not selected stay default off.

## 8. What this qualifies, and what it does not

| | Qualified by this plan | **Not** qualified (needs other hardware or time) |
|---|---|---|
| Unit | **this BlackBox** (one silicon sample whose supply variant is unknown: the WP6 datasheet limits are family values), the boot loader's supplies, bench USB power | other BlackBox units, other silicon lots or supply variants |
| Model | BlackBox packages are built for every image; the PocketX packages are produced from the same source but **not flashed here** | **Pocket X**: no validation of any configuration on it (cross-device) |
| Conditions | USB-powered bench, USB reamp and editor, room temperature, three/five cold starts, soaks up to 60 min | battery operation, temperature extremes, a Bluetooth/phone load beyond the M2 test, multi-hour soaks, long-term flash wear of the log sector |
| Latency | the frame-count derivation (verified buffering) and E3 service intervals | the physical -2.90 ms until M15 runs on suitable equipment |

## 9. Hardware approval request (nothing is flashed until the owner approves a stage)

Requested, per stage, with the stop rules of section 4 and a BlackBox_1006 restore at the end of each session:

* **Stage A (flashes of 1060, 1061, 1062, 1064, 1065, 1066):** time-based measurements on research and parity images at 360 MHz (the boot loader's clock, no register written); 2 power cycles after the recovery images. Risk: the recovery images (1065, 1066) deliberately stall or fault CPU1 once; CPU0 is unaffected by design (WP4 acceptance section 5), a reset would be reported and stops the stage.
* **Stage B (1050, 1052, 1051):** production-flag images, 3 physical cold starts, a 60-minute soak, the footswitch and **the shed stress test, which deliberately overloads the DSP (the safeguard sheds a block and then bypasses to the dry signal by design; RAM only, restored by reselecting the preset)**.
* **Stage C (1053, 1063, 1067, 1068), only if the owner wants configuration 4:** 372 MHz on the **existing** supplies (VDC14 level 3, SYSVDD level 11, no voltage, regulator or DC-DC write), the `select` and `clear` host commands (they write the log sector 0xEF000), 8 power cycles and a deliberate software stall of CPU0 at 372 to test the automatic fallback.
* Not requested: any clock above 372, any voltage change, any image outside the tables above, any push.

Owner decisions needed with the approval: (a) the equipment for M15 (a second interface, or the NUX's independent-input mode), (b) whether stage C is wanted, (c) whether the ~15 ms mute 20 s after each power-on at the candidate clock (WP6 D5) is accepted for configuration 4, (d) who does the listening and on which presets (suggested: 18 with several voicings, 28, 2).

## 10. Reproduce

* Build (all candidates): `node tools/op.mjs package-env OP_CHANNEL=wp8c3 OP_TEST_VERSION=152 "OP_DSP_EXTRA='-DOP_IOQ=64 -DOP_WP4_ERB=1 -DPX_WP4_ERB=1'"`; the others by the flags in section 3 (`wp8c1` 150, `wp8c2` 151, `wp8c4` 153, T twins 160-163 with `-DOP_E3=1` added, research images 164-168).
* Host: `bash tests/run_tests.sh`; release: `node tools/op.mjs build` (27ac21d2401fb49e).
* Hardware (after approval): `tools/research/wp7/abba7.sh` (per-state flash + M1 + captures; `RT=0` without the interface), `tools/research/wp4/{state,soak.sh,coldstart.sh,steps-extremes.json}`, `tools/research/e3/e3dump.mjs --steps`, `tools/research/wp4/ab_audio.py`, `node tools/op.mjs dsp`, `tools/research/wp6/clocksel.mjs`, and the new read-only `tools/research/wp8/shedwatch.mjs` (`--stress` needs approval).
