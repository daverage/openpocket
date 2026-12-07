# WP7: audio scheduling and latency

Branch `wp7-audio-scheduling`, off main 9768e56 (WP1-WP4 are in main; WP5 and WP6 are separate unmerged branches and touch none of the files changed here). **Status 2026-12-08: candidate built and host-verified; hardware comparison prepared and NOT run; waiting for the owner's approval to flash.** Nothing flashed, pushed or merged. The release (flag off) build is byte-identical to main (`openpocket.bin` sha256 27ac21d2401fb49e).

Built on, and not repeated: `io-latency/STAGE1-LATENCY.md` (L1-L5, candidate B), `latency-l1.md` (UltraRig), `WP2-FINDINGS.md` (E3 timing), `WP4-ACCEPTANCE.md`, `WP5-BLOCK-OVERHEAD.md`, the E1/E2/E4 C1SYNC research and the L2 result (27 % claim not reproduced). No reverse engineering, no new instrument beyond one round-trip analyser (the earlier one lived in a session scratchpad and was not kept).

## 0. Result in six lines

1. **The pipeline buffers exactly two I2S services (256 frames, 5.80 ms) and nothing else.** The "avoidable wait" of STAGE1 section 1 (a result idle between T+P and 2T, digital latency 3T = 384 frames) does not exist in the current code: `a_send` waits for CPU1's job in the same interrupt that started it and writes the output half at once (section 2). L4 is moot; the L1 comparison "OpenPocket 384 frames against UltraRig 192-320" must read 256 against 192-320, so UltraRig is **not** shorter in general.
2. **Buffer copies, ownership and the output write are already minimal** (section 4). No change is worth making there.
3. **One lever remains: the service interval.** Today the I2S service, the engine call and the output block are all 128 frames although the engine already runs in 64-frame calls (`PX_MAX_BLOCK`). With a 64-frame service **and** a 64-frame DSP quantum the digital latency halves to 128 frames (2.90 ms) and the engine sees exactly the same sequence of 64-frame calls, so its output is the same bits (tested).
4. **Candidate B's failure is understood and avoided by construction.** B ran a 128-frame job inside a 64-frame service (1.74 ms of work in a 1.45 ms interval on Ziggy). The candidate runs 64 frames of work in a 64-frame interval: 0.5-0.7 of the interval on every measured preset (model, section 6).
5. **Implemented as research flag `OP_IOQ` (default 128), host-tested, images built (1034, 1035) and run on hardware (section 8b, 2026-12-07).** Digital side validated: 0 late services in four A B A B states, a 10-minute Poly Octaves soak (760,397 services) and the WP4 combination; Poly Octaves ends at 72 % of the interval (model: 83 %); parity at the floor. The physical -2.90 ms was **not measured** (the interface gave identical input channels, so no reference); it is the frame-count model. **No change to the default: the flag stays off until WP8's combined qualification.**
6. **If the comparison fails, the decision is to keep the current architecture** (section 9 lists what would make that so). The heaviest case, Poly Octaves on one core, has the least margin (model: the heavier of its two 64-frame calls may be 1.12 x half the block before a service passes 92 % of its interval).

## 1. What was reused

| Item | Used for |
|---|---|
| L3 baseline, L5 candidate B, `OP_IO64` (branch `research/io-latency`) | the failure conditions (section 5); `tools/research/iolat/chain.mjs` is taken from that branch unchanged |
| E3 per-service timing (`OP_E3`, `tools/research/e3/e3dump.mjs`), WP2 figures | the load model (section 6) and the hardware measurement (section 8); the qualified image 1007 is the matched baseline A |
| WP4 `OP_WP4_ERB` (image 1018) | compatibility (section 7) |
| `tools/research/wp4/{reamp,capture,ab_audio}`, `c2probe/c2ping`, `wp5/abba5.sh` | the A/B/A structure and the parity capture; `wp7/abba7.sh` is `abba5.sh` with two states |
| UltraRig L1 | the structure it shows (64-frame services, a FIFO of slots); no UltraRig code |

New: `tools/research/wp7/rtlat.py` (the matched-filter round-trip analysis of STAGE1 section 7, now with a reference channel, self-tested), `rt7.mjs` (the rig runner), `abba7.sh`, `chunk_host.c` (a host shape check, weak evidence, section 6).

## 2. The pipeline as built now (verified, correcting STAGE1 section 1)

| Step | Where | Evidence |
|---|---|---|
| IRQ N, end of capture of half N | `a_enc` -> `a_block`: converts the half to `a_in`, hands the block to CPU1 (`fm1_cpu1_run(dsp_job)`) or runs it inline | `px_audio.h` `a_block` |
| same interrupt, microseconds later | `a_dec` -> `a_send`: `a_collect()` **waits for the job just started**, then copies `a_res` into the output half and runs `px_ua_block` | `px_audio.h` `a_send`, `px_aorder.h` ("the output is the block the guitar's was just made into") |
| hardware | WP2 E3: **C0_WAIT = RUN - 1 us, C0_DEC = RUN + 5 us** on every preset: CPU0 spins for the whole job inside the interrupt that started it | `WP2-FINDINGS.md` section 1 |
| playback | the half written at IRQ N plays after the half now playing: from 2T (T = 128 frames) | driver convention, STAGE1 assumption 1, still unproved by an impulse test |

So a frame captured at offset i plays at 2T + i: **latency 2T = 256 frames = 5.80 ms at the pedal's 44,117.6 Hz, whatever the load** (constant to the sample, STAGE1 section 7: std 0.000 from 3 % to 58 %). This is also why candidate B gained nothing on a single core: STAGE1 section 10 notes that inline processing already gives 2T. The 3T figure came from the file-header comment of `px_audio.h` ("block N goes to CPU1 at the end of IRQ N; IRQ N+1 collects the result"), which describes an earlier pipelined design the code no longer has.

What this changes in the register: **L4** (avoidable wait, 1.45-2.90 ms) has no basis; **L1's comparison** is 256 frames for OpenPocket against 192 (best), 256 or 320 (as coded) for UltraRig, so UltraRig is shorter only in its best case (by 64 frames) and longer in its coded startup case; the 64-frame service is nevertheless the right structure, not for its slot queue but because the engine call is only 64 frames of work.

The absolute split of the measured 54.84 ms round trip (interface, converters, digital) is still not established (the interface loopback was never measured). The comparison in section 8 does not need it: it measures the difference between two images, and with the reference cable it measures the pedal alone.

## 3. The latency components, kept apart

| Component | Now | With the candidate | Note |
|---|---|---|---|
| Startup priming | the output DMA plays zeros until the first block is written (a boot-time event, not measured) | the same, in 64-frame services | there is no queue to prime or drain: OpenPocket has no FIFO of slots (UltraRig's `k` is set by its startup phase and then held; OpenPocket's is fixed by construction) |
| Steady-state buffering | 2 services = 256 frames, 5.80 ms | 2 services of 64 = 128 frames, 2.90 ms | the change |
| Algorithmic | per effect: filters <= 0.23 ms group delay (STAGE1 section 7), POLY OCTAVE 9.8 ms | unchanged | the engine's output is the same bits |
| Tracker response | Poly Octaves' tracker, inside the 9.8 ms and the pitch algorithms | unchanged | out of scope (no pitch changes) |
| Physical end to end | converters + interface + acoustic, unmeasured here | the same, 2.90 ms shorter | measured as a difference only |

## 4. Candidate list, in the order asked

| Item | Finding | Decision |
|---|---|---|
| Unnecessary audio buffering | none beyond the two DMA halves: no queue, no `a_res2`, no delay stage; the output half is written the moment the job ends | nothing to remove |
| Input/output service interval | 128 frames, although the engine's call is 64 (`PX_MAX_BLOCK`, `a_block` loops `o += PX_MAX_BLOCK`) | **candidate: `OP_IOQ=64`**; 32 rejected (service every 0.73 ms, about 1,378 interrupts a second, the USB poll alone 5.5 % of the interval; the same model puts Poly Octaves on one core at 88 % of the interval; gain 1.45 ms) |
| DSP execution and output scheduling | the output is written at the end of the job, in the same interrupt; there is nothing earlier to write it to | none (the 1.5T design of STAGE1 section 8 is dominated by 2S, which is T) |
| Buffer ownership and copying | input: one conversion (needed, int to float). Output: `dsp_out` converts float to int into `a_res` (needed), `a_send` copies `a_res` to the stereo half (128 x 3 operations, about 1-2 us, 0.05 % of a block). CPU1 writing the DMA half directly would need the half's address at dispatch (it is known only in `a_dec`, after dispatch) and would put CPU1 on the DMA buffer | no change: no measurable gain, new ownership risk |
| WP4 concurrent DSP | the two-core bank works per engine call (`n <= PX_MAX_BLOCK`), CPU0 runs the chain and CPU1 helps, the output is made inside `a_enc` | compatible by construction; `package-ioq-wp4` (1035) builds; the hardware comparison of the combination is a second step (section 8) |
| Deadline-aware output | existing: `a_collect` waits at most the CPU1 timeout (8 ms) then retires CPU1 and runs inline; `a_xrun` counts a block over 100 %; the shed judge and bypass; E3 over-limit counts | **no new mechanism**: a deadline-aware write that repeats or fades cannot produce data that is not there, and it would add a second path to a protection chain that works. The candidate keeps all of it and judges the shed safeguard on the same quantity as before (below) |

The shed safeguard (`px_shed.h`: 4 blocks over 85 % shed a block, 8 bypass) judges the load of a **128-frame block**. With 64-frame calls the candidate judges once per pair of calls, (sum of their ticks) / (2 x 64-frame budget), so the counts, the 85 % and the grace keep their meaning, and one heavy call beside a light one is not by itself a block over the limit. A call over its own interval is still counted late (`a_xrun`) at once. `px_shed.h` is not touched.

## 5. Candidate B's failure conditions, and what the candidate does about each

| Known failure (STAGE1 sections 9-10) | In the candidate |
|---|---|
| A 128-frame job inside a 64-frame service: Ziggy's 1.74 ms against a 1.45 ms interval; the next service lands on the running one | every job is 64 frames: Ziggy 0.86 ms against 1.45 ms; model: no measured preset reaches 92 % of its interval (section 6) |
| `a_role` parity of the half-block lost when services merged, output stayed on a zeroed `a_res2` | no parity, no accumulation: every service is one block, one job, one output write (`a_block`/`a_send` unchanged, `A_FR` is 64) |
| Output chunk of a late block repeated without a count | unchanged production behaviour, counted: `a_xrun`, E3 DEC/GAP over-limit counts, the late-block counter |
| CPU1 deadline path never exercised (single-core unit) | this unit now runs CPU1 (WP3, 372 MHz soaks); the comparison is on the second core (c2ping gate) |
| Bounded wait `T - T/16` invented for B | none: the existing blocking `a_collect` with its 8 ms timeout is kept |

## 6. Load model (no hardware)

`tests/test_ioq_sched.py` takes the pedal's own figures (WP2 E3 job times at 360 MHz, WP4's 47.4 % worst window, ENC 110.8 us with reamp, a 40 us USB poll and 18 us interrupt lateness per service) and compares each service's work with the interval to the next. Work as a share of the interval, worst window, everything pessimistic:

| Preset | Release (128) | Candidate (64) | Candidate B's structure |
|---|---|---|---|
| Studio Clean | 11 % | 14 % | 22 % |
| Poly Fuzz | 49 % | 52 % | 99 % |
| Ziggy | 67 % | 70 % | **133 %** (overlap, the silence) |
| Poly Octaves, one core (74 % worst window) | 80 % | 83 % | **160 %** |
| Poly Octaves with WP4 (47.4 %) | 53 % | 56 % | 107 % |

The heavier of the two 64-frame calls of a block may be 1.37 x half the block on Ziggy, 1.12 x on Poly Octaves (one core), 1.75 x with WP4 before a service reaches 92 % of its interval. Whether the two calls are even is the one number this model does not have: `tools/research/wp7/chunk_host.c` (the host, 52 factory presets, 12 s each) shows an odd/even call cost ratio of 0.97-1.04 and, on the presets that matter (Poly Fuzz, Poly Octaves, the fuzzes, organ, strings), a 99.9th-percentile call under 3 x the mean, but the host's calls take 1-8 us and its clock noise dominates the tail: weak evidence. **The hardware step reads it directly: E3 at 64 frames records every call's RUN, DEC and GAP.** Poly Octaves on one core is the case most likely to fail.

## 7. The candidate (all behind `OP_IOQ`, default 128; the flag-off build is byte-identical)

`firmware/px_audio.h`, `px_e3.h`, `openpocket.c` (flag, `E3_FR`); `tools/op.mjs` (`package-ioq` 1034 = E3 + `OP_IOQ=64`; `package-ioq-wp4` 1035 = E3 + WP4 bank + `OP_IOQ=64`).

* `A_FR` = `OP_IOQ` (preprocessor-readable constant). It sets the I2S `sr_points` (2 x A_FR; the driver took 128 in the B test and the 4 KiB heap is enough: 2 x 8 x 128 = 2,048 B), the arrays, the budget `A_BUDGET`, the USB `HALF_FRAMES`, the order logic's `A_ORDER_TICKS`, and E3's period (`E3_FR`).
* Quantities that were counted in blocks keep their time: the smoothed load (`/ (8 x A_QX)`), the level meter's coefficient (0.031754 for 64-frame blocks: the same time constant), the "late in the last 2 s" window (700 x A_QX), the boot benchmark (the same 128 frames of work, against `A_BUDGET x A_QX`).
* The shed judge: once per pair of calls (section 4).
* `OP_IOQ` with the contention probe is refused at compile time; WP4's bank, the CPU1 mailbox, the watchdog, the boot guard and the CPU1 retirement are not touched.

Built (BlackBox_1034 sha256 7ae995d6d2651c23, BlackBox_1035 a2338ae8afe90cac; Pocket X variants alongside in `docs/firmware/ioq`, `ioqwp4`, local and untracked like WP6's): the same tree rebuilds the qualified images 1007 (E3, 725b0ab6c4250fe9) and 1018 (WP4, 088801830645074c) **byte for byte** (git shows no change in `docs/firmware/e3` and `wp4`), so the A baseline of the comparison is the hardware-qualified image itself.

Host verification (`bash tests/run_tests.sh`, all in the suite):

| Test | Result |
|---|---|
| `test_aorder.c` at 128 and `-DT_FR=64`: 100,000 interrupts, the order turned at random, wrap, input stopped | 0 failures at both |
| `test_ioq.c`: the engine + the firmware's own `dsp_out()` on 10 presets x 3 s (incl. Poly Fuzz, Poly Octaves, pitch, organ, strings) at 128 and at 64 frames, plus tuner-mute, change-fade and volume transitions | **bit for bit the same output** (every preset's FNV equal; the 44,032-word transition run: 0 words differ). The engine sees the same 64-frame calls either way. Transitions are identical because the events fall on 128-frame boundaries; an event between them would shift by up to one 64-frame block, inaudible |
| `test_dsp_out.c` at 64 (the O2 parity test of `dsp_out`) | ok |
| `test_usb_audio.c` at 64: 10 minutes of each stream, clocks 300 ppm apart each way, blocks up to 0.7 ms late, mix, reamp | 0 failures; the record ring's fill bands equal the 128 run's (nominal 61..106; 300 ppm slow 30..104 against 30..96; fast 62..130 against 62..131) with the **unchanged** `UA_LO/HI/PRIME` and `UO_TGT` |
| `test_ioq_sched.py` (section 6) | ok: release 256 frames, candidate 128 frames; B overlaps on Ziggy; the candidate leaves 8 % or more of the interval on every measured preset |
| `rtlat.py selftest` | finds known delays of 3.000, 11.317 and 54.840 ms with and without the reference, std 0.000 |

Integration check: `git merge-tree` of this branch with `wp5-block-overhead` and with `wp6-clock-selection` conflicts only in `tools/op.mjs` (adjacent package entries); the firmware files merge without conflict (`px_e3.h` with WP5, `tests/run_tests.sh` with WP6). The clock selection runs before audio starts and does not see the quantum.

## 8. Hardware comparison (plan; run on 2026-12-07, results in 8b)

Plan (run with the owner's approval, results in section 8b), in the manner of WP5:

Preconditions: pedal on the restored BlackBox_1006 (C1BASE), presets and settings backed up (the existing backup, state hash 8f67af111f9c6dad); no regulator, DC-DC, clock-selection or recovery image in the sequence; the rig cabled: NUX output 1 -> pedal input, pedal output -> NUX input 1, **NUX output 2 -> NUX input 2** (a short cable: the reference that cancels the interface and the start offset); the pedal's USB connected for reamp.

Clock and supplies: both images run the boot loader's 360 MHz with its supplies (the main branch never sets the clock). Nothing is written to the clock, voltage or regulator registers; the restore to 1006 returns the pedal to its 372 MHz baseline, as in WP5 and WP6 H8.

Sequence (`sh tools/research/wp7/abba7.sh OUT STIM.wav`): A1 = BlackBox_1007 (E3, 128), B1 = BlackBox_1034 (E3, 64), A2 = 1007, B2 = 1034; a fresh flash per state; per state about 10-12 minutes: c2ping gate, reamp on, e3dump over presets 18, 8, 28, 2 (90 s each), the reamp parity capture of 28 and 2, reamp off, the analogue round trip on empty chain, 2, 28, 8, 18 (`rt7.mjs`, 5 x 16 s). Then, if B passes: one 10-minute soak of B1 on preset 18 (Poly Octaves, the heaviest), then **restore BlackBox_1006**, verify the 52 presets byte-identical to the backup and the registers against `regdump-before`. A second stage (`package-ioq-wp4`, 1035 against 1018) only if the first passes and the owner wants it.

| Criterion | Pass | Stop (flash 1006 back at once) |
|---|---|---|
| Round trip, reference-locked, every case | B - A = **-2.90 ms +- 0.15**; A1 and A2 within 0.05 ms of each other | difference outside that, or A drifting between A1 and A2 |
| Late services (E3 late, `a_xrun`) | 0 in every 90 s dwell on B | any |
| E3 over-limit counts (RUN, DEC, GAP) | 0 | any |
| Worst-window RUN share of the 64-frame interval | <= 85 % on all four presets | above 92 % anywhere |
| Shed, bypass | none | any |
| Second core | up through every state (c2ping), CPU1 jobs = services | retired or faulted |
| Output | USB-reamp parity capture of B: `ab_audio.py` null of the effects channel of B against A no worse than A1 against A2 (the loop is not sample-locked to the pedal, so A1-A2 is the floor) | silence (the B symptom), a click train, a null worse than that floor |
| USB audio, editor, MIDI, display | respond as on A | freeze, lost port |

Reading: pass on all rows is a **validated improvement of 2.90 ms (50 % of the digital latency)** and the recommendation is to keep `OP_IOQ=64` as a research flag for the owner's integration decision (it is not a production change by itself: 3 cold starts and the WP6-style qualification are still due). A failure only on Poly Octaves with one core means the candidate is rejected for the release, or accepted together with WP4's bank (second stage). Any other failure: retain the current architecture.

## 8b. Hardware results (2026-12-07, owner-approved flashes; one BlackBox, stock 360 MHz, USB reamp, `assets/loops/chords.wav`)

Run: A1 = 1007 (128), B1 = 1034 (64), A2 = 1007, B2 = 1034, a fresh flash each (`abba7.sh`, RT=0), then a 10-minute Poly Octaves soak of 1034, then 1018 (WP4) against 1035 (WP4 + 64). Every package hash was checked against its manifest first. Raw logs and tables (`summary-e3.txt`) are kept in the owner's private evidence archive, not in this repository; the research images 1034 and 1035 are rebuilt with `package-ioq` / `package-ioq-wp4` and are not part of the tree. BlackBox_1006 restored and verified afterwards (below).

**Not measured: the physical round trip.** The NUX NMA-3AAP delivered two bit-identical input channels (an exact in1 = in2 in every test, also through CoreAudio directly), so the reference cable method of section 8 could not be used; the owner chose USB reamp without the round trip (RT=0). The **-2.90 ms** is therefore the frame-count model (128 frames fewer at the pedal's 44,117.6 Hz), **not** a measurement; the measured facts are the service interval (E3 period 2902 -> 1451 us) and that no service is late.

| E3, Poly Octaves (the heaviest) | A1 1007 | A2 1007 | B1 1034 | B2 1034 | B soak 10 min |
|---|---|---|---|---|---|
| Service interval (period) | 2902 us | 2902 | 1451 | 1451 | 1451 |
| Late services / over-limit | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 | 0 / 0 (760,397 services) |
| CPU1 RUN, mean (average service execution) | 2079 us = 71.6 % | 2082 = 71.7 % | 1048 = 72.2 % | 1047 = 72.2 % | 1048 = 72.2 % |
| CPU0 DEC (audio decode incl. wait for CPU1), worst window | 72.0 % of interval | 71.9 % | 72.4 % | 72.5 % | 72.5 % |
| RUN worst window | 71.9 % | 71.8 % | 72.3 % | 72.3 % | 72.3 % |
| RUN, single-service maximum (all presets of the run) | 2250 us = 77.5 % | 2249 = 77.5 % | 1174 = 80.9 % | 1175 = 80.9 % | 1175 = 80.9 % |
| DEC single-service maximum | 2256 us | 2253 | 1176 | 1176 | 1176 |
| GAP (interval between services) maximum | 2912 us (+10) | 2912 (+10) | 1565 (+114) | 1566 (+115) | 1693 (+242) |
| Firmware load (mean / peak) | 71 / 74 % | 71 / 74 | 72 / 78 | 71 / 77 | 72 / 77 |

Other presets (same in A and B): Poly Fuzz 42-43 % load, Ziggy 58 %, Studio Clean 5 %. Per-service work halves (Poly Octaves 2079 -> 1048 us) while the share of the interval stays 72 %: the 64-frame quantum scales cleanly, with **no preset above 81 % of its interval at any single service** and a worst window of 72.4 %. Second core up after every state (c2ping), xrun 0, CPU1 never retired. The single-service maxima and the "worst window" columns are cumulative over the whole run (all four presets, including the preset switches), not per preset.

* **Criteria of section 8 (digital rows): all met.** Late 0, over-limit 0, worst-window RUN share 72.4 % (<= 85 %), single-service peak 81 % (< 92 %), second core up, USB audio and MIDI responsive, no freeze.
* **A1 against A2 repeat to 0.2 %** (every figure above), and B1 against B2 likewise.
* **Parity (USB-reamp capture, effects channel null, dBFS).** Ziggy: A1/A2 -39.7, A1/B1 -39.9, A2/B2 -40.3; Studio Clean: A1/A2 -37.4, A1/B1 -39.3, A2/B2 -38.3. B against A is **no worse than A1 against A2** (the loop is not sample-locked, so about -37 to -40 dBFS is the floor); impulse counts (about 2200-2500) equal in every capture, no click train, no silence.
* **Not instrumented:** shed and bypass have no counter in the E3 record. No sign of either (late 0, xrun 0, parity null at the floor), but they were not read directly.
* **Observation (not a criterion): service-start jitter.** The maximum GAP on 1034 is +114 us (+242 us in the soak) over the 1451 us interval, against +10 us on 1007 (cause not investigated). It never made a service late (late 0, over 0) and the RUN peak (1174 us) plus the jitter stays inside the interval, but it is the first number to watch in WP8's combined qualification and under editor/Bluetooth/MIDI load.

**Second stage, WP4 + WP7 (1035 against 1018, one A B pair, same stimulus):** 1035 is clean: late 0, over 0, second core up, xrun 0; Poly Octaves (two-core ERB bank) 47 % load in both, worst window 58.5 % against 58.6 %; Poly Fuzz 43/43 %, Ziggy 57/58 %, Studio Clean 5/5 %; single-service peaks 63 % (B) and 62 % (A). Parity: the 1018/1035 pair gave Ziggy -40.1 and Studio Clean -35.3 dBFS; the Studio Clean figure is one capture of 1018 that is an outlier (1655 impulses, level -39.74 dBFS against 2200-2600 and -39.1 elsewhere): 1018 and 1035 each null against the 1007 captures at -37 to -38 dBFS, the same floor. No defect found in the combination; one pair and no repeat, so this is a compatibility check, not a qualification.

**Restore (verified).** BlackBox_1006 flashed from the WP1 backup package; afterwards: 52 presets hash 8f67af111f9c6dad and a fresh preset backup identical to the pre-run one, current slot 26, global settings and USB audio on unchanged, reamp off, second core ON (load 21 %, xrun 0), PLL1_CON0 0x0940022B / PLL1_CON1 0x07503115 (372 MHz), VDC14 3, SYSVDD 11; every register identical to `regdump-before.txt` except the reset-source byte and boot counter.

**Recommendation for the integration (WP8).** `OP_IOQ=64` is **validated on the digital side** (no late service in 4 states, a 10-minute soak and the WP4 combination; Poly Octaves, the model's tightest case, ends at 72 % and not 83 %, so the model was conservative) and keeps its **research flag, default off, until WP8's combined qualification**. The physical -2.90 ms is still a model figure: before it is quoted, measure it with a rig that gives independent input channels (interface loopback or two-input interface) or the unlocked A-B round trip. Still open, as in section 9: three physical cold starts, Pocket X, 372 MHz with WP6, long use with the editor/Bluetooth, and the GAP jitter above.

## 9. Decision rule and what is left open

* If section 8 passes: the improvement is validated on this unit (one BlackBox, 360 MHz). Open: three physical cold starts, a Pocket X, 372 MHz (WP6's W8-1/W8-2 conditions), USB reamp and tuner in long use, behaviour at the Bluetooth/MIDI editor load.
* If it fails or the owner does not want it: **the existing architecture is retained**; the findings of sections 2-5 (the 2T pipeline, no avoidable wait, no copy worth removing, B's failure understood) stand and WP7 is closed on them.
* Not done, by instruction or because nothing supports it: 32-frame quantum, CPU1 direct write to the DMA half, a runtime switch of quantum per preset, a new deadline path, any change to pitch, effects, clock, regulator, watchdog.
* Weak points of the evidence: the driver convention (output half plays one service after the callback) is an assumption shared with STAGE1 and UltraRig L1 (the comparison measures differences, so it does not depend on it); the odd/even balance of the engine's two 64-frame calls is known from the host only; one unit; the round trip has never been measured against an interface loopback until the reference cable is used.

## 10. Reproduce

* Build: `node tools/op.mjs build` (release, 27ac21d2401fb49e), `package-e3`, `package-ioq`, `package-wp4`, `package-ioq-wp4`.
* Host: `bash tests/run_tests.sh`; the pieces: `cc -Ifirmware -DT_FR=64 tests/test_aorder.c`, `python3 -I tests/test_ioq_sched.py`, `python3 -I tools/research/wp7/rtlat.py selftest`.
* Hardware (after approval): `sh tools/research/wp7/abba7.sh OUT STIM.wav`.
