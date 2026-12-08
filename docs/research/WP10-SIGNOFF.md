# WP10 sign-off: PRO PITCH SHIFT and the time-domain WHAMMY

Branch `wp10-pitch-shift`, head `564448e` plus this note. Status: **ready for the owner's sign-off; nothing is merged, pushed, or made default.**

## What was delivered

| Item | State |
|---|---|
| **PRO PITCH SHIFT** (`PX_PIT_PROPITCH`, id 11) | SHIFT -12..+12 st, FINE +-50 cents, MIX. Time-domain voice (`engine/wp10/px_tdshift.h`), no added latency (wet onset 1.4 ms after the input's). Up-shifts have an anti-alias low-pass and a spread alignment search with its own crossfade. |
| **WHAMMY on the same engine** | Same controls (SHIFT now -12..+12 st, MIX, GLIDE) and the near-unison feather; the anti-alias filter follows the larger of the ratio and its target. |
| **DOWN TUNE** (`PX_PIT_DROPTUNE`, id 10) | Built, measured and hardware-approved ("tracking superb"), then **retired in the Pro Pitch build** by the owner's decision (Pro Pitch's low notes are identical, its upper register is better). Menu name was DROP TUNE, renamed DOWN TUNE. Its SHIFT range was widened to -12..+12 as an experiment before retirement. |
| **POLY SHIFTER** (id 6) | Retired in the Pro Pitch build (tombstone, id kept). |
| Spectral engine `px_spro.h` | Dropped from the engine (about 110 ms latency, rejected by the owner); kept in the repo as research. |

All of it exists only with `-DPX_DROPTUNE -DPX_PROPITCH` (default-off). **The default build, its protected golden output and the wasm are unchanged** (protected: identical to the stored hashes, 936 + 472 runs; wasm binary byte-identical, only its sources hash was regenerated).

## Owner decisions this sign-off rests on

1. No latency above a few ms: the spectral design was rejected at about 110 ms.
2. Pro Pitch is the best of the three (hardware listening): kept; DOWN TUNE and POLY SHIFTER removed from the WP10 build.
3. WHAMMY is to be built on this engine, keeping its controls (answered: "keep controls, swap engine").
4. The removal stays on the WP10 branch; no default-build change without a further approval.
5. Open-source clean: the code is original, standard techniques only (delay line read at a different rate, raised-cosine overlap-add, normalised-correlation alignment, Hermite interpolation). **Lowest-note tracking (WP9) stays parked** (Roland EP3929910B1 concern), which is why DOWN TUNE shifts the whole signal rather than only the low E.

## Verification

- **Host tests (all pass, `tests/run_tests.sh` exit 0):** `droptune_test`, `propitch_test`, `whammy_td_test` on both pitch paths (PX_RUNS 1 and 0). Sines within about 1 cent at -12..+12 (Pro Pitch, Down Tune) and within 3 cents at -12..+12 (Whammy); SHIFT 0 and MIX 0 dry (same as the stock build); sweep finite and bounded; silence in, silence out; attack 1.4 ms late.
- **Stack safety (second core, 2816 B):** `pitch_run` frame is 364 B (the default build's), checked in the disassembly for the shipped build; `td_run` 8 B, `td_whammy_run` 28 B, `td_sample` 32 B. All three run from RAM (`firmware/build.sh` list).
- **Pedal, BlackBox_1072 (Pro Pitch, chord loop, 14 s each):** second core ON, 0 late blocks, no shed. +12: max load 30 %, worst peak 77 %; +7: 23 % / 77 %; Down Tune -2: 15 % / 19 %.
- **Pedal, BlackBox_1076 (WHAMMY +-12, merged head):** flashed 2026-12-08; reports BlackBox_1076 v176, 0 xruns, load 35-37 % idle. The second core came up OFF after the flash (known: a flash can bar it until a 30 s USB unplug), so the WHAMMY load check (+12/-5/-12, want 0 late and +12 peak near 77 %) is **not yet done**.
- **Pedal, BlackBox_1074 (this branch's head code):** flashed, reports second core ON, 0 xruns (idle 11 %, 32 % at one reading). The owner has not reported a listening verdict on WHAMMY at 1074.

## Known limits (not defects of this sign-off, but worth knowing)

- **Variable delay.** A time-domain shifter reads a delay line whose delay wanders between splices (mean about 12 ms after the early splice, up to about 46 ms worst case). The onset reset hides it on strong plucks; a soft attack or a decaying tail can lag the input by up to that. This is the design's limit and the reason the owner measured it as "good enough".
- **WHAMMY is limited to +-12 st.** Beyond +-12 a single stage degrades on host (at +24 the AM of the shifted partials is about 30 % against about 1 % at +12). A two-stage cascade fixed the quality on host (AM 0.2-0.4 %) but BlackBox_1075 had late blocks on the pedal (+17: 144, +24: 428, peak 127 %), so it is research only (`px_tdshift.h`, lab `casc=1`).
- **Digital / "bit-crushing" sound on DOWN TUNE (owner remark, closed by the owner as fine).** Not reproduced on the host: sustained low-E, A and E3 notes at -2 st show about -51 dB off-partial energy, about -90 dB above 5 kHz, and no level step at a splice. A hardware capture through the USB reamp was contaminated by a dry path and proved nothing. No engine change was made.
- **Peak load.** The up-shift peak (77 % of the block period) is the margin to watch; the E3 stop rule (92 %) was **not** measured on an E3 timing image.

## Not done (left open on purpose)

- E3 timing image (`-DOP_E3=1` with the WP10 flags) to read the 92 % stop rule.
- Catalogue, editor and docs entries for the effects (`docs/pxcost.js`, the editor).
- MASTER-REGISTER W10 rows (research-private).
- A listening verdict on WHAMMY +-12 (BlackBox_1076) and its pedal load check.
- Any default-build change: retiring POLY SHIFTER everywhere, making Pro Pitch a normal effect, regenerating the protected golden.
- DOWN TUNE restricted to the low E only (needs lowest-note tracking: IP review first).

## Operating notes

- Pedal currently runs the research image **BlackBox_1074**; the known-good image is **BlackBox_1006**. The owner decides when to restore it. Slot 30 holds a RAM-only Pro Pitch preset until it is reselected.
- A firmware change that grows `pitch_run`, `px_engine_part` or `erb_octaves2` frames must have its frames re-read from the disassembly (`python3 -m pi32v2isa objdump -d -mcpu=r3 firmware/build/openpocket.elf`). A core-2 fault survives a flash; only a 30 s USB unplug clears it.
- Do not add `docs/firmware/wp10/` or `firmware/*.bin` to Git.

## Sign-off

| | |
|---|---|
| Delivered and verified as above | Claude (engineering), 2026-12-08 |
| Accepted by | ______________________ (owner) |
| Date | ______________________ |
| Decision on default build / merge | ______________________ |
