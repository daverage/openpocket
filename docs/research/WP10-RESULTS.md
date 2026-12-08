# WP10 results (host, 2026-12-08; not hardware)

Conditions: 80 Hz input high-pass, synthetic E2/B2/E3 chords, GuitarSet 4 takes ("real wanted" = share of energy on the shifted partials; identity ceiling 74.5 %). Lower AM is better; higher wanted is better. Cost is host us per 64-sample block net of idle (relative; POLY SHIFTER = 26 % on the pedal). Onset = mean onset latency of the shifted note.

## Engines
* **poly**: POLY SHIFTER (comparator). **td**: W=2048, L=768, cl=512, js=4, omax=1200, Hermite, refine, onset reset (onth 20), mode 2 (spread search with tracking). **sp**: N=2048, hop 1024, 47-tap half-band, 22.05 kHz internal rate.

## Chords (synthetic), pitch error / chord AM % / wanted %
| st | poly | td | sp |
|---|---|---|---|
| -1 | | -0.1 / 8.7 / 93.0 | -0.1 / 9.2 / 92.7 |
| -2 | 0.2 / 23.2 / 90.8 | 0.1 / ~10 / ~93 | 0.2 / 11.8 / 92.2 |
| -3 | | 0.1 / 11.7 / 92.8 | 0.0 / 11.5 / 92.2 |
| -5 | -0.5 / 30.2 / 70.8 | ~0 / ~15.5 / ~93 | -0.3 / 14.6 / 92.2 |
| -7 | | -0.1 / 21.6 / 92.1 | -0.4 / 17.7 / 91.2 |
| -12 | 6.0 / 50.2 / 54.1 | 0.1 / 36.6 / 92.1 (W=2048; W=1536 gave -30 cents) | 0.6 / 30.4 / 91.9 |
| +7 | 3.4 / 33.9 / 71.4 | 1.0 / 2.2 / 94.1 | 0.0 / 2.9 / 93.7 |
| +12 | -2.5 / 41.4 / 58.4 | 1.2 / 1.0 / 94.7 | 0.0 / 2.0 / 94.1 |

## Real guitar (GuitarSet), wanted %
| st | poly | td | sp |
|---|---|---|---|
| -1 | | 75.8 | 71.2 |
| -2 | 75.6 | ~73.5 | 70.3 |
| -3 | | 73.2 | 68.9 |
| -5 | 70.3 | ~70.5 | 67.7 |
| -7 | | 70.1 | 65.5 |
| -12 | 58.4 | 63.3 | 60.7 |
| +7 | 74.1 | 77.4 | 75.3 |
| +12 | 69.7 | 65.5 | 76.9 |

## Latency, transients, cost
| | poly | td | sp N=2048 |
|---|---|---|---|
| onset latency mean / max (ms) | 0.8-1.2 / 13-16 | 0.3-0.7 (up: <0) / 1.2-5 | 9 / 90-100 |
| noise burst latency (ms) | 8-19 | 0.7-2.2 | ~90 |
| rise ratio vs dry | 4-5 | 1.2-2.0 | ~11 |
| host cost per block (mean) | 0.43-0.46 us | 0.18-0.29 down, 0.7-1.1 up +7/+12 | 0.72 (hop 1024), 1.75 (hop 512) |

## Findings
1. **Time domain wins down-shifts and latency.** td is within ~1-3 points of the ideal chord AM at -1..-5 st, onset < 1 ms, cost below POLY SHIFTER; W=1536 fails at -12 (pitch -30 cents), W=2048 fixes it. td is the Drop Tune engine. Remaining weakness: -7/-12 chord AM (21/37 %) and up-shifts cost ~2.5-4x more search work.
2. **Spectral wins chords on up-shifts and real material at +12**, and is accurate on pitch. Its price is latency: a window of ~93 ms is needed to resolve E2+B2 (N=1024 gives chord wanted 62-69 %, AM 25-36 %; N=2048 gives 92 %, AM 11 %). The delay is ~2N external samples, ~90 ms; attacks are smeared (rise ratio ~11).
3. **Spectral cost levers**: hop N/2 instead of N/4 costs about 2 points of AM but saves ~30 %; a 47-tap half-band instead of 95 saves ~25 %. Peak count, cubic vs nearest interpolation make no measurable difference to quality or cost. With both: 0.72 us/block mean, i.e. ~1.7x POLY SHIFTER in mean cost, but each frame is a 16-block job (needs spreading; worst synchronous block ~20 us host).
4. **RAM**: the sp prototype state is ~100 KB (all float, N=2048-sized); the pedal has ~41 KB free. An optimised layout (shared work buffers, int16 rings, window from a table) is estimated at 50-60 KB; reaching 41 KB probably needs a second decimation stage (N=1024 at 11.025 kHz, same time resolution) with limited bandwidth. td needs a 4096-sample ring (16 KB float, 8 KB int16).
5. **Bug fixed**: sp inverse real FFT had a wrong twiddle product (levels were halved); bypass identity is now exact; lock-off identity residual 3 %.
6. Phase locking is essential for sp (lock=0: 100+ cents error).

## Not done / caveats
* Not measured on hardware; host cost is only a ratio. Worst-case job scheduling for sp not yet modelled. td `aa=1` shows no measurable effect on the alias probe at +7/+12 (HF unchanged): the up-shift guard is unproven. Mode-transition (PL-4) test and Whammy sharing not done. No listening was done by me.
* The old chord AM "ideal floor" is 7.7 % (-2) and 12.2 % (-5) for the synthetic chord.

## Update 2 (2026-12-08, host)
* **Defect fixed in the time-domain engine (spread search, mode 2).** At -11 st (and -4 st on a pure sine) the pitch was 15 and 3 cents flat: the tracking stage searched only +-16 samples around the last offset, the best candidate sat on the window's edge (offset 99, the lowest allowed) 15.6 samples (7.8 % of a 220 Hz period) from the true alignment, and the quality gate (correlation >= last full search - 0.1) still passed, so every splice slipped by that amount. A tracked result is now accepted only if its peak is inside the window, otherwise the full coarse/fine search runs. -11 st: -16.4 -> -1.0 cents on plucks, +0.1 cents on a sine; -12..-1 st unchanged within 0.1 point of chord AM; cost +0.01-0.03 us per block.
* **Time-domain RAM**: ring 4096 floats (16 KB) gives results identical to the 8192 ring used earlier.
* **Peak-lobe synthesis level check** (synthetic E2/B2 and E3/B3 plucks with a 8 ms noise pick, -5 st): output level of the sustain relative to the input 0.99 (lobe) against 0.82 (region move); energy in the first 30 ms after the pick 0.55 against 0.74. The lobe version holds level better but removes more of the pick: a transient/attack path is needed before it is used.
* **Drop Tune is in the engine** behind `-DPX_DROPTUNE` (new type id `PX_PIT_DROPTUNE`, appended before `PX_PIT_COUNT`; the default build has no new id and is bit-identical: protected golden 936 runs identical). Controls: SHIFT 0..-12 st (default -2), FINE +-50 cents, MIX (default 100, fully wet). Both pitch paths (PX_RUNS 1 and 0). `tests/engine/droptune_test.c`: a 220 Hz sine lands within 10 cents at every shift 0..-12, chord -2/-5: shifted partials 77/75 % of the wet energy against 6/35 % original, pluck onset follows the input by 1.4 ms, bounded at every knob extreme, silence stays silent.
* Blind level-matched listening files (host renders of three real GuitarSet clips at -2 and -5 st: POLY SHIFTER, DROP TUNE, spectral peak-lobe; the key is in `key.json`): `tools/research/wp10/ps_listen.py`, output `build/wp10-listen/` (not committed). The spectral candidate carries its ~93 ms delay, so it can be told apart by the lag.
