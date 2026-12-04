UTC timestamp: 2026-12-04T22:55Z
Branch: research/phase2-spectral-lowest
HEAD: ba789fd
Status: Phase 2 task specification documented; no production/source implementation, build, benchmark, or device work performed under this documentation scope.
Phase 2 consists of two workstreams recorded in docs/research/PHASE2-RESEARCH-TASKS.md.
Workstream A: broad UltraRig Alpha 14 reverse-engineering mission covering DSP algorithms, computational/memory efficiency, CPU architecture, hardware accelerators, and separate clock/power qualification.
Workstream B: spectral lowest-note octave processor, including Roland patent study, OpenPocket source review, offline reference, refinement, implementation comparisons, holdout benchmarks, acceptance, integration, and IP review.
Prior “RVIS” note: user believes this was a typo; it is not treated as a defined Phase 2 subtask unless clarified.
Mission constraints: independently implement any adopted techniques; preserve production effects; keep comparative hardware at qualified 372 MHz; no experimental flash without approval.
Prior research pointers: UltraRig research-private architecture/pitch/optimisation notes; OpenPocket LOWEST-OCTAVE-BENCH, pitch/tracker research, DSP-COST-372, SDK and accelerator notes. Verify source revision and evidence before reuse.
Current status: task definition only. Workstream execution and implementation have not been authorized by the latest documentation-only clarification.
Files: docs/research/PHASE2-RESEARCH-TASKS.md is the only new working-tree file; this handoff is local and ignored by Git.
Verification: repository branch and HEAD checked; working tree contains only the Phase 2 task document; no code, builds, tests, or flashes.
Next: use this two-workstream specification when Phase 2 execution is requested; no RVIS task is defined.
Blockers: patent scope/FTO requires qualified counsel before public distribution.
