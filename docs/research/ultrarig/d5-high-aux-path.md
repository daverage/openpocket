# D5: High-mode "Normal-assist" and auxiliary time-domain path (static) - rev 2

Status: static, decoded Alpha 14 app, decoder pi32v2-isa 058b89b. Offsets are app offsets; calls are relative to the next instruction; call targets cross-checked with `alpha14-index.json`. **Rev 2 corrects rev 1**: the "conditional Normal pass inside High" read in rev 1 came from a misaligned linear disassembly. Re-disassembled from the function starts.

## Result in one paragraph
There is **no concurrent Normal/High hybrid and no transient policy** in the type 29 path. The Normal processor appears in High's code only as (1) the **mode-0 path** of the same entry and (2) a **fallback when High's storage check fails**; a **mode-change crossfade through the dry signal** (8 chunks) hides switches. The lag-correlation search belongs to **Normal's pitch-period tracker** (also used by Whammy) and is never reached from High's FFT path.

## Structure (A unless stated)
| Routine | Role |
|---|---|
| `0x41114` | type 29 entry. Splits a call into chunks of at most 128 frames (self-call) and handles mode changes |
| `0x40DD4` | processor `(state, buf, n, mode)`. If `mode == 0` **or** the storage check `0x38AD8` returns 0 -> branch to `0x41072`: call Normal `0x41216(state, buf, n)`; if it returns non-zero call `0x4092E(state)` (lag tracker). Otherwise High: copy input to a scratch, write input (>>2) into the 2048-word ring, FFT path (`0x40ED8`, `0x40F94`), shared post stage `0x40544` (gated by byte `[state+356]`), gain-ramped dry/wet mix |
| `0x41216` | Normal time-domain processor (also reached from Whammy) |
| `0x4092E` | Normal pitch-period tracker (below). Callers: High fallback path `0x41080`, Whammy path `0x9CDAE` |
| `0x4072E` | refinement correlation, only called by `0x4092E` (`0x40C84`, `0x40DA6`) |
| `0x3990E` | peak-hold envelope; Normal `0x412AC` and other types; **not** High |

### Mode-change crossfade (wrapper `0x41114`, A)
State bytes: requested mode `h[state+86]`, last mode `[state+305]`, step counter `[state+306]`. If the mode is unchanged and no fade is running: process the chunk with that mode. On a change the wrapper copies the **dry input** chunk to a scratch (`0x1C11DA4` copy, 29510960) and over **8 chunks**: steps 1-4 process with the **old** mode and fade that wet signal to the dry copy (weights 1.0 -> 0 in quarter steps, per-sample linear ramp `out = dry + (wet - dry)*w >> 8`); at the end of step 4 the stored mode becomes the new one; steps 5-8 process with the **new** mode and fade from dry to wet. At no step are Normal and High both computed. Duration 8 chunks of at most 128 frames (about 21 ms at 48 kHz for 128-frame blocks). Extra cost: one 128-word copy per chunk during the fade. The `[state+305]`/`[state+306]` fields are written at `0x41202-0x4120E`.

### Normal pitch-period tracker (`0x4092E`, `0x4072E`) (A for flow, B for purpose)
- **Signal compared:** the 2048-word ring of past **input** samples (written at `0x40E3A`: input >> 2, mask 2047), not the shifted output.
- **Gate:** silence floor: the peak magnitude over a short scan (20 samples at `0x40BC8-0x40BE0`; 40 samples at stride 20 in `0x4072E`) must exceed 2^25 on the internal scale, else the measurement is flagged invalid. Aborts when `h[state+288]` or `b[state+300]` is non-zero. The tracker runs only when a previous period estimate `[state+276]` (16.16) is >= 72 samples.
- **Stage 1 (coarse):** around the previous estimate (centre c), up to **11 candidate lags spaced 12 samples** apart (`c-60 + 12k`), measured **at most 3 per call** (loop exit `r12 > 2`), progress in `b[r7+4]` (so a full coarse pass takes 4 blocks). Each candidate's normalised correlation (64-bit dot product / sqrt of energies, float, x64) is clamped to +-127 and stored as a signed byte in tables at `+380`, `+396`, `+412` (128 = invalid).
- **Stage 2 (selection):** picks the maximum of `corr*16 - |lag index offset|` (a penalty toward the centre), refines with stride-4 candidates (`c-64`, up to 3 rounds), then `0x4072E` computes the refined correlation and a sub-sample position (lag range 12..1180).
- **Result:** new period estimate to `[state+276]` with a validity byte; failure increments a counter and sets a hold-off (2 or 40 blocks). It also rejects estimates that jump too far (ratio check against 768).
- **Use of the lag:** the estimate and its validity are state that Normal `0x41216` reads when steering its two read positions (the report already attributes "search and envelope state steer the read positions"). I did **not** trace every consumer, so "adjusts alignment of read positions in Normal's variable-delay shifter" is **B**, not A. The tracker does not read the pitch ratio, attack, or level controls (no such field appears in the 0x4092E/0x4072E dumps); its inputs are the input history and its own state (A for the dump read, not an exhaustive reference search).

## Answers to the requested questions
| Question | Finding |
|---|---|
| What triggers the Normal processor in High mode? | `mode == 0` (it is Normal's own algorithm) or failure of the storage check `0x38AD8` (A). No signal-dependent trigger found |
| Which signals does the correlation compare? | Input-history ring vs a lagged copy of itself (autocorrelation for the period); no cross-comparison between Normal and High outputs |
| How is the lag used? | Period estimate for Normal's read-position steering (B). Not used by High's FFT path (A call graph) |
| Phase / timing / alignment / mixing? | Timing (read-position spacing = period) in Normal; none in High. No phase adjustment of the FFT path |
| Does Normal contribute to High's audible output? | Only as fallback (replaces High) and during the 8-chunk mode-change fade (one algorithm at a time, blended with dry) |
| Dependence on ratio, attack, level, state? | Level (silence floor 2^25), tracker state and hold-off; not ratio/attack (not read by the tracker) |
| Computation | Tracker spreads about 3 correlations per block, 12-sample stride coarse then stride 4; the crossfade adds a 128-word copy and a ramp. No double processing |
| Memory | A shared scratch (>= 512 B for 128 words) and the 2048-word ring (8 KiB, shared with Normal). Tracker tables: 3 x 16 to 33 bytes. High's own 36,512-byte context is unrelated |
| Latency | No added latency from either; mode switch transient of about 21 ms |
| Transients | No onset detector in High's path; `0x3990E` is not called by it. High's attack behaviour comes from its FFT frame/hop and peak processing (earlier reports), the shared post stage and mix |

## Other pieces re-checked
- **Post stage `0x40544`:** per block, five smoothed coefficients (quarter-step with dead band 3) and a 0..256 blend (steps of 64 per block) between two filter settings via three kernels; shared by Normal (`0x417AA`) and High (`0x41034`); purpose is output shaping (B).
- **High mix (`0x41038-0x41112`):** `(dry*gd + wet*gw) >> 16` with 64-bit multiply and clamp; constant-gain vector fast path, else per-sample linear ramp (A).

## Limitations
Normal's consumers of `[state+276]`, the polarity of `[state+356]` and the full Normal body `0x41216` are not traced. Index coverage is not exhaustive (31 recorded stops/issues). No audible measurement (D6). Implementation decisions for OpenPocket are out of scope.
