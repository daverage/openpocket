# Stage 1: audio pipeline latency budget and I/O cadence (research/io-latency)

Baseline: v106 (06e87d8): 396 MHz, 44.1 kHz, 128-frame I/O, 128-frame DSP, CPU1 effects. Status: source analysis and timing
model only. **No hardware measurement yet** (no pedal connected). Nothing flashed, no firmware change.

## 1. Pipeline as built (firmware/px_audio.h, px_aorder.h)

I2S ALNK0 runs ping-pong DMA, `sr_points = 256` words = 128 frames per half (px_audio.h:488). T = 128/44100 = 2.902 ms.

| Step | Where | Owner of the samples |
|---|---|---|
| Capture | DMA fills input half N over [0, T] | DMA |
| IRQ N (end of capture) | `a_enc` -> `a_block`: `a_collect()` (waits for CPU1 if late), L word -> float `a_in`, tuner capture | CPU0 |
| Dispatch | `fm1_cpu1_run(dsp_job)` at end of `a_block` | `a_in` handed to CPU1 |
| Process | `dsp_block` on CPU1: engine, safety net, mutes, volume, soft knee -> `a_res` (24-bit) | CPU1 |
| IRQ N+1 (T later) | `a_dec` -> `a_send`: `a_collect()` (wait if CPU1 not done), `a_res` copied into the output half, USB audio mix `px_ua_block` | CPU0 |
| Playback | the half written at IRQ N+1 is the one the DMA plays after the half now playing, i.e. starts at 3T | DMA |

`a_enc` normally runs a few microseconds before `a_dec`; when TIMER5 delays entry, `a_dec` is queued and filled by the following `a_enc` (px_aorder.h).

**Digital latency, any input frame: 3T = 8.71 ms** (block complete at T, collected at 2T, played from 3T; a frame keeps its offset inside the block). Converter delay is on top.

### Avoidable wait
CPU1 needs P = load x T (typically 0.5 to 0.78 T at v106; POLY OCTAVE 2 with VALVE, compression and modulation holds 78 %). The result is ready at T + P, but the output half that would carry it first is written at IRQ N+1 = 2T and plays from 3T, so **between T + P and 2T the result sits idle (T - P, 0.6 to 1.5 ms for typical loads)** and the half that starts at 2T is written before the result exists. The wait is built into the single 128-frame ping-pong, not into CPU1.

## 2. Timing model (docs/research/io-latency/timing_model.py)

Digital latency (ms), converter delay excluded, DSP quantum fixed at 128 frames:

| CPU1 load (P/T) | A: 128 I/O (now) | B: 64 I/O, 128 DSP |
|---|---|---|
| <= 50 % | 8.71 | **5.80** (-2.90) |
| 50 % to 100 % | 8.71 | **7.26** (-1.45) |

Mechanics of B: input halves of 64 frames; the second service of a pair completes the 128-frame block (processing starts at T as now). Output halves are 64 frames; the result is written at the first service after T + P (1.5 T if P <= T/2, else 2T), the first 64 frames play one service later, the second 64 frames one service after that. No extra queue stage. Gain therefore depends on P:

* P <= T/2 (1.45 ms, 50 % load): recovers a full block, 2.90 ms.
* T/2 < P < T: recovers 1.45 ms.
* P >= T: no gain, same as today (and already a late block).

Costs to account for in Step 3: IRQ rate doubles (344.5 Hz to 689 Hz), the per-IRQ overhead of `a_enc`/`a_dec`, the L-to-float conversion and the output write halve per call but double in call count; a 128-frame block still needs both halves, so the input half is simply accumulated. `a_collect` must not block the 64-frame IRQ for a whole P (CPU0 spins in `fm1_cpu1_wait`): the collect at the 1.5 T service must be a non-blocking "ready?" check with fallback to the 2T service, otherwise USB poll and display timing suffer. `px_ua_block`'s record ring (512 frames, band 52 to 108) and playback ring (aim 208 frames) are sized around 128-frame writes and 2.9 ms; both need re-derivation for 64-frame services, and USB reamp is the main risk.

**Model conclusion: the architecture can recover 1.45 to 2.90 ms for presets up to 100 % load, depending on P.** Do not stop; proceed to Step 3 after the two unverified assumptions below are closed.

## 3. Unverified assumptions (close before implementation)

1. The driver's output callback hands over the half that plays **after** the one now playing (3T total, not 2T). Evidence: px_aorder.h ("never filled while the output plays it"), the model is internally consistent; not yet proved by an impulse test. If the callback instead filled the half *currently being consumed*, the delay is 2T and B gains differ.
2. `iis_open` with `sr_points = 128` words-per-channel-half gives 64-frame halves with the 4 KiB heap (`2 x 8 x 256` needed today, less at 128). The stock firmware runs 64-frame services at 44.1 kHz (HARDWARE-HANDBOOK.md:236, UltraRig note); sr_points = 128 is not yet tried.
3. The measured P distribution per preset at 396 MHz. Existing counters give it: `a_load`, `a_peak`, `a_peak_all`, `a_xrun`, `a_xrun_at` (px_audio.h:212), `USB_AUDIO` counts (docs/EDITOR-PROTOCOL.md).

## 4. Measurement plan (needs the pedal; I have not run any of it)

All with the production v106 image (reference/rollback), identical rig for A and B:

1. Impulse/click loopback: the same analogue recording rig on input and output, one pedal, one interface. Bypass, empty active chain, 3 gig presets, POLY OCTAVE 2 preset. Compute round trip from the cross-correlation peak; subtract the interface's own round trip (measured by cabling its output to its input) to get pedal latency. Expected A: 8.71 ms + converter delay.
2. Per preset: `a_load` mean/peak, `a_xrun`, `a_peak_all` over 10 minutes (the existing screen/`PING` reply; no new diagnostic subsystem).
3. USB reamp: `node tools/research/usb_reamp.mjs DI.wav PREFIX` with the existing record-ring fill counters.
4. Candidate B (Step 3, one isolated change): `sr_points = 128`, accumulate two input services, output written in 64-frame halves, non-blocking collect, rings rederived. Build only; flash after authorisation.

## 5. Status

Done: baseline fixed, branch `research/io-latency` (worktree `../openpocket-iolat`), pipeline timeline, timing model, assumptions listed. Not done: all hardware measurement (needs the pedal and a rig), Step 3 implementation.

## 6. Baseline on the pedal (2026-12-03, BlackBox, production v106 built from 06e87d8, flashed; before it the pedal ran the v107 HWMATH DIAG image)

`node tools/op.mjs dsp --seconds 10`, 396 MHz, 0 late blocks, 0 clips, no bypass or shed, interrupt stack 5,468 B unused:

| Slot | Preset | CPU1 load | Peak |
|---|---|---|---|
| 27 | Gig | 20 % | 22 % |
| 28 | Ziggy | 58 % | 59 % |
| 29 | Acoustic | 29 % | 29 % |
| 30 | Acoustic | 48 % | 52 % |

By the model: Gig, both Acoustic presets would gain 2.90 ms with 64-frame I/O (peak <= 50 %: 52 % on slot 30 is borderline, so 1.45 to 2.90 ms); Ziggy 1.45 ms. Round-trip measurement still open: the host has no audio interface (only the pedal's USB audio, the Mac's microphone and speakers).

## 7. Round-trip baseline A (analogue, 2026-12-03)

Rig: NUX NMA-3AAP (USB, 48 kHz, Core Audio low latency) output 1 to pedal input, pedal output to NUX inputs 1 and 2. A 1.5 kHz Hann-windowed 96-sample burst at -6 dBFS, 40 bursts at 250 ms with random sub-block offsets per repetition, matched-filter onset with parabolic refinement (`rt2.py` in the session scratchpad; the rig script and `tools/research/iolat/chain.mjs`, which empties the chain in RAM without saving, are the tools). Values are **pedal plus interface**; the interface's own loopback is not yet subtracted (needs the NUX output cabled to its input directly), so only differences are meaningful for now.

| Condition (v106, 396 MHz) | n | mean ms | std | min | max |
|---|---|---|---|---|---|
| Empty active chain (all blocks off), load 3 % | 120 | 54.840 | 0.000 | 54.840 | 54.842 |
| Gig (20 %) | 80 | 54.691 | 0.068 | 54.675 | 54.987 |
| Ziggy (58 %) | 80 | 54.916 | 0.000 | 54.916 | 54.917 |
| Acoustic slot 29 (28 %) | 80 | 54.794 | 0.032 | 54.789 | 55.074 |
| Acoustic slot 30 (48 %, OCTAVE 45 %) | 80 | 64.625 | 0.000 | 64.625 | 64.625 |

Findings: the latency is constant to the sample and independent of load (3 % to 58 %), as the model predicts for A (3T whatever P). Presets with filters differ by <= 0.23 ms (group delay). Slot 30's extra 9.8 ms is the octave effect's own algorithmic delay, not I/O.
Known loose ends: dry bypass (footswitch action 12) not measured; interface loopback not measured; the PING flag `secondCore` reads false in these runs while `dsp` showed `cores 1`: to be checked before claiming which core runs the chain.

## 8. Revision to the model: blocking collect beats the non-blocking collect

Section 2 assumed the 64-frame candidate writes the first output chunk at the first service after the result is ready, which gave 7.26 ms for loads above 50 %. If instead CPU0 simply waits in the service at 1.5 T until CPU1 finishes (the interrupt already waits in `a_collect` today), the first chunk is always written at 1.5 T and plays from 2 T for any P below about 0.95 T: **5.80 ms digital for every preset, a 2.90 ms saving**. The cost is CPU0 spinning for max(0, P - T/2) per block (at Ziggy's 58 %, 0.08 T, 0.23 ms) and USB/tuner/UI starved for that time; the USB poll (TIMER5) runs above the audio interrupt. This must be checked against USB audio and display stability in Step 3.

## 9. Candidate B built, not flashed

`node tools/op.mjs package-io64` builds `docs/firmware/io64/{PocketX,BlackBox}_1006.fwsc` (test channel IO64, version 106 so the build is identical to v106 except for `-DOP_IO64=1`; the default build is untouched: `OP_IO64` defaults to 0 and every change is inside `#if OP_IO64` except the `A_IO` define, which equals `A_FR`).
Changes (`firmware/px_audio.h`, `px_uaudio.h`): `sr_points = 2 x 64`; input halves collected in `a_acc` and copied to `a_in` when the second half is in; at that service the block goes to CPU1 as before; the next service (first half of the following block) waits for CPU1, snapshots the block into `a_res2`, writes the record ring (whole block, as before) and the first 64 output frames; the service after writes the other 64. USB playback is added per 64-frame chunk. Reamp's input read and the tuner stay once per 128-frame block. Not yet validated: any behaviour on the pedal (ownership, USB rings' bands, reamp, underruns).
Rollback: the production image is `docs/firmware/PocketX_1006.fwsc` / `BlackBox_1006.fwsc` (SHA-256 in build/SHA256SUMS).

## 10. Hardware test of candidate B (2026-12-03, BlackBox)

### Pre-flash findings
* **This BlackBox runs the effects on CPU0 only.** `secondCore:false` (PING flag 2 = `a_c1`) and the `dsp` table's `cores 1` are the same fact. It stayed false after a cold power cycle on production v106, so this unit never runs CPU1 (docs/WHATS-NEW-v89.md already tests "one BlackBox running on one core"; the fallback is FM1_CPU1_FALLBACK 1). Everything below is therefore **single core**: the DSP runs inline in the I2S interrupt. The CPU1 deadline path of candidate B (bounded `a_collect_by`) was **not exercised**. A unit whose CPU1 runs (a Pocket X?) is needed for the main test.
* Hashes (SHA-256 of BlackBox_1006.fwsc): production v106 `1f7bf5ae8592b4bc98fc84ec26ecafb48ac6123d5721ed6aee0dd1776f2ea800` (identical before and after the candidate edits: the default build is unchanged); candidate IO64 `22561613e5459b9b6a25c2bab2f3cd27c724fd93a277362a6f292fde66d725e3` (`--manifest docs/firmware/io64/manifest.json`; the production manifest refuses it).
* Bounded wait: the first chunk must be written within T minus T/16 of the dispatch (it plays from the next service); a later CPU1 result is not waited for (the chunk repeats the block before, `a_xrun` and the late count rise, the job stays outstanding until the next dispatch's blocking `a_collect`). `fm1_cpu1_wait`'s own timeout is 8 ms, retire and fall back to one core.

### Results (single core)
| Test | A (production v106) | B (IO64) |
|---|---|---|
| Boot, 64-frame DMA halves accepted (`sr_points = 128`), PING, editor, MIDI | yes | yes: the driver took `sr_points = 128` and the engine ran |
| 997 / 440 Hz sine, empty chain: residual, phase deviation | -50.4 dBc, 3.39 mrad, 0 outliers | -50.5 dBc, 3.35 mrad, 0 outliers (no missing, repeated or reversed halves) |
| Round trip, empty chain | 54.840 ms (std 0.000), repeated 54.840 | 54.840 ms (std 0.000) |
| Gig 20 % | 54.691 / 54.774 (A2) / 54.857 (A3) | 54.691 |
| Acoustic 29 (28 %) | 54.794 | 54.794 |
| Acoustic 30 (48 %, OCTAVE) | 64.625 | 64.625 |
| **Ziggy 58 %** | **54.916 (std 0.000), repeated 3 times** | **no output: silence (peak 1e-4) for clicks and sines, in two flashes** |
| USB reamp, Gig, 6 s DI: record ring empty / full, play empty / full | 0 / 0 / 0 / 0, fill 44 to 113 | 0 / 0 / 0 / 0, fill 47 to 115 |
| Reamp capture against the host engine render (compare_render.py) | -45.2 dB | -46.4 dB (the same bands; the DSP is unchanged) |
| Preset-switch storm (80 selects), idempotent save (187 ms), PING after | n/a | 0 late blocks, 0 clips, stacks unchanged |

B single-core produced the same latency as A to the sample (no gain: the model's prediction for inline processing, where A is already 2T), and **B fails on Ziggy**.

### Why Ziggy fails (diagnosis, not yet proved by a second test)
The inline DSP of one 128-frame block takes up to 1.74 ms (peak interrupt 1,739 us on Ziggy, 1,782 us in the preset storm) inside the second-half service. With 64-frame services the next interrupt is due after T/2 = 1.45 ms, so a block costing over 50 % lands the next service on top of the running one; the driver then serves the two half-services together or out of order, `a_role` stops tracking the half-block parity (it is set by `a_block`, consumed by `a_send`), and the output stays on the zeroed `a_res2`. PING's collect-margin extra stays at its "never recorded" value (16383) on Ziggy, which says the role-0 path (the one that snapshots the block) did not run in the last second. Gig, Acoustic 29 and 30 (loads up to 52 % peak, interrupt up to 1.45 ms) work.

### Verdict
Stop criterion met (unsafe deadline behaviour: silence on a preset production plays). **Production v106 was restored** (`op.mjs flash` of the default package, boot and `dsp` reading identical to baseline: Gig 20 %, Ziggy 57 %, 54.857 / 54.916 ms after restore: A/B/A holds). Candidate B is not recommended in this form for a single-core unit; on a single-core unit a 64-frame service rate can only help when the block's DSP fits in T/2, and then a different structure (process at the second-half service and write the first chunk in the same service: 1.5 T instead of 2 T) would recover 1.45 ms, which needs a separate design.

### Not done
CPU1 deadline path and the collect-wait / margin figures (no CPU1 on this unit); load points of 60 %, 78 % and near overload under B beyond Ziggy; dry bypass; the NUX direct loopback; tuner, display responsiveness, scenes, POLY OCTAVE 2 and POG, sustained heavy processing, USB MIDI beyond the editor's own traffic.

## 11. Why CPU1 is off on this BlackBox (2026-12-03)

- The MIDI page said `CORE 2 OFF: UNTIL POWER-OFF` (reason 3, BARRED): `fm1_cpu1_bar` in `.noinit` is set whenever CPU0 crashes while CPU1 runs
  (`fm1_cpu1.h`, `own:`), survives resets and reflashes (build id hardcoded 403), and clears only when the RAM loses power.
- After a real power loss CPU1 starts (`CPU1 1` in the report) and CPU0 crashes 3.7 s, 11.1 s (production v106) and 6.5 s (c1diag) later, vec 1.
  Crash PCs: v106 `01C5FFFE` = the `csync` at the head of `a_collect`'s wait loop (not a boundary effect); c1diag `020067E4` = a load in `tuner_estimate`.
  The exception lands on arbitrary CPU0 instructions, so it is not CPU0's own bug.
- c1diag (`-DOP_C1DIAG=1`, `package-c1diag`): handler called once, branch 2 (no DBG bit, fault count 0, echoes 0), DBG 0, EMU0 0, EMU1 `00000008`,
  job request = complete = 1871, mailbox `rejected` = 2 (CPU1 refused two jobs). Report line "CPU 1" for the handler's core contradicts branch 2 (needs `!cpu`): unresolved.
- Reading: CPU1 runs but misreads shared RAM (the known issue, keremimo/melodee#17, fm1-x0x#10) and the fault reaches CPU0 with no DBG cause, so the
  handler files it as CPU0's own crash. This unit cannot hold two cores. Candidate B's CPU1 path needs another unit.
