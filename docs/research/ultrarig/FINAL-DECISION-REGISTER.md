# UltraRig static research: final engineering decision register (2026-12-05)

Closes the static UltraRig research phase. Derived from `MASTER-REGISTER.md` and the detailed documents; nothing here is implemented, built, flashed or pushed. G1 (publication remediation, awaiting approval) and the Roland patent stream (R1/R2/R4) are separate and unchanged. Evidence: FW firmware read, HW measured on our BlackBox, INF inferred, HYP unverified, C developer claim. Confidence: H/M/L.

## 1. What the research established
- UltraRig's advantage is architectural: DSP in a task, 64-frame I/O service with 128-frame compute, FIFO slot queue with late-publish recovery, a per-unit tested clock ladder, stable two-core arrangement. Its DSP arithmetic is scalar and unremarkable; Normal is a delay-line shifter like OpenPocket's; High is a half-rate real-1024 hardware-FFT peak-region shifter.
- Digital buffering latency is k x 64 frames (192-320+ frames, startup-phase dependent, not resolved) against OpenPocket's 384; this is **not** a measured end-to-end figure and the 27% claim is unreproduced (L2).
- Memory is not a binding constraint on OpenPocket (38-46 KiB spare). M4 is a static/heap rebalance (27,400 B), not savings.
- Latency, algorithmic delay, tracker response and measured end-to-end figures are four separate quantities (L1 addendum).

## 2. Verified improvements (validated on OpenPocket hardware, awaiting integration decision)
| ID | Item | Evidence | Quality | CPU / RAM | Latency | Complexity | Risk / deps | HW verify | Priority |
|---|---|---|---|---|---|---|---|---|---|
| O2 | Skip mute/fade on steady blocks | HW + host match (H) | none | -1.2 to -12.7% per preset; no RAM | none | Low | unconditional change in `px_audio.h`; cherry-pick separately | done | **P1** |
| O1 | Half-band unroll / ERB FIR loop opts | HW + bit-exact (H); gain not attributable to `rep` itself | none (output identical) | -6.96% combined job time; +812 B code | none | Low | shares files with instrumentation | done | **P2** |
| K3 | 372 MHz qualified control clock | HW (H) | none | baseline | none | done | per-unit variance (K7) | done | baseline |

## 3. Promising candidates (not validated; each needs an owner decision before work)
| ID | Technique | Evidence / confidence | Relevance now | Quality | CPU / RAM | Latency | Complexity | Risks / deps | HW verify | Priority |
|---|---|---|---|---|---|---|---|---|---|---|
| E3 | Permanent per-service timing record (max, 1,024-call window) | FW, H | Turns scheduling questions into reads; supports every later item | none | negligible | none | Low | none | light (read-out) | **P1** |
| E7 | On-device diagnostics (`CLKTEST/VMON/CRASH`-style) | FW, H | Faster field diagnosis | none | small RAM | none | Low | independent implementation | light | **P2** |
| E5 | Per-unit tested clock step with strike/hold and persistence | FW, H | Reliability at the unit's limit; needs independent qualification kernel | none | small | none | Low-Med | K1 details unresolved; storage choice | **yes** | P3 |
| Q16 mix | Two-gain Q16 linear ramp per block, 64-bit accumulate, int32 saturation (blend/level) | FW, H (D4) | Standard zipper-free mixing; OpenPocket likely already equivalent | avoids zipper | 2 MAC/sample | none | Low | none | no (host-testable) | P3 (check existing first) |
| Mode xfade | Dry-mediated mode transition (old->dry over 4 chunks, dry->new over 4) | FW, H | Click-free algorithm switching for a future multi-mode effect | click-free | one 128-word copy/chunk, no doubled DSP | adds no buffering; ~21 ms transition | Low-Med | only matters with modes | no | P4 |
| Tracker | Coarse-to-fine period tracker with distributed search (about 3 correlations/block, hold-off, silence floor) | FW flow H; purpose M; consumers of estimate U | Flat CPU instead of per-block peak; continuity of estimate | possible (HYP) | lower peak, small state | tracker response ~4 blocks (assumed); no buffering added | Med | audible effect unknown (D6) | **yes** | P4 |
| Shared history | One input-history ring shared by Normal and High | FW, H | RAM and seamless switching if two modes exist | none | RAM saving | none | Low | ring tied to lag range | no | P4 |
| E1/E2/E4 | DSP task + 64-frame service + CPU1 sleep/wake | FW, H for structure; benefit HYP | Largest potential gain; depends on CPU1 stability (K5/X3 unresolved) | none | structural | possible reduction toward 192-320 frames | High | single-core 64-frame attempt (L5) failed; needs FIFO queue + mailbox | **yes** | P5, blocked on K5 |
| H1 | Hardware FFT with bounded wait (36.4 us real-1024 vs 2.4 ms in C) | FW + HW, H | Only if a future effect wants an FFT | enables spectral effects | large CPU saving for FFT work | none | Low | needs a consumer effect | done (probe) | P5 |
| T1-T5 | Half-rate wet path, block-floating headroom, nine-tap bin placement, FFT staging across callbacks, bounded peak count | FW, H; benefit HYP | Only part of a new spectral effect | chord/low-note quality HYP | bounded worst case | n/a | Med-High | no effect exists to host them; Roland stream separate | yes | P5, bundled |

## 4. Rejected (do not repeat without new specific evidence)
| ID | Item | Reason |
|---|---|---|
| L5 | 64-frame I/O single-core ("candidate B") | HW: identical latency, silence; UltraRig differs by FIFO queue and mailbox. Reopen only inside E1/E2 once K5 resolved |
| X6 | USB-timer/audio priority change | measured cost <= 1%; no benefit |
| H2 | Hardware dot-product for pitch alignment | one 216 us job (7% load); real cost unmeasured; rejected on present evidence |
| M3/M2 | Relocating allocator, capture loan | not transferable; no OpenPocket effect is memory-bound |
| M6 | RAM placement of ERB routine | rejected |
| O4 | `fmin/fmax` clamp, `madd.f`, Q15 FIR | no gain measured |
| - | A2-Lite layer split, vector MAC, raised supplies | not transferable / electrical risk, hypothesis only |

## 5. Deferred investigations (all need hardware, flash approval or a separate decision)
D6 audible behaviour of Normal/High (needs UltraRig on a pedal); L2 27% claim; K4 DC-DC mode; K5/X3 CPU1 fault and wake bit; K6 WDT v2 capture; K7 per-unit clock step; X8 two-core split design; D7 other effects; R3 offline reference model; O5 compiler flags; H5 other accelerators. **Closed as sufficient this session:** D4 (partial), D5, K1, L1 (startup phase unresolved), M4 (identity verified; per-object attribution not pursued).

## 6. Roadmap (decision-ready, no new reverse-engineering backlog)
1. **Integrate O2, then O1** (already validated) after the owner approves a branch and cherry-pick plan.
2. **E3 then E7**: observability first; light-touch, low risk, needed to judge anything else.
3. **Owner decision points (hardware, flash approval):** (a) K5/X3 wake-bit and fault test, the gate for E1/E2/E4; (b) D6 on-pedal measurement of UltraRig; (c) E5 clock-step qualification.
4. **Nothing else to build** until a new effect (spectral or multi-mode) is chosen; then Tracker, Shared history, Mode xfade and T1-T5 are the starting references.
5. Keep G1 and Roland R1/R2/R4 as separate tracks.
