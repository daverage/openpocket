# WP5: block overhead, PL-2, O5 (compiler optimisation)

Branch `wp5-block-overhead`, off main 9768e56 (WP4 merged with `OP_WP4_ERB` / `PX_WP4_ERB` default 0).
Date of the hardware A/B: 2026-12-06/07. **Status: accepted as complete by the owner (2026-12-07); the master register is updated; no further WP5 experiments and no production merge.** Nothing in this work changes the production firmware.

## Recommendation (definitive)

| Item | Decision | Why |
|---|---|---|
| PL-0 (O1 half-band/ERB rep/unroll, O2 skip mute/fade on steady blocks), PL-1 harness, E3 timing | **already in main, keep** | WP1 hardware A/B: combined job time -6.57 %, Studio Clean 174.8 -> 152.1 us. Nothing left to do. |
| PL-2 (band-outer ERB bank) | **reject** | Host proxy: bit-identical, but -7.7..-9.0 % on 4 of 5 configurations and +7.5 % on one; the plan's stop rule (< 10 %) is not met; on chip WP4's total work grew +12 %, the opposite of the proxy's premise. |
| O5: DSP (`px_dsp.c`) at -O3 instead of -O2 | **reject as a production default; keep the build override** | Single-core, measured on chip: Studio Clean -1.2 %, Ziggy -0.25 %, Poly Fuzz -0.5 %, Poly Octaves +0.1 % (no gain on the heaviest preset). Costs +3.9 KB flash and +3.0 KB of the RAM code window, and the compiler's -O3 code is not proven bit-identical on the target. Only with WP4 concurrency does it show a real, still small, gain (-1.6 % on the Poly Octaves critical path). WP4 is off in production, so there is nothing to retain it for today. Revisit only if WP4 is ever promoted: then -O3 is a candidate, behind its own parity and soak. |
| O5: firmware (`openpocket.c`) at -O2 instead of -Os | **reject** | No gain (0.2..0.5 % *slower* than -Os on all four presets), +25 KB flash (image 268,952 B, past 256 KiB), and the image came up with the wrong package identity (see 3.3). |
| Fixed per-block cost | **no change made**; the measured split is below, with candidate items | The fixed part is ~57 to 64 us (about 2 % of the 2,902 us block period, the upper figure including the instrumentation) and is constant across presets; it is only visible on light presets. Not worth a code change on its own; no audible or load-relevant benefit on the presets that matter. |
| Build overrides `OP_DSP_OPT` / `OP_FW_OPT`, `package-env`, `OP_E3_SPLIT` + `PX_PHASES` | **keep on the branch as research tooling** | Default-neutral: flag-off plain and E3 builds are byte-identical to main (27ac21d2401fb49e, 820fe5ba8b07dba8). |

Not done, and not claimed: WP4 stays "merged with the flag off, not fully production-qualified". Its WP8 open items (full 60 min soak, cold starts 2+3, parameter extremes, bypass/transitions, listening, hardware helper recovery) are unchanged by this work.

## 1. What already existed

- PL-0 = O1 + O2, in main since WP1; E3 per-service timing (`firmware/px_e3.h`, `tools/research/e3/e3dump.mjs`); PL-1 harness `tests/pitch_qa.sh`.
- No new SDK audit, memory redesign, shared-engine consolidation or accelerator investigation was done. Poly Fuzz was not given concurrency.

## 2. PL-2 (host proxy, `tools/research/wp5/pl2_proxy.c`)

Run: `cc -O2 -fno-builtin -ffp-contract=off -DPX_WP4_ERB=1 -Iengine tools/research/wp5/pl2_proxy.c firmware/px_math.c -lm`.
Output bit-identical to WP4's kernel run serially. Time -7.7..-9.0 % on 4 of 5 configurations, +7.5 % on one. Below the 10 % stop rule, so not adopted and not tried on chip.

## 3. O5 (compiler optimisation)

### 3.1 Static
- DSP -O3 changes only three RAM functions: `drive_buffer` 4,164 -> 6,246 B, `px_engine_part` +764 B, `pitch_run` +258 B. All other hot kernels are the same size.
- Host: -O2 vs -O3, all 852 `tests/equiv.sh` runs identical (semantics preserved on the host compiler).

| Image | Flash image | RAM code | RAM-code window free | RAM data |
|---|---|---|---|---|
| E3 baseline (1007 / 1029) | 243,864 / 243,872 B | 45,184 | 40,824 of 86,016 | 57,172 of 98,304 |
| DSP -O3 (1030) | 247,760 (+3,888) | 48,148 (+2,964) | 37,856 | 57,172 |
| firmware -O2 (1031) | 268,952 (+25,080) | 45,260 (+76) | 40,744 | 57,172 |
| E3 split (1032) | 244,944 | 46,248 | 39,760 | 57,508 |
| WP4 (1018) | 249,688 | 50,908 | 35,096 | – |
| -O3 + WP4 (1033) | 254,000 (+4,312) | 54,288 (+3,380) | 31,720 | – |

Image 1029 is the same source as E3 1007 with a different channel/version label (an 8-byte difference): rebuilding with channel `e3`, version 107 on this branch reproduces 820fe5ba8b07dba8 byte for byte. It was a same-toolchain label control and was not flashed; A1 vs A2 (1007 twice) is the repeatability floor.

### 3.2 On chip (BlackBox, reamp stimulus over USB, RAM only, a fresh flash per state, ~90 s per preset, 0 late blocks everywhere, `xrun 0` and the second core up after every state)

Job time per block, mean us (C1_RUN; with WP4 Poly Octaves it is the CPU0 critical path C0_ENC + C0_DEC, helper W_MAKE in brackets). Order of states: A1 1007, S 1032, O3a 1030, FO2 1031, A2 1007, O3b 1030, B1 1018, O3W4 1033, B2 1018.

| Preset | 1007 (A1 / A2) | -O3 1030 (a / b) | fw -O2 1031 | WP4 1018 (B1 / B2) | -O3 + WP4 1033 |
|---|---|---|---|---|---|
| Studio Clean | 150.82 / 150.81 | 149.01 / 149.01 | 151.08 | 151.80 / 151.80 | 149.80 |
| Ziggy | 1679.90 / 1680.94 | 1677.19 / 1675.40 | 1689.07 | 1689.28 / 1693.25 | 1686.61 |
| Poly Fuzz | 1234.70 / 1236.20 | 1228.31 / 1230.30 | 1239.83 | 1246.68 / 1246.04 | 1232.30 |
| Poly Octaves | 2080.64 / 2081.60 | 2083.00 / 2083.22 | 2085.82 | 1491.70 / 1491.77 (W_MAKE 1375.0) | 1467.22 (W_MAKE 1350.3) |

**Measurement boundaries (WP4 comparisons).** The figure 1,376 us (WP4 documents; W_MAKE here 1,375.0 us) is the *helper's* processing time on CPU1, not the block's cost. The block's critical path with WP4 on Poly Octaves is the CPU0 time, C0_ENC + C0_DEC = 1,491.7 us (1018) and 1,467.2 us (1033); this is the figure to use for comparisons of WP4 against the single-core 2,081 us and between WP4 variants. Helper time is reported only as a secondary figure. Worst-window load is likewise taken from CPU0.

Effects (means of the repeated states):
- DSP -O3 vs 1007: Studio Clean -1.80 us (-1.2 %), Ziggy -4.1 (-0.25 %), Poly Fuzz -6.2 (-0.50 %), Poly Octaves +2.1 (+0.10 %). The A1/A2 floor is 0.0..1.5 us and O3a/O3b 0.0..2.0 us, so the Studio Clean and Poly Fuzz gains are real but small and the Poly Octaves difference is noise.
- firmware -O2 vs 1007: +0.27 (+0.2 %), +8.7 (+0.5 %), +4.4 (+0.35 %), +4.7 (+0.2 %): no gain, slightly worse.
- -O3 on top of WP4 (1033 vs 1018): Studio Clean -2.0 (-1.3 %), Ziggy -4.7 (-0.3 %), Poly Fuzz -14.1 (-1.1 %), Poly Octaves critical path 1491.7 -> 1467.2 (-24.5 us, -1.64 %), CPU0 worst window 51.3 % -> 50.4 %, helper W_MAKE -1.8 %. This is the only place where -O3 gives a measurable gain, and WP4 is off in production.
- Worst case, single core, Poly Octaves: worst-window load 72.1 / 71.9 % (1007), 71.9 / 71.9 % (-O3), 72.0 % (-O2 firmware). No change.
- WP4 vs 1007 on presets WP4 does not accelerate: +0.7..0.9 % job time (Studio Clean +1.0 us, Ziggy +10.9 us, Poly Fuzz +10.9 us). Poly Octaves: 2081 -> 1492 us (-28 %), 71.9 % -> 51.3 % worst-window load. Late blocks 0, CPU1 up, no abort rule hit.
- Clock, voltage, regulator and watchdog settings were not touched: the branch diff against main is `build.sh` (optimisation overrides), the engine's `PX_PHASES` probe, the E3 split probe (`px_audio.h`, `px_e3.h`) and research tools.

### 3.3 Anomaly: the firmware -O2 image reported the wrong identity
After flashing 1031 (firmware at -O2) the flash tool aborted: "After restart, expected BlackBox_1031. The last reply was BlackBox_103". The pedal was alive (second core on, load 21 %, `xrun 0`) and answered MIDI, but identified as `PocketX_9131`, i.e. the build's unpatched default product string (`OP_PRODUCT` in `firmware/px_usb.h`), not the package identity that `tools/pxpkg.py` writes. -Os (all other images) and DSP -O3 patched correctly. The cause was not investigated (no extra experiments). The image was measured as it ran and was then replaced by 1007 with a normal flash. This is a behaviour change caused by the optimisation level alone, which is a further reason to reject firmware -O2 and to keep -Os.

### 3.4 Parity
- Host: 852 runs of `tests/equiv.sh`, -O2 vs -O3, all identical.
- On chip: bit-exactness cannot be read through the USB reamp (the capture is not sample-locked; even 1007 against 1007 does not null). Captures of Ziggy and Studio Clean (17 s, aligned on the dry channel) with `tools/research/wp4/ab_audio.py`: the effects-channel difference RMS is -30.5 dBFS (1007 vs 1007), -30.9 (1007 vs -O3), -30.7 (1007 vs fw -O2) on Ziggy, and -27.1 / -27.0 / -27.2 on Studio Clean; band-level differences are within +-1 dB (40-80 Hz, 10-20 kHz noisier) as in the 1007-vs-1007 floor, and impulse counts match the floor (Studio Clean 601/672 floor, 610/626 for -O3, 607/702 for fw -O2). So no difference is detectable above the floor; this is not a proof of bit-exactness. Poly Fuzz and Poly Octaves are not repeatable through the USB reamp and were not compared.
- Bit-exactness of -O3 on the target compiler rests on the host result plus the same compiler semantics and is **not proven on chip**, which is part of why it is not adopted.

## 4. Where the fixed per-block cost goes (`OP_E3_SPLIT` image 1032, Studio Clean)

Mean us per 128-sample block. **These phase times include the split instrumentation's own cost**: the split image costs 6.9 us more per block than 1007 in total (157.7 against 150.8), spread over its timer reads, so the true fixed cost is about 57 to 64 us, not an exact 64:

| Phase | us | Notes |
|---|---|---|
| P_PRE (order and trims) | 6.2 | |
| P_IN (DC block, global high-pass, hum, suppressor, triode) | 22.2 (Poly Fuzz 22.2, Ziggy 377, Poly Octaves 22.2) | |
| P_BLK (the blocks' loop) | 84.6 | the effect chain proper: 54 % of Studio Clean's job |
| P_POST (global EQ, output DC, gain, limiter, soft limiter) | 23.7 | constant for every preset |
| S_OUT (output conversion in the firmware) | 18.7 | constant |
| S_COMMIT + S_LOAD | 0.7 | |
| rest | ~1.7 | job pick/turn, timer reads |

So up to ~64 us per block (about 57 us after the probe cost; P_PRE + P_IN + P_POST + S_OUT, 2.2 % of the 2,902 us period) is independent of the preset; it dominates only on near-empty presets (Studio Clean 5 % load). The only candidates, if this ever matters, are P_POST's per-sample branches and P_IN's DC/hum loops (fusing them with the neighbouring loops). Each would need a bit-exact proof and a hardware A/B, and would cut at most ~20 us (< 0.7 % of the period). Not done.

## 5. Reproduce

- Builds: `node tools/op.mjs package-env OP_CHANNEL=wp5o3 OP_TEST_VERSION=130 OP_DSP_OPT=-O3 "OP_DSP_EXTRA='-DOP_E3=1'"` (fw: `OP_FW_OPT=-O2`; split: `-DOP_E3=1 -DOP_E3_SPLIT=1 -DPX_PHASES=1`; WP4: `-DOP_WP4_ERB=1`).
- Hardware: `sh tools/research/wp5/abba5.sh OUTDIR STIM.wav E3DIR WP4DIR` (E3DIR / WP4DIR hold the 1007 and 1018 packages and manifests). `SKIP=label,..` and `NOFLASH=label` resume after an abort; `CAP=1` states also record the parity captures.
- The pedal was restored to production BlackBox_1006 afterwards: the 52 presets are byte-identical to the backup, the global settings and the state hash (8f67af111f9c6dad) are unchanged, the second core is up.

## 6. Open items (not part of WP5)

- WP4 open items for WP8 (see `WP4-ACCEPTANCE.md`).
- Why fw -O2 misses the package-identity patch: closed by the owner, not to be investigated further.
- Fixed-cost items in section 4, only if a very light preset's load ever becomes relevant.
