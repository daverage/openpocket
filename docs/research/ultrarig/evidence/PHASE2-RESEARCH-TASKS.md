# Phase 2 research tasks: UltraRig and OpenPocket pitch processing

## Purpose and status

Phase 2 consists of the two workstreams below. This file records their scope, methodology, constraints, validation requirements, and deliverables. It is a task specification, not a report of completed Phase 2 results. No production algorithm is changed by this plan. Implementation, comparative experiments, and device deployment remain subject to the gates below.

The shared objective is to learn from UltraRig Alpha 14's engineering and independently identify improvements for OpenPocket. Do not reuse UltraRig proprietary code or reproduce its firmware. Evaluate measured audio quality and engineering trade-offs rather than assuming UltraRig is better or treating clock speed and accelerator throughput as success by themselves.

## Workstream A — UltraRig Alpha 14 reverse-engineering mission

### Objective

Reverse engineer UltraRig Alpha 14 to understand its DSP quality, pitch-processing performance, and computational efficiency on the M-VAVE BlackBox. Use the findings to identify independently implementable OpenPocket improvements to audio/DSP quality, pitch shifting/tracking, latency, CPU and RAM use, firmware footprint, processing speed, hardware utilisation, and real-time reliability.

### A1. DSP algorithms

Investigate UltraRig's actual signal-processing algorithms, particularly its high-quality pitch effects. Establish:

- Pitch-shifting algorithm families and processing stages.
- Time-domain versus frequency-domain processing.
- Pitch detection and polyphonic processing methods.
- Window sizes, overlap factors, hop sizes, interpolation, and resampling.
- Phase handling/coherence, transient preservation, spectral leakage, filtering, and reconstruction.
- Sample-rate conversion and multirate processing.
- Algorithmic latency, numerical precision, and scaling.

Compare the findings with OpenPocket's current algorithms and identify techniques that could improve quality, tracking, responsiveness, or efficiency independently of hardware acceleration.

### A2. Computational efficiency

Investigate algorithm selection, mathematical simplification, fixed-point arithmetic, lookup tables, loop optimisation, intermediate reuse, shared stages, efficient filtering, SIMD/special instructions, hardware FFT/vector operations, and multiply-accumulate operations. Determine whether UltraRig performs less work, performs equivalent work more efficiently, or spends more computation to achieve higher quality.

### A3. Memory efficiency

Investigate audio buffer sizes/allocation, circular buffers, memory reuse, shared/in-place processing, data representation/precision, tables and coefficients, stack/heap use, alignment/placement, and unnecessary copying/conversion. Identify RAM and firmware-footprint opportunities that do not sacrifice audio quality.

### A4. Execution architecture

Investigate CPU0/CPU1 responsibilities, workload partitioning, parallel processing, accelerator dispatch/batching/asynchronous execution, synchronisation, interrupts, DMA, callback scheduling, worst-case execution time, and deadline management. Determine whether OpenPocket can independently benefit from UltraRig's scheduling and hardware use.

### A5. Clock and hardware management

Continue investigation of clock configuration, voltage/regulator management, boot qualification, watchdogs, recovery/fallback, hardware accelerators, and undocumented processor capabilities. Keep electrical qualification separate from DSP algorithm and execution comparisons.

### A6. Research method and evidence standard

- Review existing research, decoded firmware, SDK material, diagnostics, and handoffs before new work. Reuse completed evidence and do not repeat investigations without a stated gap.
- Label findings as directly verified firmware behaviour, independently verified hardware behaviour, inferred algorithmic behaviour, or unverified hypothesis.
- When binary analysis cannot establish behaviour, use controlled audio measurements and numerical experiments.
- Compare UltraRig and OpenPocket at equivalent clocks and comparable effect settings wherever possible.
- For each candidate, state what UltraRig does, why it may work better, OpenPocket's current method, independent implementation feasibility, expected audio/CPU/memory/latency effects, risks, complexity, and measured results.
- Continue the SOLA accelerator investigation where justified, without making it the only research direction.
- Prioritise combined benefit to audio quality, latency, memory, computation, and reliability.

### A7. Workstream A constraints and success

Keep comparative experiments at the qualified 372 MHz configuration. Protect successful OpenPocket algorithms/effects. Do not trade away audio quality solely for CPU reduction, or reject a meaningful audio improvement solely because it costs more processing. Make no unrelated production changes, do not reuse UltraRig proprietary code, and do not flash experimental firmware without approval. Maintain research and handoff documentation.

Success means an evidence-based explanation of UltraRig's engineering and measured OpenPocket gains in audio quality, pitch processing, responsiveness, latency, CPU use, memory efficiency, or reliability. Reverse-engineering volume, clock speed, and theoretical accelerator throughput alone do not count.

## Workstream B — Spectral lowest-note octave processor

### Objective

Develop and evaluate an alternative lowest-note extraction algorithm for OpenPocket on the M-VAVE BlackBox, inspired by Roland's disclosed approach to polyphonic octave processing. Aim for a stable, natural-sounding octave-down signal from the lowest played note in a chord without conventional pitch detection, polyphonic note tracking, or voice allocation. Prioritise musical performance, low latency, tracking stability, audio quality, and DSP efficiency.

### B1. Roland patent study

Read both patent documents in full, including diagrams, alternative embodiments, and claims:

- [US 12,236,927 B2](https://patents.google.com/patent/US12236927B2/en)
- [EP 3,929,910 B1](https://patents.google.com/patent/EP3929910B1/en)

Study the 33-band overlapping bank, frequency spacing/bandwidth, per-band level measurement, cumulative lower-frequency energy, relative weighting, pass/attenuate/block regions, the alternative that sums selected bands before one octave shifter, and described/unknown behaviour for bends, vibrato, and polyphonic playing. Separate explicit disclosure from experiment and inference. Do not assume the patents describe the exact OC-5 production algorithm.

### B2. OpenPocket source and prior-work review

Before coding, review the current HQ polyphonic octave-down, RANGE and lowest-note modes, resonator analysis, filter and envelope routines, sample-rate reduction/multirate processing, available acceleration and math optimisations, and prior GuitarSet benchmarks. Identify reusable components and avoid duplicate DSP. Do not modify the existing polyphonic octave, mono octave, POG-inspired, or synth-tracking engines.

### B3. Offline reference model

Implement the documented spectral approach offline first. The conceptual path is:

`guitar input → overlapping filter bank → band-level analysis → adaptive spectral weighting → weighted reconstruction → HQ octave-down shifter`

For each band, calculate its level, the cumulative level below it, and a relative lower-band measure. Apply continuous gain weighting to retain lower content while progressively suppressing higher content. Use the patent's 0.75–1.0 transition as the reference baseline, not as a presumed optimum. Protect against near-zero denominators, accumulated noise floor, and low-frequency interference. Do not use binary note selection. Do not introduce explicit pitch estimation or oscillator resynthesis except as a separately measured comparison.

### B4. Guitar-signal refinement

Investigate quiet bass masked by louder treble, mains hum, pick/string noise, sympathetic vibration, weak fundamentals/strong harmonics, adjacent-band overlap, ringing/group delay, bass changes under sustained chords, upper-note release tails, close seconds/thirds, palm mutes, bends/slides/vibrato, weighting gain discontinuities, and bass dynamics.

Evaluate envelope constants, noise-floor compensation, hysteresis, asymmetric attack/release smoothing, and weighting curves. Avoid smoothing that makes the effect slow or retains the previous bass note too long. Preserve the lowest note's natural amplitude/articulation; do not normalise each note to a fixed level.

### B5. BlackBox implementation candidates

After a functional reference exists, compare the full 33-band reference with reduced-band versions, existing resonator analysis, multirate/decimated banks, adaptive low-pass/crossover reconstruction, and suitable existing spectral infrastructure. Prefer one HQ octave-down shifter on the reconstructed low-note signal over one shifter per band. Measure extraction group delay and envelope settling. Optimise only after quality is established.

Use the currently supported BlackBox clock as baseline. Do not raise clock speed, change voltage, or introduce unverified acceleration. Real-time candidates must avoid dynamic allocation, unnecessary copies, and unbounded callback work.

### B6. Benchmarks and validation

Compare on identical input:

1. Existing lowest-note selector.
2. Existing RANGE mode.
3. Unmodified HQ polyphonic octave-down.
4. Full-resolution spectral reference.
5. Optimised spectral candidate.

Use existing GuitarSet recordings, prior holdouts, known-ground-truth synthetic material, and real guitar DI. Include single notes across the fretboard, interval dyads, open/barre/inverted chords, quiet low notes below loud high notes, bass changes under sustained treble, staggered onsets, pickup differences, clean/noisy sources, drop tunings, and varied real performances. Use isolated-string ground truth where available to quantify upper-note leakage and desired-bass preservation. Keep tuning/development recordings separate from holdouts.

Measure lowest-note isolation, upper-note leakage in dB, bass amplitude preservation, false octave output, onset/change/release latency, dropouts, amplitude modulation, audible distortion/reconstruction artifacts, average/peak DSP use, RAM, and firmware size. Treat this as an audio-isolation and musical-continuity problem, not only pitch-detection accuracy.

### B7. Acceptance, integration, and deliverables

The candidate must improve lowest-note isolation and reduce upper-note leakage against the existing selector on holdout data; remain stable on sustained chords; change bass notes smoothly; preserve natural attack, decay, articulation, and level; avoid clicks, stutter, warble, and digital noise; add minimal latency over HQ octave-down; fit sustainable worst-case DSP use without late blocks; and cause no regression in existing effects/tracking.

Keep the implementation isolated until evidence is complete. Preserve the current implementation for A/B. Reuse RANGE semantics where suitable and avoid needless controls. Do not change unrelated effects, presets, hardware configuration, or firmware architecture. Do not claim gains without measured comparisons.

Deliver an algorithm explanation, reference/optimized implementation details, comparative results, latency/DSP/RAM/firmware measurements, audio examples, remaining failure cases, and a recommendation on replacement. Complete research, implementation, and offline validation before recommending hardware deployment. Device flashing requires separate approval. Review claims and document potential IP concerns before public distribution; obtain qualified legal review. The research goal is to test whether spectral lowest-note extraction is a better architecture for OpenPocket than explicit polyphonic pitch tracking, not to reproduce the Boss OC-5.

### B8. Prior “RVIS” note

A prior instruction mentioned “RVIS” as a pitch-effects subtask. The user now believes this was a typo. It is not treated as a defined Phase 2 task and is excluded unless the intended wording is clarified.

## Existing research to review before execution

These are starting points, not substitutes for checking the source revision and evidence status:

- UltraRig: `research-private/architecture.md`, `pitch-shifter-pro.md`, `pitch-feasibility.md`, `optimisation-register.md`, `openpocket-roadmap.md`, `alpha14-index.json`, SDK extracts, and `.agent-state/ultrarig-396-followup.md`.
- OpenPocket pitch: `docs/research/LOWEST-OCTAVE-BENCH.md`, `POLYPHONIC-PITCH-RESEARCH.md`, `POG-OCTAVE.md`, `NOTE-TRACKING-RESEARCH.md`, related tracker reviews, and pitch/synth engine source.
- OpenPocket hardware/performance: `docs/research/io-latency/DSP-COST-372.md`, `SDK-REFERENCE.md`, `.agent-state/dsp-accelerator-372.md`, and relevant CPU1/audio-I/O handoffs.

## Phase 2 boundary

This document records the two tasks and their constraints. Workstream completion is not claimed here. Keep clock/electrical qualification separate from DSP comparisons, preserve the qualified 372 MHz control configuration for comparative tests, protect production behavior, and obtain explicit approval before any experimental firmware flash.
