# D5: UltraRig High-mode auxiliary time-domain path and transient policy (static)

Status: static, decoded Alpha 14 app, decoder pi32v2-isa 058b89b. Call targets are relative to the next instruction. **Result: PARTIAL.** No transient detector or transient-replacement policy was found in High's code path. The auxiliary pieces below are characterised; the trigger conditions are not. Nothing here is a transient policy claim.

## Call graph (A: from the call-edge index)
| Routine (app offset) | What it is | Called from |
|---|---|---|
| `0x40DD4` | High processor (the function with the FFT calls, `0x40ED8`, `0x40F94`) | type 29 dispatch via `0x41114` |
| `0x40544` | post-process filter stage | **High** `0x41034` and **Normal** `0x417AA` (same routine, both modes) |
| `0x41216` | Normal time-domain processor | called by High at `0x41078` (conditional) and by Whammy/Normal dispatch |
| `0x4092E` | lag-search driver; calls `0x4072E` twice (`0x40C84`, `0x40DA6`) | High at `0x41080` (only if the conditional Normal call returned non-zero); Whammy-path `0x9CDAE` |
| `0x4072E` | windowed lag correlation (64-bit accumulators) | only from `0x4092E` |
| `0x3990E` | peak-hold envelope over 8 interleaved samples | **Normal** `0x412AC`, plus other types (`0x9CCEA`, `0x9DC3A`); **not** called from High's `0x40DD4` |

## What each piece does (A where marked)
- **`0x3990E` envelope (A):** takes the maximum absolute value over eight samples spaced 8 bytes apart, with a hold counter (`h[state+20]` high byte; decremented each block, reset on a new peak). A cheap peak-hold detector. It belongs to the Normal path, not High.
- **`0x4072E` correlation (A/B):** scans the delay ring (2048 words) backwards: 40 samples at stride 20 (a 800-sample span) for peak magnitude; if that peak is <= 2^25 (internal scale) the signal is treated as silent and a flag is cleared, otherwise it runs the dot-product helper twice (`0x40...+82602/82538`) at a lag `r7-12` limited to **12..1180 samples**, accumulates 64-bit energy and cross terms, and returns a similarity decision (`r4`). This is a lag/period similarity test with a silence floor, in the style of the Normal shifter's read-position search (SOLA-like), not a transient detector.
- **`0x40544` post stage (A/B):** per block, five smoothed coefficients (`[state+20..36]` move one quarter of the way to targets at the effect record +356+4..20 with a 3-count dead band: a biquad-style coefficient set), a state reset on mode change, and a blend factor (`h[state+0]`, 0..256, steps of 64 per block) that crossfades between the two filter settings through three helper kernels. Gated by byte `[effect+356]` (written at init `0x4416A`; the polarity per type is **U**). Role: output shaping, not transient handling. Shared by Normal and High.
- **High output mix (`0x41038-0x41106`, A):** `out = (dry*gd + wet*gw) >> 16` with 64-bit multiply and saturation. If dry and wet gains are unchanged across the block a vector fast path (descriptor at `sp+64`, call into the vector driver) is taken; otherwise a per-sample linear ramp (`gain += (new-old)/n`) is used. This is the "ramped wet/dry across output samples" already in the pitch report.

## What this says about transients, bass and chords
- High's own path (`0x40DD4`) contains the FFT, peak/phase work, the shared post stage and the gain-ramped mix. **It does not call the envelope detector `0x3990E`, and no code was found that detects an onset and bypasses, resets or crossfades the vocoder** (A for the call graph; absence is only as strong as the index: 31 index issues and stops are recorded in `alpha14-index.json`, so coverage is **not** exhaustive).
- High conditionally invokes the **Normal processor** (`0x41216`) and then the lag search, which could be a time-domain fallback/assist; the controlling condition (the value tested before `0x41078`) was not traced, so whether it blends time-domain output into High on transients or low notes is **U**.
- The silence floor (2^25) and 12..1180-sample lag range apply to the correlation search. 1180 samples at 24 kHz (High's rate) or 48 kHz bounds the lowest period it can validate: at 48 kHz that is about 40.7 Hz minimum, which covers low E (82 Hz); at 24 kHz about 20 Hz. Which rate applies on that path is **U**.
- Therefore: no evidence UltraRig High has a dedicated transient-preservation policy; any attack quality it has appears to come from the 1024-point/512-hop front end, peak tracking and the shared post/mix, plus the unresolved Normal-assist path.

## Relevance to OpenPocket (no implementation)
Quality comparison remains audible-only (D6, needs flash). The reusable ideas confirmed here are generic: gain-ramped dry/wet mix with a constant-gain vector fast path, a per-block smoothed post filter with a crossfade on mode change, and a peak-hold envelope. None is a transient policy.

## Not established
Trigger of the Normal-assist call, polarity of `[effect+356]`, the sample scale for the 2^25 floor, whether the lag search steers High's synthesis, and any measurement. Next static options: trace the value tested before `0x41078` and the callers of `0x41114`; both stay static.
