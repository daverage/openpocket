# WP10 plan: original Drop Tune (time domain) and Pro Pitch Shift (spectral, polyphonic)

Branch `wp10-pitch-shift` (worktree `openpocket-wp10`, off main a8b570f). Independent of WP9 (branch `wp9-lowest-note`, unchanged). Nothing is flashed, pushed or merged; every flash, default change, merge or push needs the owner's approval.

## 1. Owner decisions (2026-12-08, final)

1. The UltraRig Normal/High research informs **original** OpenPocket DSP at the level of ideas: adaptive delay line, coarse-to-fine correlation search, spectral peak analysis and reconstruction, phase continuity, fractional-bin interpolation, FFT workspace management, workload spreading, artefact-free mode transitions. **No code, structure or coefficient tables are copied or paraphrased from the analysis** (clean-room). The IP review stays outstanding; the reverse engineering is not reopened.
2. **Drop Tune** is a NEW, separately selectable effect with a NEW type ID (the retired `PX_PIT_DROP` is never reused; the new ID is appended before `PX_PIT_COUNT`): low-latency polyphonic downward shift, natural tone, transient preservation, chord integrity, fully wet by default. It shares an engine with other pitch effects where practical.
3. **Pro Pitch Shift** is a genuinely polyphonic, high-quality spectral engine. Neither family is assumed better: the choice is by measurement. Two complementary engines: low-latency time domain (Drop Tune, possibly WHAMMY) and spectral (Pro Pitch Shift). POLY SHIFTER stays as the comparator.
4. Complete PS-2/PS-3/PS-4, reconcile PS-5 with the spectral engine. Broader shared-engine consolidation waits until after WP11.

## 2. Method

Host-first. `tools/research/wp10/ps_lab.c` renders an engine in 64-sample blocks (the frozen dual-core period, 1451 us) and times each block; `ps_bench.py` applies the 80 Hz input high-pass (also run without), feeds synthetic plucks, chords, strums, a noise burst and an alias probe plus GuitarSet takes (`--real N`), and reports pitch error, amplitude modulation (detrended), share of energy on the wanted partials, HF loss, harmonic deviation, onset and burst latency, rise ratio and host cost (idle overhead removed). Host cost is a relative proxy only; POLY SHIFTER measured 26 % on the pedal.

## 3. Steps

| Step | Content | Status |
|---|---|---|
| A | Harness and POLY SHIFTER/WHAMMY baselines | done (WP10-RESULTS.md) |
| B | Time-domain engine `engine/wp10/px_tdshift.h`: voices with raised-cosine crossfade, Hermite taps, onset reset, normalised-correlation splice alignment, spread coarse/fine search with tracking | prototype measured; Drop Tune candidate |
| C | Spectral engine `engine/wp10/px_spshift.h`: half-band to 22.05 kHz, STFT, peak picking, partial tracking with its own synthesis phase, region move by cubic fractional interpolation | prototype measured; RAM and latency open |
| D | Selection, scheduling model (job spread over blocks), dry-mediated transition (PL-4), integration as default-off new IDs, golden/regression tests | open |
| E | Hardware (only with approval): E3 timing, 10-minute soak, blind level-matched files | not started |

## 4. Acceptance (draft, owner to confirm)

Pitch error < 2 cents for -1..-7 st; chord AM within 3 points of the ideal floor; onset <= 5 ms (Drop Tune); worst block < POLY SHIFTER x 3 with job spreading; E3 service < 92 % of the period; default build bit-exact when flags are off (`tests/run_tests.sh`, `tests/protected.sh --golden`, `tests/pitch_qa.sh`).

## 5. Open questions for the owner

1. Is ~90 ms algorithmic latency acceptable for Pro Pitch Shift (spectral, N = 2048)? Resolving E2+B2 needs a ~93 ms window; a smaller window fails on chords (see results).
2. RAM: the spectral prototype is ~100 KB; the pedal has ~41 KB free. Accept a lower internal rate / reduced buffers, or does Pro Pitch Shift need the RAM budget revisited?
3. IP review status, before any UltraRig-derived structure beyond ideas is used.
