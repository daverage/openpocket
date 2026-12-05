# PITCH-QA: the pitch-quality regression harness (PL-1)

Host only: no firmware, no pedal. `tools/research/pitch_qa.c` includes the unmodified engine (`engine/px_dsp.c`) and drives it
on fixed, deterministic fixtures (sines, harmonic notes, dyads, a 4-note chord, staggered onsets, a bass change under a held chord,
hum, silence, a saw, an aliasing sine, and the five bundled loops). It prints one JSON document of metrics; the metric names
and what they measure are documented at the top of the C file. `tools/research/pitch_qa_compare.py` judges two such documents.

Configs: POLY OCTAVE 2 (RANGE 0/25/75), LOWEST OCTAVE HQ (RANGE 0/1/25), POG HQ, WHAMMY (+12, -12, +24), POLY SHIFTER (-12..+12),
and, loops only, POLY OCT FUZZ and BANK ORGAN (the other users of the ERB bank). Not exercised: `hermite()`/`rd_herm` (no config
reaches it today, relevant to PS-4: add a config with the flag when that task starts).

## Use

    tests/pitch_qa.sh                 # this tree against tests/engine/pitch_qa_baseline*.json, PX_RUNS=1 and 0 (also in tests/run_tests.sh)
    tests/pitch_qa.sh REF             # this tree against any commit's engine (same harness source on both sides; REF may predate the harness)
    tests/pitch_qa.sh --update        # rewrite the baselines: only after a change to the sound that was meant, and say so in the commit
    tests/pitch_qa.sh REF -- --bit-exact                         # nothing may change (PL-2, PS-3's non-upshift bypass, WP1)
    tests/pitch_qa.sh REF -- --bit-exact 'poly2*,lowest*,pog*,octfuzz,bank_organ' --perf-tol 10
    tests/pitch_qa.sh REF -- --tol 'lowest_hq*/dy_E2B2_unw_db=40' --config 'lowest*'   # a task's own acceptance figure

Every run builds the harness as the pedal builds the engine (`-fno-builtin -ffp-contract=off`, `firmware/px_math.c`), runs it twice
and fails if the two outputs differ. About 7 s per PX_RUNS setting; REF mode with host time about 25 s per setting.
Exit status of the compare tool: 0 no regression, 1 a metric worse than tolerance (or a bit-exact failure), 2 not comparable
(different sample rate, block, PX_RUNS or harness version; a config or metric missing; a `--config` that selects nothing).

## What counts as worse

Direction comes from the metric's name (`RULES` in the compare tool): unwanted octave, warble (AM), onset/release times, alias,
off-comb and hum are lower-is-better; wanted-octave preservation and the share of chord energy on the shifted partials are
higher-is-better; levels may not move either way; peaks may only not rise; pitch error is judged on its magnitude.
Default tolerance (the PL-1 one): 0.5 dB, 1 ms, 5 % (relative, at least 0.1 point), 1 cent. A better value or one within the
tolerance passes. A task with its own acceptance figure overrides it with `--tol`. RAM figures (engine struct, ERB state, shifter ring,
ERB tables) may not grow unless `--allow-ram-growth`.

Loop hashes (FNV-1a of the output floats) are exact, but only comparable between builds by the same compiler: with different compilers they
are listed "not comparable" and never fail (and `--bit-exact` then exits 2). The committed baselines were made with Apple clang 21; a
gcc 14.2 (linux/amd64, the `openpocket-build` image) run passes all 586 metric checks against them. A default (non bit-exact) run reports a
changed hash but does not fail on it, since a sound-changing task changes it on purpose. `--bit-exact` also holds the metrics to equality;
configs outside its selection are still judged by the tolerances.

## Host time

`--perf FILE` (and `tests/pitch_qa.sh REF`, which repeats it alternately for both sides) records host ns per 64-frame block: the per-block
minimum over 7 passes of the chords and riff loops, then mean / p99 / max. It is a proxy, never a pedal cycle count (register §4.6).
Measured on identical code, mean differs by <= 1.5 % and p99 by <= 6 % between the two sides; max is not meaningful. The PL-2
stopping criterion (10 % on the bank) is therefore resolvable, a 3 % claim is not.

## Maintaining

A new metric needs a rule in `RULES` (otherwise it is listed as "not judged"). A change to a fixture changes every baseline: `--update`,
and treat the commit as a harness change, not an engine change. `tests/test_pitch_qa_compare.py` tests the compare tool's directions,
tolerances, hashes, RAM rule and exit codes on synthetic documents.
