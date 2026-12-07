# WP9: lowest-note tracking and isolation (LN-1, LN-2, R1, R2, R4)

Host-only work on LOWEST OCTAVE HQ, on branch `wp9-lowest-note` (base: main a8b570f, the frozen development core, **not** fully release-qualified: `docs/RELEASE-ACCEPTANCE.md`). Nothing is flashed, nothing is pushed. The default build is bit-exact to a8b570f; the candidate is the compile flag `-DPX_LOW_LAYOUT=1`.

## 1. Result in one paragraph

Giving the lowest-note rule its own band layout (same 26 bands, so the same bank cost) and counting the adjacent band at a quarter weight makes LOWEST OCTAVE HQ isolate the lowest note in every host measurement I made: E2/B2 unwanted octave +3.6 dB to -93 dB, wanted octave kept (+0.3 dB), E2 onset 13.8 to 16.7 ms, host cost +5.9 %, and on recorded guitar (GuitarSet, engine output) the lowest note's octave is the loudest candidate in 85.5 % of settled frames against 69.8 % now (7 other take-blocks: +9 to +20 points). **It does not solve weak-fundamental notes (a weak E2 under a strong B2 is still wrong: +8.4 dB), anything below the first band (A1, bass E1/B0), and the level and RANGE-edge behaviour change (section 6).** Hardware measurement and listening are still to do.

## 2. The baselines in the plan did not describe main (read this first)

The plan's "from" figures (-19.3 / -9.9 / -10.0 dB, 14.8 ms, 69.6 %) come from `LOWEST-OCTAVE-BENCH.md`. That bench ran a **v51 research mode** (a resonator pitch tracker driving a mask over the 29-band note-tracker bank `erb_band`; the code, `tools/research/lowest_octave.c`, was deleted in 8848684) and scored the **emitted pitch** of that selector. Main's LOWEST OCTAVE HQ is something else: the 26-band `erb_oband` bank with the cumulative lower-band rule (`low_sel`, v73). The two are not comparable, so no figure below is compared with those numbers. The baseline is re-measured on a8b570f with the PL-1 harness (`tests/pitch_qa.sh` reproduces the committed baseline: 586 metrics, 105 hashes unchanged):

| PL-1 metric, `lowest_hq` (RANGE FULL) | a8b570f | meaning |
|---|---:|---|
| E2/B2 unwanted octave | **+3.65 dB** | power at B2/2 relative to E2/2, 3 s dyad, Hann FFT (lower is better) |
| E2/B2 wanted preserved | +0.61 dB | E2/2 in the dyad relative to E2 alone |
| E2/E3 unwanted | -4.69 dB | (confounded: E3/2 is E2's own 2nd harmonic's octave) |
| E2 onset (50 % RMS) | 13.8 ms | wet only |
| staggered onset / bass change | 52.1 / 68.3 ms | |
| AM single / chord | 3.29 % / 8.65 % | |

Defined for the second target: the **GuitarSet score is redefined for the ERB path** (`tools/research/ln_guitarset.py`): the engine's wet output is analysed (Hann FFT 8192, hop 2048) in frames where the sounding notes are unchanged over the whole window; R = the loudest other note's octave-down (at least 3 semitones above, not an exact octave multiple) relative to the lowest note's octave-down. `correct` = R <= 0 dB, `isolated` = R <= -10 dB. On the same 24 takes the current engine scores **69.8 %** (a coincidence with the bench's 69.6 %: different thing measured). "GuitarSet >= 69.6 %" therefore means here: not below the current engine's own score.

Selection caveat: the parameters were chosen on takes 24-47 (the bench's "held-out" block, so it is no longer held out for this choice); the other seven blocks (offsets 0, 48, 72, 96, 120, 144, 156; 180 takes in all with overlap at 156) were then scored once, not used for choosing.

## 3. What was tried (all in `docs/research/wp9/`)

Mechanism found: with `erb_oband` (60 Hz, then 61 Hz apart) E2 and B2 sit in **adjacent** bands, and the rule leaves the adjacent band out of `below`, so a fifth over a low note cannot be muted. Changes (all behind flags, default off, default build bit-exact):

* LN-1 `PX_LOW_LAYOUT=1`: LOWEST OCTAVE HQ runs on a third layout (`erb_lband`: `ERB_L_BANDS/LOW/S0/SC/WIDTH`), with its RANGE position computed on that layout; the rest of the bank is untouched. Sweeps 1, 2, 4: spacing 12-45 Hz + 3-10 %, width 0.7-1.5 x spacing, first centre 48-64 Hz, 26-28 bands.
* LN-2 (same bank): `LOW_SEL_MIN` (0.1-0.25), `LOW_ADJ_X/W` adjacent band at 0, 0.25, 0.5, `LOW_TRANS_X/T0/T1` ramp 1-2, 1-1.5, 0.75-1.5, 1.5-3 x sel, `LOW_ATTACK/RELEASE` 1.5/50 (shipped), 1/20, 1.5/30 ms. Sweep 3. **(d) hysteresis was not tried** (needs per-band state; the sweep showed a plateau).
* Patent-style comparison (sweep 5), see section 7.

Finding: the finer low end is what matters. Narrow layouts (12-20 Hz + 8-10 %, width 0.7) isolate perfectly but the notes build up slowly (E2 onset 28-49 ms: past the plan's 25 ms kill line); wider bands at 25-35 Hz spacing keep onset at 16-23 ms. LN-2 constants then move isolation and the preserved wanted level, not latency: the transition shape and attack/release made no difference to any metric.

## 4. Winner and numbers (candidate = `-DPX_LOW_LAYOUT=1`; 26 bands, 60 Hz + 30 Hz + 6 %, width 1.3, sel 0.2, adjacent 0.25)

| Owner target | a8b570f | candidate | |
|---|---:|---:|---|
| E2/B2 unwanted octave <= -30 dB | +3.6 | **-93.0** | met (a gate: the upper band is muted to zero on clean synthetic notes) |
| wanted-note loss <= 3 dB | +0.6 | **+0.3** (E2/E3 -0.1) | met |
| E2/E3 unwanted <= -20 dB | -4.7 | **-107.2** | met (confounded pair) |
| E2 onset <= 20 ms | 13.8 | **16.7** | met (+2.9 ms; the 25 ms kill line not reached) |
| host cost <= +30 % | | **+5.9 % mean, +8.4 % p99** per 64-frame block | met (proxy, section 5) |
| GuitarSet not below current engine (69.8 % correct, 24 takes) | 69.8 | **85.5** (isolated 58.5 to 78.5, lost 2.4 to 1.7, median R -17.6 to -28.6 dB) | met on the redefined metric |

Other measurements (same fixtures, PL-1): staggered onset 52.1 to 51.3 ms; bass change under a held chord, new note 68.3 to 51.1 ms, old note 73.3 to 55.7 ms; release 63.4 to 41.0 ms; AM single 3.29 to 3.5 %, chord AM 8.65 to 7.1 %; hum and silence unchanged.

Other GuitarSet blocks (correct %, isolated %), a8b570f to candidate: offset 0: 68.9 to 86.2, 58.0 to 79.5; 48: 71.8 to 92.2, 58.6 to 86.7; 72: 68.4 to 87.6, 56.0 to 81.8; 96: 66.1 to 87.4, 52.0 to 80.1; 120: 85.1 to 94.1, 78.5 to 90.9; 144: 74.9 to 90.0, 63.5 to 85.1; 156: 68.5 to 81.2, 59.5 to 76.0.

LN-2 against LN-1 (same layout, the shipped rule `sel 0.1, adjacent 0`): isolated 73.2 to 78.5 %, 10th-percentile change of the wanted note's level against the current engine -30.6 to -7.8 dB (fewer frames where the wanted note drops out), onset +0.4 ms, change latency equal: it beats LN-1 on two of three and loses none, as the plan asks.

Artefact screen on recorded guitar (`ln_artefacts.py`): peak 0.90 against 1.10; no non-finite samples; 99.9th percentile of the 2.5 ms envelope step 13.4 against 13.8 dB; energy above 400 Hz 0.018 % against 0.009 % (tiny, doubled). No new gain-switching artefact found; **not a listening test**.

Protected effects: `tests/protected.sh --golden` identical at the default AND with the candidate flag (936 + 472 runs: POLY OCTAVE HQ, POLY OCTAVE 2 / POG, OCT FUZZ, the synths, every other block); `tests/pitch_qa.sh` at the default: 0 changed; with the candidate flag only `lowest_hq`, `_r1`, `_r25` change (15 hashes = 3 configs x 5 loops), the 90 other hashes identical. `bash tests/run_tests.sh` passes at the default (exit 0, Playwright skipped); the wasm engine was rebuilt (bytes unchanged, source hash refreshed).

## 5. Cost

* Host (`tests/pitch_qa.sh HEAD`, 7 repeats, a proxy): LOWEST OCTAVE HQ +5.9 % mean / +8.4 % p99 / +9.4 % max; other configs within +-3 % (their code is unchanged, hashes identical: noise). The bank stays at 26 bands; the only added work is one multiply-add per band per bank sample for the adjacent weight and a runtime table choice.
* Target build (compiled, not run): default `openpocket-wp9base.bin` (BlackBox_1053) b5786e32...; candidate `openpocket-wp9ln.bin` (BlackBox_1054) 61f6f377...: image +72 bytes, RAM 56 088 to 57 256 of 98 304 (+1 168 bytes: the third layout's tables), RAM code window 49 332 to 49 328. LOWEST OCTAVE HQ always takes the single-core bank (the two-core path needs `low_sel` = 0), so the WP4 path is untouched.
* **No E3 timing for LOWEST OCTAVE HQ was measured on the pedal**; the host figure is the only cost evidence (WP8's 63.8 % figure is Poly Octaves, a different 36-band path that is unchanged). A pedal timing run needs hardware approval.

## 6. Not solved, and side effects (all of them)

* **Weak fundamentals:** E2 at a quarter amplitude under B2: unwanted +14.5 to +8.4 dB (still wrong); D2/A2 weak +11.2 to +10.4; A1/E2 weak: the wanted note is lost (+9.3 to +83.9 dB; A1 at 55 Hz is under the first band, 60 Hz, and the base was already unusable there). The rule reads a strong second harmonic as the lowest note; the bench's conclusion that this needs harmonic evidence stands. Bass E1 and B0 are not helped (the first band is still 60 Hz).
* E2/G2 (a minor third) -2.5 dB: only partly isolated.
* **Level:** the neck average is unchanged (E2 to E5 mean -0.3 dB, E2 to A3 ripple 6.7 against 6.5 dB p-p) but E2 itself is **+6.7 dB louder** (it sits at a band centre) and individual notes move by up to -12/+8 dB. RANGE 1 is unchanged (+1.0 dB); **RANGE 25 and 50 change by up to +-19 dB on notes next to the cut** (cut edge moves with the layout), and a chord at RANGE 25 is +5.5 dB louder. This needs a level pass by ear on the pedal before use; no trim was applied.
* The candidate keeps the current tone of the octave only as far as the host tests can say; no listening was done.
* LN-2 (d) hysteresis, bass DI (`BASS-DI-BENCH.md` fixtures need the retired tool), real-playing latency and converter latency: not measured.

## 7. R1, R2, R4

**R1 (patents): PARTIAL.** US 12,236,927 B2 was fetched from Google Patents: the first ~40k of ~130k characters verbatim, the rest as a model-extracted summary (so the transfer function is not verified verbatim). EP 3 929 910 was not read. What it states: 33 band-pass filters, centres from 55 Hz (A1) to 2217 Hz, passband one semitone either side of the centre (derived Q about 8.6 at 55 Hz); each band's "individual total" is the running sum of **all** lower bands including the adjacent one at full weight; the gain is 1.0 for ratio (sum below / own level) up to 0.75, falls to 0 at 1.0 (summary; shape not confirmed); level measurement, time constants, hysteresis and sample rate are not stated. Against this repo: the adjacent band is excluded here (the plan's diagnosis); the patent's bands are about 2 semitones apart (6.7 Hz at 55 Hz), several times finer than any layout above.

**R2 (prior work):** the bench's resonator selector, shared-bank mask and HQ halving are retired and their numbers do not carry to the ERB path (section 2). Sweep 5 reproduced the patent's rule and geometry in this bank (33 bands, 55 Hz, 12.25 % apart, ratio 0.75-1.0, adjacent weight 1): isolation is better still (GuitarSet correct 90.6 %, the weak-fundamental dyads isolated: -94 dB) but the **E2 onset is 55-75 ms and bass changes take about 200 ms**, far past the target. With the patent's narrow Q the 11 kHz biquad bank is too slow; the candidate here trades the weak-fundamental cases for the latency. Whether the patent's own latency is acceptable is not known (no time constants stated).

**R4 (IP): BLOCKED, counsel needed. This is not an IP clearance and not legal advice.** Notes for counsel only: the repo's rule (cumulative lower-band level compared with a band's own level, full output below a threshold, faded to zero above, per band octave-down by phase halving) is the same concept the code comments attribute to EP 3 929 910 (v73, `px_erb.h`); the candidate changes the layout and the weights but keeps the concept. Differences (IIR complex bands at 11 kHz, adjacent weight 0.25, ratio thresholds, 26 bands) are facts, not a conclusion on infringement or validity. Claims of both patents and the EP/US family status have not been reviewed.

## 8. Reproduce

```sh
bash tests/pitch_qa.sh                                       # default: identical to the committed baseline
CC="cc -DPX_LOW_LAYOUT=1" sh tests/protected.sh --golden     # candidate: protected effects identical
cc -O2 -w -fno-builtin -ffp-contract=off -DPX_RUNS=1 -Iengine tools/research/ln_render.c firmware/px_math.c -lm -o build/ln_render_base
python3 -I tools/research/ln_sweep.py base= cand='-DPX_LOW_LAYOUT=1' --guitarset 24      # PL-1 metrics + GuitarSet, side by side
python3 -I tools/research/ln_sweep.py --file docs/research/wp9/sets3.txt --guitarset 24   # a sweep (sets1..5)
python3 -I tools/research/ln_levels.py build/ln/render_cand build/ln_render_base --range 0 # level over the neck
python3 -I tools/research/ln_artefacts.py build/ln/render_cand build/ln_render_base
```
GuitarSet is read from `build/guitarset` (or `$GUITARSET`; found at `~/Documents/GitHub/openpocket/build/guitarset`). The sweep tables are `docs/research/wp9/sweep*.txt` (`sets*.txt` are the flag sets that produced them; rank with `ln_rank.py`/`ln_rank_levels.py`, run from the repo root on the json written by `ln_sweep.py --json`).

## 9. Next steps (nothing started)

1. Owner reads this and decides. No hardware step is requested yet.
2. If wanted: (a) E3 timing of LOWEST OCTAVE HQ, candidate against default, and a by-ear A/B on the pedal (needs approval; images built: BlackBox_1053 default twin, BlackBox_1054 candidate); (b) level pass for E2 and RANGE edges; (c) a harmonic-evidence step for weak fundamentals (its own package: the rule cannot see them).
