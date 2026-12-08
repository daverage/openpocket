# Effects efficiency audit (2026-12-08, after v105 + WP10 + Range Master)

Every live effect type checked for cost, code it duplicates, how it could use both cores, and memory. One change is made and
verified (section 4); the rest are ranked proposals. Nothing here was flashed or measured on a pedal in this pass.

## 1. How the cost was measured

* Host: `tools/research/level_audit.c` (every live type alone at its default settings over the five bundled loops), Apple M-series,
  `-O2`, best of three runs. "Pedal est." is the host figure times 44 / 3.2, the scale `tools/research/cost_table.py` uses (POLY OCT
  FUZZ = 44 % on a BlackBox). That scale is good only to a factor of two: Newton solvers cost less on the pedal than the host says.
* Pedal: the figures read on a BlackBox (973, WP4, WP10) where they exist. These win over the estimate.
* About 0.25 ms/s (about 3 %) of every row is the chain's fixed overhead, not the effect.

## 2. Where the load is

The heavy types are not "pitch" as such. They are the types built on the **ERB filter bank** (complex band-pass filters at 11.025 kHz,
26 or 36 bands, after two half-band decimators), plus three circuit models solved by Newton iteration. The delay-line pitch shifters
are cheap.

| Group | Types | Host ms/s | Pedal est. | Pedal read |
|---|---|---|---|---|
| ERB bank, POG layout (36 bands) | POLY OCTAVE 2 | 4.09 | 56 % | 63 % (v105) ; 47 % worst on two cores (WP4) |
| | POG OCTAVE HQ | 3.05 | 42 % | |
| | STRINGS / STRINGS OCT, CHOIR PAD / CHOIR OCT, BRASS, PIPE ORGAN, ARCADE (bank synths) | 2.3 to 3.4 (before section 4) | 32 to 46 % | |
| ERB bank, 26 bands | POLY OCT FUZZ | 3.03 | 42 % | 44 % |
| | LOWEST OCTAVE HQ | 1.49 | 20 % | |
| | BANK ORGAN, HAMMOND | 1.66, 2.32 | 23 %, 32 % | |
| Newton circuit solvers | FUZZ FACE (2x rate, 4 nodes) | 4.21 | 58 % | 35 % |
| | RANGE MASTER | 1.60 | 22 % | 12 % (old Rangemaster) |
| | EP BOOST | 1.23 | 17 % | 5 % |
| Time-domain pitch (default from v106) | WHAMMY, PITCH SHIFT | about 0.52 | about 7 % | 30 % mean, 77 % worst peak at +12 (1072) |
| Delay-line pitch | OCTAVER, HARMONIZER, DETUNE | 0.27 to 0.55 | 4 to 8 % | |
| Everything else | MOD (11), EQ (3), DYN (5), FILTER (3), SFX (5), the other BST types, SQ synths, SQUARE SYNTH | 0.25 to 1.06 | 3 to 15 % | |

ACOUSTIC SIM (15 %) and SIGNATURE (12 %) are the only mid-weight types outside these groups. Neither needs work before the bank does.

## 3. Findings per group

### 3.1 ERB bank (POLY OCTAVE 2, POG, LOWEST, bank synths, ORGAN, HAMMOND, OCT FUZZ)

Per bank step (11,025 a second) each band runs a complex biquad (16 multiplies), a power and a fast inverse square root (two Newton
steps), then its voices: the +1 (cos 2a), the -1 (a second inverse root), the -24 (two more), the level followers. 36 bands x 11 k
steps = about 400 k band steps a second, each 40 to 80 flops. The rate chain around it (three 16-tap half-band filters) is already
polyphase and cheap.

* **Duplicated code.** `px_banksyn.h` `bs_bank` repeats `erb_bank_t`'s band recursion and half-phase tracking line for line, and
  `bs_chain` repeats `erb_octaves2`'s 44.1 / 22.05 / 11.025 kHz chain. Three engine states hold a bank (`erb_pitch`, `erb_syn`,
  `ofz.erb`, 2.2 KB each), one per block, so two banks on at once each pay in full. They cannot share work in general (each sees the
  signal at its own place in the chain).
  *Proposal:* one inline `erb_band_step()` and one rate chain with the per-step body as a parameter. No speed gain by itself, but every
  later optimisation (the two-core split, a multirate bank, a vector kernel) then lands once instead of twice.
* **Two cores.** WP4 already splits POLY OCTAVE 2's bands across both cores (critical path -34 %, bit-identical). It covers only
  POLY OCTAVE 2 at CHARACTER 0: POG OCTAVE HQ (CHARACTER > 0), LOWEST OCTAVE HQ (`low_sel` couples each band to the ones below it), the
  bank synths and OCT FUZZ all take the single-core path (`erb_l_eligible`).
  *Proposal, highest value for pitch and synth presets:* extend the band split to `bs_bank` first. Its bands are independent apart from
  the three sums (y, yl, ym), so it is simpler than WP4's case (no gate, no pog_weights). Then OCT FUZZ's bank (plain `erb_bank_t`,
  no POG path). Expected: about the same -30 % critical path that WP4 measured.
* **Multirate bank.** Every band runs at 11.025 kHz. The bands under about 600 Hz (about half of the 36) are narrow enough to run at
  5.5 kHz after one more half-band stage. Estimated saving 25 to 35 % of the bank. This changes the sound slightly (filter warping, a
  little more latency in the low bands) and needs host A/B against the pitch QA baselines and a listening test.
* **Inverse root precision.** `erb_inverse_root` always does two Newton steps. The level followers (`up_env`, `low_env`, the gate's
  envelope) would be fine with one. Small saving (a few %), not bit-exact, needs the pitch QA harness.

### 3.2 Newton circuit models (FUZZ FACE, RANGE MASTER, EP BOOST)

FUZZ FACE solves four node voltages per sample at 2x rate with up to 8 Newton steps (`PXP_FF_MAXIT`), two exponentials per transistor
per step. It is the heaviest type on the host. On the pedal it reads 35 %, because its FPU does this work cheaper than the host
estimate suggests.

* *Proposal:* count the mean iterations on the loops (`-DPXP_FF_COUNT` is already wired). If the mean is above about 2, reuse the
  previous sample's Jacobian for the first step (a chord-Newton step), or tighten the predictor. If it is under 2, the cost is the two
  `pxp_exp_table` calls and the 3x3 solve. Then the remaining option is a precomputed nonlinear table (the DK-method). That is a larger
  change and must be heard.
* RANGE MASTER and EP BOOST use the same solver pattern (`pxp_newton`). Their pedal readings (5 to 12 %) do not justify work now.

### 3.3 Time-domain pitch (PITCH SHIFT and WHAMMY, the default from v106)

v106 makes the WP10 engine the default. POLY SHIFTER and DOWN TUNE are removed, and their presets load as PITCH SHIFT.

* Host mean: about 0.52 ms per second of audio (about 7 % of a core) for PITCH SHIFT or WHAMMY, the same as DETUNE (`docs/pxcost.js`: 7.0 and 7.3).
* Down-shift splice search: about 4.7k MACs per block at worst, roughly 1 to 2 % of a core.
* Up-shift splice search (`ujob`): this is not counted in `macs_blk` yet. It is the likely source of the pedal's 77 % peak at +12, so instrument it next.
* The cost is the splice search (`td_align`), not the voice. A search that lands in one block makes the peak; the mean is fine.
  The functions already run from RAM (`firmware/build.sh`).
* Bug fixed in this pass: the early-splice threshold (`dsoft`) went from 500 to 700. At −2 the low E string had been 16 cents flat,
  and 143 cents flat at −12. It now stays within 2 cents. Mean added delay is 14.2 ms (it was 11.6).

* *Proposal:* spread the up-shift search over two or three blocks (the voice keeps reading the old splice until the new one is ready),
  or hand it to the second core as a job. Either flattens the peak. The mean does not change.

### 3.4 Delay-line pitch (OCTAVER, HARMONIZER, DETUNE)

These cost 5 to 7 %. `ps_voice_run` and the time-domain voice (`td_run`, `td_whammy_run`) both read a delay buffer, but merging
them would be tidying, not a load win. No action.

### 3.5 Everything else

MOD, EQ, DYN, FILTER, SFX and the remaining boosts are biquads and LFOs at 3 to 8 % each. `bq_block2` already runs biquad pairs in one
pass. There are two biquad forms (`bq_run` on `px_bq`, `pog_bq` on a coefficient array) doing the same arithmetic. That is harmless.

## 4. Change made in this pass (verified bit-identical)

`engine/px_banksyn.h` `bs_bank`: the harmonic loop for k = 2..8 used to divide `4600 / fc` for every band on every bank step (about
400 k float divisions a second). It also ran past the voice's last harmonic that had a weight. Now each band's last harmonic is
tabled once per rate, and the loop stops at the lower of that and the voice's last non-zero weight. The skipped steps added nothing,
so the output does not change.

* `tests/equiv.sh` against HEAD plus the uncommitted Range Master edit: **identical, 1040 runs**.
* Host cost, best of three, before and after:

| Type | before | after | change |
|---|---|---|---|
| CHOIR PAD / CHOIR OCT | 3.27 / 3.26 | 2.33 / 2.34 | -29 % |
| PIPE ORGAN | 3.07 | 2.31 | -25 % |
| BRASS | 3.44 | 2.66 | -23 % |
| ARCADE | 2.95 | 2.64 | -10 % |
| STRINGS / STRINGS OCT | 3.21 / 3.21 | 3.11 / 3.12 | -3 % |

  STRINGS uses every harmonic, so it gains only the division. The pedal's divider is slower than the host's, so the pedal gain should
  be at least as large. That is still to be read on a pedal.
* `make wasm` rebuilt `tools/sim/px_engine.wasm` and its `.sources` hash.

## 5. Two cores in general

In the production firmware the whole chain runs on CPU1 while CPU0 takes the interrupt and waits (`firmware/px_audio.h`, `dsp_job`).
WP4's probe measured no contention between the cores (sigma 1.00 to 1.02). CPU0 is the largest unused resource on the unit.

* *Proposal:* a chain pipeline. CPU0 runs the first part of the preset's order for block N+1 while CPU1 runs the rest for block N. It
  costs one 64-frame call of latency (1.45 ms, on top of today's 5.80 ms). It helps every heavy combination (POLY OCTAVE 2 with a bank
  synth, FUZZ FACE with ACOUSTIC SIM), not just one type. The split point is the block boundary nearest half the summed cost, which the
  firmware already measures per block for the shed safeguard (`px_engine_heaviest`). The engine had such stages for the NAM amp
  (`PX_PART_PRE/NAM/POST`) and removed them, so the plumbing is known. This is the largest single gain available. It is new firmware
  work (a work package of its own) and needs the WP7/WP8 timing checks.

## 6. Memory

`px_engine` is 39,024 B (host `sizeof`), of the unit's 98,304 B general RAM (WP8: about 42 KB free).

| Item | Size | Note |
|---|---|---|
| `ps_buf` (pitch delay line) | 8,192 B float | int16 would save 4 KB, but the code says the splice search is sensitive to the last bits: test with `pitch_qa` first |
| `bs.cbuf` (bank synth chorus) | 4,096 B float | int16, as `mod_buf` already is, saves 2 KB; chorus only, low risk |
| `mod_buf` | 4,096 B int16 | already halved (v98) |
| three bank states | 3 x 2,168 B (+ OCT FUZZ's own) | one per block, all needed when both blocks are on |
| WP4 job (`px_wp4_job`) | pool tail | history arrays 6 x 36 x 17 floats, already in the pool tail |

RAM is not the limit now. Do the `cbuf` change if a later feature needs room.

## 7. Recommended order

1. Read the section 4 gain on a pedal (`node tools/op.mjs dsp`, the bank synth presets). No listening needed, because the output is
   bit-identical.
2. Extend the WP4 band split to the bank synths, then OCT FUZZ (section 3.1).
3. Spread or offload WP10's splice search to cut the 77 % peak (section 3.3).
4. Merge `bs_bank` and `erb_bank_t`'s shared band step (section 3.1). Do it before step 5.
5. Multirate bank (section 3.1, changes the sound: host QA, then listening).
6. The chain pipeline across both cores (section 5, its own work package).
7. FUZZ FACE iteration count, then decide (section 3.2).
