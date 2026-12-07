# WP9: lowest-note tracking and isolation (LN-1, LN-2, R1, R2, R4)

Work on LOWEST OCTAVE HQ, on branch `wp9-lowest-note` (base: main a8b570f, the frozen development core, **not** fully release-qualified: `docs/RELEASE-ACCEPTANCE.md`). Sections 1-8 are the host work; **section 9 is the hardware validation (2026-12-07)**. Nothing is pushed or merged. The default build is bit-exact to a8b570f; the candidate is the compile flag `-DPX_LOW_LAYOUT=1`. Technical acceptance only: the patent review is outstanding (section 7) and nothing here is legal clearance.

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
* Pedal timing (E3 twins, section 9.2): LOWEST OCTAVE HQ alone is a single-core service of about 430 us (30 % of the 1451 us period); the candidate adds about 9 us (+2 %).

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

## 9. Hardware validation (BlackBox, USB reamp bench; 2026-12-07)

Images (all flashed with the owner's approval; the E3 timing twins were flashed on the WP8 precedent): BlackBox_1053 default, 1054 candidate (production flags), 1055 default + `-DOP_E3=1`, 1056 candidate + `-DOP_E3=1`. The known-good BlackBox_1006 was restored afterwards: slot 26, global (tuner 440, hpf 80, eq 0, lim 0), USB audio, presets hash 8f67af111f9c6dad and the `preset_backup.mjs` file byte-identical to the one taken before; the register dump differs only in load 20 -> 21 % and the boot counter. Evidence: `research-private/evidence/wp9-hw/` (S0 pre, S1 1055, S2 1056, S3 1053, S4 1054, restore-*, listen/). Method: the stimuli in `evidence/wp9-hw/stim` (0.5 s notes E2..E5, five dyads, four GuitarSet takes) go through the USB reamp into a RAM-only LOWEST OCTAVE HQ preset (`tools/research/wp9/lowset.mjs`); left = effects, right = the dry input, recorded by `sounddevice` at 24 bit; `hw_analyse.py` aligns from the dry channel and divides the wet level by the dry channel's gain (the reamp path is about -7 dB), so hardware and host levels are comparable.

### 9.1 The host model needed the global input high-pass (a correction to sections 4 and 6)

The pedal's stored global has `hpf` 80 Hz; the host renders in sections 1-8 had **no** input high-pass. With a 2nd-order 80 Hz high-pass on the host stimulus the base dyads match the hardware to 0.1 dB (E2B2 5.6, E2B2w 16.6, E2E3 -2.0, E2G2 1.0 dB) and the candidate's E2G2 matches too (5.1). `hw_analyse.py` now models it (`--hpf`, default 80). Consequence: **E2/G2 (a minor third) is not isolated by the candidate on hardware at the default global** (+1.0 base, +5.1 candidate); without the high-pass the host gives -10.7, and even a 40 Hz high-pass (0.3 dB at E2) flips it to +4.1: **the rule is on a knife edge for adjacent-band dyads**. The other dyads and the GuitarSet figure are not affected the same way (below).

### 9.2 Load, timing, stability

E3 timing (60 s per row, `chords.wav` looped; C1_RUN is the single-core DSP service; period 1451 us; windowed mean / worst window; 0 late blocks and 0 over-limit in every row of both images):

| config | default 1055 | candidate 1056 |
|---|---|---|
| slot 18 (Poly Octaves) as stored, no LOWEST | 198 / 350 us | 203 / 347 us |
| LOWEST OCTAVE HQ alone (RANGE 0) | 426 / 461 us (29 %) | 435 / 470 us (30 %) |
| slot 18 chain + LOWEST, RANGE 0 | 447 / 462 us (31 %) | 456 / 470 us (31 %) |
| ... RANGE 1 / 25 / 50 / 100 | 430 / 448 / 427 / 448 | 437 / 452 / 433 / 456 us (worst window 477 us = 33 %) |
| slot 8 (Poly Fuzz) with LOWEST in place of its pitch block | 1053 / 1054 us (73 %) | 1060 / 1058 us (73 %) |
| slot 8 as stored | 631 / 634 us | |
| slot 28 (Ziggy) with LOWEST in place of its pitch block | 747 / 751 us | 755 / 753 us |
| slot 28 as stored | 856 / 852 us | |

The candidate costs +9 us (+2 %) over the default at the same chain. LOWEST OCTAVE HQ is a **heavy** block: it always takes the single-core bank, so it runs the whole bank on CPU1 (about 430 us alone, 30 %), where the stored presets' pitch blocks (e.g. Poly Octaves) use the two-core split (CPU1 198 us plus CPU0 encode 744 us), so the 'as stored' rows are not like-for-like with the LOWEST rows. The heaviest chain tried, slot 8 with LOWEST, reaches 73 % of the period (WP8 stop rule: 92 %); no late block anywhere. The largest single service seen was 1315 us (91 % of the period) in a run that was already in the counter when the slot-28 run started (the E3 maximum is cumulative since boot; it appears after a preset switch and is the same in the as-stored runs, so it is not attributed to LOWEST). Not done: the deliberate overload (shed) stress.

Stability on the production images (`soak.sh`; reamp playing `chords.wav`; `shedwatch.mjs` read only; LOWEST in the full slot 18 chain, RAM only): **1054 (candidate): 600 s at RANGE 0 load 32-33 %, peak 35 %, then 120 s each at RANGE 1, 50, 100 (load 32-33 %, peak 33 %)**; **1053 (default): 120 s at RANGE 0 (load 31 %, peak 34 %), 60 s each at RANGE 1, 50, 100**. Every run: late 0, no shed, no bypass, second core on at the start and the end, xrun 0. The production images match their timing twins on the audio (per-note level mean difference -0.2 / +0.1 dB, sd 1.2 / 1.5 dB = the repeat noise of section 9.4).

### 9.3 Isolation on hardware (RANGE 0, with the high-pass)

| | default | candidate | host prediction (with high-pass) |
|---|---|---|---|
| E2B2 unwanted - wanted, dB | +5.6 | **-57.1** (the capture's floor; the host says -96) | +5.6 / -96 |
| E2B2 weak (quarter amplitude E2) | +16.6 | +10.1 | +16.6 / +10.0 |
| E2E3 | -2.0 | **-67.4** | -2.0 / -110 |
| E2G2 | +1.0 | **+5.1 (not isolated, 4 dB worse than default)** | +1.0 / +5.1 |
| D2A2 weak | +15.7 | +14.6 (unsolved) | +17.7 / +16.4 |
| GuitarSet engine output, lowest note correct (183 frames) | 66.1 % | **85.8 %** | 66.7 % / 85.8 % |
| ... isolated by 10 dB | 55.7 % | 79.2 % | 55.7 % / 79.8 % |
| median R, dB | -15.0 | -24.3 | -15.1 / -24.5 |

So the host result is confirmed on the pedal for the cases the layout was built for (a clean E2 under B2 or E3, and real guitar), and the known failures (weak fundamentals, the minor third) stay as listed in section 6. The weak-fundamental limitation remains a known issue; no trivial fix exists (the rule cannot see a weak fundamental).

### 9.4 Level and RANGE on hardware (notes E2..E5, level in dB re the input, hardware/host with the high-pass)

* RANGE 0 and 100 (identical on the host): hardware minus host, mean +0.9 / +0.4 dB (candidate), +0.5 / +0.9 (default); sd 1.1 / 2.0 (candidate), 0.8 / 1.0 (default); no note beyond 5.2 dB.
* **E2: default +4.1 dB, candidate +11.0 dB, so +6.9 dB (host +6.7).** The mean over F#2..E5 is unchanged: +7.7 dB default, +7.6 dB candidate (RANGE 0), so a global trim is not justified. Relative to that mean E2 moves from -3.6 dB (default) to +3.4 dB (candidate): the same size in the other direction, inside the note-to-note spread each image already has (default 0.3 to 10.8 dB, candidate 3.9 to 12.5 dB for F#2..E5). **Decision: no compensation.** A trim for E2 would have to be a per-band gain in the layout, which is a voicing change that would also move B2; the owner's rule is to compensate only justified differences, and this one is a re-balance, not a regression. E2..A3 ripple: 8.0 default against 6.5 candidate at RANGE 0 (8.3 / 8.7 at RANGE 100).
* **Repeatability:** the same note differs between two nominally identical hardware runs (RANGE 0 against 100) with sd 1.0 dB (default) and **2.2 dB (candidate)**, up to 3.4 / **6.2 dB** (3 / 12 notes beyond 2 dB). The host reproduces this with input perturbations far below the noise floor (-90 dBFS noise or a one-sample shift: sd 1.1-1.6 dB default, 1.8-2.1 dB candidate, up to 5.4 dB): the shifted partials of neighbouring bands interfere and the sum depends on their phase. It is a property of the algorithm, not of the hardware, and the candidate has more of it. Not judged audible or not by me.
* RANGE 1: matches the host (candidate hardware minus host, sd 0.1 dB); default and candidate per-note levels agree within 2 dB, neck mean -23.6 / -23.7 dB.
* **RANGE 25 and 50: the cut region is unchanged in kind and not resolved per note.** Within about six semitones of the cut the notes alternate between in and out by up to 20-25 dB in **both** images, on the host and on the hardware; which individual note is in differs between hardware and host (sd of the per-note difference 10 dB, default 4.6 / 9.8, candidate 10.1 / 9.8: the notes sit on the edge, the hardware's converter clock and noise decide). Neck means differ from the default by +2.2 dB (RANGE 25) and -1.4 dB (RANGE 50). The edge notes cannot be predicted per note, hardware or host.

### 9.5 Listening

Blind, level-matched pairs from the two twin captures (same stimulus, same RANGE; each pair matched to the same RMS over the excerpt; X/Y order random): `research-private/evidence/wp9-hw/listen/` (`*_WET_*` the octave alone, `*_MIX_*` dry + octave 1:1; items: E2 to E3 notes, a fifth over low E, a bass change under a chord, two GuitarSet comping excerpts). The key `listen-KEY.json` was not opened by me. **No listening was done by me; the by-ear verdict (tone, onset, artefacts, E2 level) is the owner's.**

### 9.6 Protected effects

Unchanged by construction and by test: the default build is bit-exact to a8b570f (host `tests/protected.sh --golden` for the default and for `-DPX_LOW_LAYOUT=1`, see section 8); the stored presets' hash is unchanged after every stage and after the restore; slots 8, 18 and 28 as stored ran with the same loads on both images.

### 9.7 What was not done

One BlackBox; USB reamp bench (a recording through the pedal's input, not a guitar with its pickup load); no cold starts, footswitch or bypass re-engage, no Bluetooth use, no shed/overload stress, no 60-minute soak (10 min by the owner's decision), no Pocket X, no listening by me, no player-level latency measurement. The WP8 open items stay open: by-ear, bypass re-engage shed against 1050, Bluetooth, M15 latency (-2.90 ms is derived, not measured), Pocket X qualification, Stage C 372 MHz parked, one unexplained transient preset-hash read.

## 10. Recommendation and next steps

1. **Adopt the candidate as the LOWEST OCTAVE HQ layout, subject to the owner's listening and legal go-ahead** (technical acceptance: isolation confirmed on the pedal, +2 % DSP cost, no late blocks, soaks clean, defaults and protected effects unchanged). Flip `PX_LOW_LAYOUT` to 1 on this branch only after the owner has heard X/Y and agrees, then rebuild the images and the checks in section 8; **merge locally only on the owner's go**. Nothing is pushed.
2. Patent review stays OUTSTANDING (R1 partial, R4 blocked, counsel): technical acceptance is **not** legal clearance and the layout change should not ship before counsel has seen section 7.
3. Known issues to carry: weak fundamentals, the E2/G2 minor third (knife edge; at the default hpf 80 it is not isolated), RANGE 25/50 edge notes, higher per-note sensitivity (sd 2.2 dB), E2 +6.9 dB.
