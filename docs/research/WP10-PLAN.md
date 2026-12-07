# WP10 plan: original Drop Tune and Pro Pitch Shift algorithms (PREPARATION ONLY, nothing implemented)

Branch `wp10-pitch-shift`, off main a8b570f. Independent of WP9: no WP10 file is shared with `engine/px_erb.h` (the bank) except through a later rebase if WP9 is merged. Nothing is flashed, pushed or merged. This plan is a draft for the owner: the scope below is from the owner's WP10 instruction; no earlier WP10 document exists in the repo.

## 1. Scope (owner instruction)

* Original **Drop Tune** and **Pro Pitch Shift** algorithms for OpenPocket, informed by the UltraRig **Normal** and **High** mode research, built from the DSP primitives that already exist (delay-line two-tap shifter, `ps_align` splice search, `hermite()`, ERB bank, the VoiceEnvelopeTracker).
* **Shared-engine consolidation is deferred until after WP11.** WP10 adds no new shared engine and does not restructure the bank or the shifter for sharing.
* `PX_PIT_DROP` is a retired type id (kept for saved presets, never reused). Drop Tune ships as a new appended type or as a mode of POLY SHIFTER (`PX_PIT_POLYSHIFT`, which already does drop-tune/capo): decide in step 2; never renumber.

## 2. Clean-room rule (needs the owner's confirmation)

The UltraRig material in `research-private/` (`architecture.md`, `d5-high-aux-path.md`, ...) is **static analysis of a third-party firmware binary**. "Original" is taken to mean: the new algorithms are written from published DSP principles and **measured behaviour targets** (latency, artefact levels, cost), not from the structure or constants of the disassembly. Concretely: findings are used as a behavioural reference (what Normal and High do for the player, how a mode change is made, how the cost is scheduled), the code is not derived from the listings, and the design notes cite the principle, not the address. This also goes to counsel together with WP9's R1/R4 (the analysis itself is not cleared by this plan).

## 3. What the research gives (behavioural, from `d5-high-aux-path.md` and the pitch plan)

* Normal is the same family as OpenPocket's shifter (time domain, period-steered read position, delay-line ring). High is an FFT/spectral path with its own state; no concurrent hybrid, no signal-dependent switching; a **mode change goes through the dry signal** (about 8 chunks), one algorithm at a time.
* Transferable ideas: (a) bounded, spread per-block cost for the splice search; (b) a dry-mediated transition when the mode or algorithm changes (PL-4); (c) a period tracker to steer the read position (the repo's `ps_align` does this by search instead).

## 4. Work packages (each host-first, accepted on the PL-1 harness; hardware only after approval)

| Step | Content | Existing plan item | Accept (draft; owner to confirm numbers) |
|---|---|---|---|
| 0 | Baselines of POLY SHIFTER/WHAMMY on a8b570f with `tests/pitch_qa.sh` and a drop-tune chord set (-1..-7 semitones): splice click, AM/beating, onset, HF loss, cost. Prerequisite from the plan: a config that reaches `hermite()` | PL-1, PS-4 prerequisite | numbers recorded, default build unchanged |
| 1 | **Drop Tune algorithm** (time domain): window policy per shift, Hermite taps, splice search spread over the block, up-shift/low-pass guard where ratio > 1 | PS-2, PS-3, PS-4 | chord AM down >= 2 dB at -2 and -5 st; onset smear <= 5 ms; worst-block cycles down >= 50 % |
| 2 | **Pro Pitch Shift** (higher quality, a flagged mode: candidates are a longer-window time-domain shifter with period-locked splices; a bank-domain polyphonic variant only if step 1 leaves chord artefacts above an agreed threshold) | PS-5 (conditional) | beat step 1 on the chord set; cost <= 2x POLY SHIFTER; onset <= 15 ms; otherwise killed |
| 3 | Transition policy: dry-mediated switch between the old and new algorithm or mode | PL-4 | step <= -40 dBFS relative on all transitions |
| 4 | Integration: type id appended (never reused), preset/UI/MIDI name tables, protected-effects golden for every other block | | default build bit-exact where the flag is off; `tests/run_tests.sh` 0; `tests/protected.sh --golden` identical |
| 5 | Hardware (only with the owner's approval, as WP9): E3 timing, 10-minute soak, blind level-matched files | | no late block, service < 92 % of the period |

## 5. Constraints carried from WP8/WP9

Default builds stay bit-exact unless the owner flips a flag; no pushes; every flash needs approval; level differences are matched before listening and only justified fixes are made; the engine's global input high-pass (80 Hz default) must be modelled in any host measurement (a WP9 finding); the E3 service limit is 92 % of the 1451 us period; WP9's LOWEST OCTAVE HQ always takes the single-core bank, so WP10 costs are compared against that heavy case where chains combine.

## 6. Open questions for the owner

1. Is the clean-room rule in section 2 what "original" means here?
2. Drop Tune: a new type (appended id) or a mode of POLY SHIFTER?
3. Pro Pitch Shift: is the target a monophonic-quality shifter for single notes, or polyphonic (chords)? This decides whether step 2 stays in the time domain.
4. Acceptance numbers in section 4 are drafts from the earlier plan.
