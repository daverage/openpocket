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

## Update 3 (2026-12-08, host): lean Pro Pitch Shift engine and the spectral engine's niche
* **Lobe window bug fixed**: sinc(d)/(1-d^2) is 0/0 at d = +-1 (a shifted peak exactly on a bin, i.e. exact octaves), which made the lobe option output NaN at +12; the limit 0.5 is used. After the fix +12 (octave up) on real guitar: spectral lobe 79.4 % wanted, region move 76.9 %, time domain 65.4 % (69.0 % with W=3000 at 1.8 us), POLY SHIFTER 69.7 %. Chord AM at +12: lobe 1.1 %.
* **Selection so far**: time domain (Drop Tune) for -1..-12 (and +7, where it matches the spectral engine on real material with ~0 latency); spectral (Pro Pitch Shift) for upward shifts, especially the octave up on real playing, at ~100 ms latency. The time-domain up-shift guard (2nd-order low-pass, aa=1) works but is weak: 13 kHz alias probe -2.9 -> -11.2 dB at +12; it does not change the real-guitar score.
* **`engine/wp10/px_spro.h`**: firmware-shaped spectral engine: one in-place spectrum buffer (real FFT as a 1024-point complex FFT plus a split stage), quarter-wave twiddles, input ring supplied by the caller (the engine's existing 2048-float `ps_buf`), peak-lobe synthesis only, frame job in 16 steps (two per 64-sample call). RAM: 25.9 KB of its own (+ the shared 8 KB ring) against about 41 KB free; no frame skipped or late on the test loops. Quality matches the prototype within 0.1 point of chord AM and ~1.5 points of real wanted (e.g. +12: 78.2 vs 79.4). Mean cost 0.62 us per block (host proxy, net of idle) against 0.68 for the prototype. Latency 2 x (2048 + 320) + 94 = about 4830 samples = 110 ms (the job's room, SPR_J, is 320 internal samples).
* **Open**: the worst block is the size of two FFT steps (host 44 us raw; mean 3.4 us raw): a 1-stage step granularity (or the hardware FFT, 36 us for a real 1024) and a longer job room trade latency for a flatter load; PL-4 transition; attack path for the lobe synthesis (pick energy 0.55 against 0.74); wiring into the engine as `PX_PIT_PROPITCH`.
* **Provenance** (for the open-source release; all published methods, no UltraRig material): half-band decimation/interpolation (Kaiser-windowed sinc); real FFT via a half-length complex FFT with a split stage (any DSP text); Hann window; peak picking and parabolic interpolation on the log magnitude (Serra, SMS); frequency from the phase advance between frames (Flanagan and Golden phase vocoder; Laroche and Dolson 1999 for the peak/region treatment); per-partial phase continuity (identity phase locking idea of Laroche and Dolson); window-spectrum lobe synthesis (Rodet and Depalle, inverse-FFT additive synthesis, 1992); overlap-add. Time-domain engine: delay-line pitch shifting with raised-cosine crossfades, waveform-similarity (SOLA) alignment by normalised correlation (Roucos and Wilgus 1985), cubic Hermite interpolation, a first-difference-power onset detector. A patent search on these techniques has not been done; counsel review stays open.

## Update 4: PRO PITCH SHIFT in the engine (default-off)

- `PX_PIT_PROPITCH` (new id after `PX_PIT_DROPTUNE`; built only with `-DPX_DROPTUNE -DPX_PROPITCH`, the header refuses the second without the first so the ids cannot shift). Engine: `engine/wp10/px_spro.h`; its input ring is the engine's existing `ps_buf`; own state 25.9 KB inside `px_engine` (flag only).
- Controls: SHIFT -12..+12 semitones (default +12), FINE +-50 cents, MIX (default 100, fully wet). A MIX under 100 mixes the early dry with the ~110 ms late wet (an echo-like blend; no dry-alignment delay: the ring holds only 46 ms).
- Frame job advances 2 steps per 64 external samples in both pitch paths (`pitch_run` and the sample path); the job restarts clean whenever the type is selected again.
- `tests/engine/propitch_test.c` (both pitch paths, wired into `run_tests.sh`): 220 Hz sine within 10 cents at -12, -7, -5, -1, 0, +1, +5, +7, +12 (measured within 0.5 cent); chord at +7 / -5 lands on the shifted partials; pluck latency 88.8 ms (limit 60..160); bounded at every knob; silent on silence.
- Default build untouched: protected golden 936 runs identical, pitch_qa 0 changes (both run modes), `px_engine.wasm` byte-identical (only `.sources` hash updated), `tests/run_tests.sh` exit 0.
- Still open: attack path for the lobe synthesis, finer step granularity / FFT backend, firmware RAM/E3 timing with both flags, catalogue/editor entries.

### Firmware build with `-DPX_DROPTUNE -DPX_PROPITCH` (build only, nothing flashed)

- The engine headers now build with the pedal's minimal math (`engine/wp10/px_wp10_math.h`: floor and atan2 from textbook identities; `pow`/`cos` replaced by `expf`/`cosf`); host tests unchanged (same numbers).
- `OP_CHANNEL=wp10test OP_DSP_EXTRA='-DPX_DROPTUNE -DPX_PROPITCH' sh firmware/build.sh` links: image 258 164 B (default 247 524 B, +10.6 KB flash); data pool left 149.5 KB (default 192.2 KB: both engines' state is 42.7 KB, 16 KB of it Drop Tune's ring); RAM-code window free 31.1 KB (default 36.7 KB; the RAM code grows 5.6 KB). Everything fits with room.
- Not yet measured: block time on the pedal (E3 with these flags), for which the build must be flashed (owner approval needed).

## Update 5: owner's hardware verdict, Pro Pitch Shift moved to the time-domain engine (2026-12-08)

- Flashed BlackBox_1060 (Drop Tune + the spectral Pro Pitch Shift): the owner found ~110 ms "far too much" and praised Drop Tune's speed. **Pro Pitch Shift is now the Drop Tune time-domain engine** (same configuration, `aa=1`, the up-shift low-pass re-set whenever SHIFT changes); `px_spro.h` stays in the repo as research and is no longer included by the engine (the 26 KB state is gone: pool left 175 KB with both effects). Test: sines within 1 cent at -12..+12, wet onset 1.4 ms after the input's.
- **Audio-path code in RAM (a build finding):** the time-domain engine's `td_start`, `td_job_run`, `td_align` were linking into flash (the audio path runs from RAM, `firmware/build.sh` RAM_DSP, so a flash fetch goes through the cache both cores share). They are now in the RAM list (no effect on the default build: the names are not in its object). With that, Drop Tune's worst block on the pedal went from 127 % to 19 % (a chord loop, `shedwatch`).
- **Up-shifts spiked on the pedal:** at +7 and +12 the search for the next voice is one synchronous correlation (host worst block 12-22 us against 1.5 us for a down-shift, whose search is spread over the lead), giving 622-796 late blocks in 14 s. The up-shift search now has its own, lighter parameters (`ucl` 128, `ujs` 8, `ucs` 16, `uomax` 600: host worst block 5.6 us, real-guitar +7 / +12 wanted 79 / 78 %, no worse than the full search).
- **Second core and a power cycle:** the late blocks made the firmware retire the second core (`fm1_cpu1_bar`, in `.noinit` RAM: it survives a flash and a warm reboot, a power cycle clears it). After that every image reads "second core OFF" and the single core is overloaded; any run that follows a late-block run needs the pedal unplugged first.

## Update 6: the second core fault, and the up-shift wobble (hardware, 2026-12-08)

- **Second-core fault (BlackBox_1063 to 1068 read "CORE 2 OFF: FAULT").** An E7 image that records the fault pc showed core 2 faulting at the first instruction after the stack allocation of `erb_octaves2` (the deepest path: `px_engine_part` 1720 B, `pitch_run` 364 B, `lowest_pitch_run`, `erb_octaves2` 188 B). Core 2's stack is 2816 B and the default build is close to it; inlining `td_sample` made `pitch_run`'s frame 400 B (+36), enough to hit the stack guard even with a preset that never uses the effect. Fix: `td_sample` and the whole per-block run (`td_run`) are separate non-inlined functions, so `pitch_run`'s frame is the default build's 364 B (checked in the disassembly, `pi32v2isa objdump`). Lesson: any change that grows `pitch_run`, `px_engine_part` or `erb_octaves2` frames needs its frames read from the disassembly; the second core's fault leaves it off until a power-off (the flag survives a flash).
- **Up-shift wobble.** The light synchronous search (`ucl` 128) made chords and high strings wobble: 18-27 % amplitude modulation of the shifted partials at +7 / +12 (the full search 1-9 % at +7). A synchronous full search spikes the worst block (24 us host, late blocks on the pedal). The up-shift now has a spread search (`td_ujob_run`: the same three stages as `td_align`, 256 samples of lead, the new voice spawned at the delay the match implies) and its own crossfade length `uL` 384: chord and high-note modulation about 2 % on average (max 8-9 %) at +7 and +12, real guitar (GuitarSet) wanted 80.2 / 80.0 / 80.2 % at +5 / +7 / +12 (the old octave-up 55.7 %), worst block 6.7 us (host).
- **Pedal, BlackBox_1072 (chord loop, `shedwatch`, 14 s each):** second core ON, 0 late blocks, no shed, no bypass. Pro Pitch Shift +12: max load 30 %, worst peak 77 %; +7: 23 % / 77 %; +2: 20 % / 76 %; -5 and -12: 15 % / 30-43 %; Drop Tune -2: 15 % / 19 %, -12: 15 % / 42 %. The up-shift peak (77 % of the period) is the margin to watch; the E3 stop rule (92 %) has not been measured on an E3 image.

**Naming (owner, 2026-12-08): the effect shown here as Drop Tune is called DOWN TUNE** (the menu name in `T_PITCH`). The code names (`PX_PIT_DROPTUNE`, `-DPX_DROPTUNE`, `droptune_test`) are unchanged so that nothing else moves; the retired `PX_PIT_DROP` id keeps its old "Drop Tune" name.

**Update 7 (owner request, 2026-12-08): DOWN TUNE's SHIFT is -12..+12 st.** Same engine and configuration as before, no other change (no up-shift anti-alias filter, no uL crossfade, default knob = -2 st = 42). Host bench (synthetic, hpf 80): +2/+7/+12 st land within 0.5 cents, hf_db -60.7/-59.2/-40.2 (Pro Pitch with aa: -49.7/-72.9/-40.9); the +12 case is the one where the missing anti-alias filter shows (hf share equal on this synthetic set, to be judged by ear). Pedal load not yet measured.

**Update 8 (owner decision, 2026-12-08): PRO PITCH SHIFT replaces POLY SHIFTER and DOWN TUNE in the WP10 build; WHAMMY runs on its engine.** Owner: the low notes match DOWN TUNE and the upper register is much better. With -DPX_PROPITCH, POLY SHIFTER (id 6) and DOWN TUNE (id 10) are tombstones (ids kept); the default build is unchanged (protected golden identical, wasm byte-identical). WHAMMY keeps SHIFT +-24 / MIX / GLIDE and the near-unison feather, on PRO PITCH SHIFT's time-domain voice with an anti-alias filter that follows max(ratio, target). Host: sine within 3 cents at -24..+24 on both pitch paths; beyond +-12 the host bench shows far more AM/wander (+24: AM ~30 %), pedal load beyond +-12 not yet measured (build 1074, not flashed). Also fixed: the Bluetooth sample path applied the pitch trim twice for the td effects.

**Update 9 (owner feedback, 2026-12-08): WHAMMY above +12 sounded bad, and the wandering delay is a problem.**
- **Up-shifts beyond +12.** A single stage is unreliable above about +14 st: on the synthetic chords the shifted partials' AM ranged 0.1 % to 48 % with the splice settings (the splice interval beats against the chord), no setting was robust. WHAMMY now runs up-shifts as two identical stages in series (stage 1 up to +12 st, stage 2 the rest, one anti-alias filter each): +14/+17/+20/+24 chord AM 0.7/0.4/0.2/0.2 % (single stage 0.7/38/32/30 %), wanted 95-96 %. Down-shifts stay a single stage (the cascade made -17/-24 worse: wanted 84/69 % against 91/94 %). Cost: stage 2 doubles the up-shift work (host 1.6 us -> 3.0 us at +24); pedal load beyond +12 is not yet measured.
- **Outcome: WHAMMY is limited to +-12 st.** On BlackBox_1075 (the cascade) the pedal had late blocks beyond +12 (+17: 144 late, +24: 428, peak load 127 %), so the cascade is not shipped. The SHIFT knob spans -12..+12 under `PX_PROPITCH`; the second stage, `dt2` and the idle/relax logic are removed from the engine. The cascade (`casc=1`, `s2*` options, `td_relaxed`/`td_relax`/`td_feed`) stays in `px_tdshift.h` as research only.
- **Delay.** A down-shift voice's delay grows from the start of the window to its end (2048 samples) before the splice: on a real take at -2 st the mean delay was 22.6 ms and over 30 ms for 32 % of the time (the onset reset hides it only on strong plucks). Down-shifts now splice early (similarity-triggered, standard SOLA practice): a search starts when the delay passes `dsoft` 500 samples, the voice jumps back by at least `lmin` 250 samples, and the splice is taken if the best match correlates at least `cthr` 0.85 (else retry after `rehold` 128 samples; the splice at the end of the window stays forced). Mean delay 12.3 ms, over 30 ms for 1 %; real-guitar matching 77.5 % (78.6 % before), AM unchanged; worst block per sample unchanged (the budget is per sample), mean host time 1.3-1.6x. Without the `lmin` bound the best match is the voice itself (correlation 1.0 at lag 0): the splice then does nothing. Applied to PRO PITCH SHIFT and WHAMMY, not to the retired DOWN TUNE. Up-shifts were not changed.
- Not reproduced on the host: the "bit-crushing" remark on DOWN TUNE (sustained notes -51 dB off-partial, -90 dB above 5 kHz).
