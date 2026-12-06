# WP4 design B (Poly Octaves, two-core ERB bank): acceptance record and production integration recommendation

Date 2026-12-06. Image under acceptance: `docs/firmware/wp4/BlackBox_1018.fwsc` (package SHA-256 088801830645074c…, flat image f8a741d992cd4c2f), flag `OP_WP4_ERB`
default 0 in the source. Evidence: `docs/research/wp4/acceptance-20261206T2056Z/`, `docs/research/wp4/hw-abba-20261206T1755Z/`, `docs/research/wp2/e3-wp4chk-*.log`.

## 1. Decision

The owner accepted the implementation and its measured results (A-B-B-A below), then, during the acceptance run, **stopped the 60-minute soak early and
asked for the work to be marked as a success**. This document records that decision. It does **not** turn the checklist items that were not run into
passes: section 3 lists exactly what was and was not done.

## 2. Headline results (unchanged from WP4-IMPLEMENTATION.md section 8)

| | E3 baseline 1007 | WP4 1018 |
|---|---|---|
| Poly Octaves block DSP, worst 1024-block window | 72.0 % of the 2,902 us period | 47.4 % |
| Critical path reduction | | **-34.1 %** |
| Mean path / max call | 2087.8 / 2097 us | 1375.6 / 1393 us |
| Total CPU work across both cores | | **+12 %** (reported separately; **no power or battery claim is made**) |
| Late blocks, helper fell back | 0 | 0 / 0 |

On-chip bit-exact parity (image 1019): 6,794 sampled two-core calls, 0 mismatches. Host: bit-exact over all splits, threads and helper death, TSan clean.

## 3. Acceptance checklist: what was done

| # | Item | Status | Evidence |
|---|---|---|---|
| 0 | Review of the +0.2..0.5 point regression on unaffected presets | **Done (static)**: no code cause; layout effect. Image unchanged | WP4-IMPLEMENTATION.md 8.2a |
| 1 | Three physical cold starts | **1 of 3 done** (cold start 1: port gone 13.3 s, second core ON, 52 presets/global settings identical, 60 s Poly Octaves 27,243 blocks, 0 late, W_FELL 0). Cold starts 2 and 3 **not done** (owner moved on to the soak) | `cold1-*` |
| 2 | 60-minute soak | **Stopped by the owner at 1,318 s (22 min), not 60.** Preset 18, reamp loop, 645 snapshots, 0 read errors, second core ON throughout, 521,243 blocks since boot, 0 late (xrun 0), W_FELL max 0, worst window 47.6 %, max W_MAKE 1685 us, max C0_ENC 1798 us, PING peak 58 % | `soak60*`, `e3logs/e3-soak60-*` |
| 3 | All octave voicings and parameter extremes on the chip | **Not done** on hardware. Step list and runner are ready (`tools/research/wp4/steps-extremes.json`, `e3dump --steps`, `steps_report.mjs`). Host coverage of splits/eligibility exists; the on-chip parity run covered the factory preset only | |
| 4 | Preset switching, bypass, effect transitions | **Not done** on hardware (steps file includes preset storms and block toggles). Whole-pedal bypass is a footswitch action and needs the owner | |
| 5 | By-ear assessment | **Not done.** I cannot listen. Capture and null-analysis tools are ready (`capture.sh`, `ab_audio.py`); the owner has not listened to 1018 | |
| 6 | CPU0 / CPU1 utilisation | **Done** (A-B-B-A, cold start 1, soak): CPU0 in the audio interrupt about 1487 us per block (51 %), CPU1 4 passes x about 242 us, join waits 0.7 / 5.7 us, reduction 55.5 us | section 8.1 |
| 7 | Worst-case processing time | **Done for the guitar-loop stimulus only** (mono loops, not a worst-case polyphonic input): worst window 47.4-47.6 %, max 1.69 ms of 2.90 ms | |
| 8 | Fault, late-block, helper-recovery checks | **Host only** (helper death bit-exact). **On-chip not run**: research-only images built, never flashed (section 5). Late blocks 0 and helper fallbacks 0 in all hardware runs | |
| 9 | RAM and firmware footprint | **Done** (section 4) | |
| 10 | Global settings and preset preservation | **Done**: 52 slots, global settings (tuner 440, hpf 80, eq 0, lim 0), current slot and USB audio setting identical before flash, after flash of 1018, after cold start 1, and after restoring 1006 (preset hash 8f67af111f9c6dad, backup identical to `presets-before.json`) | `state-*.json`, `presets-*.json` |

## 4. Footprint (builds)

| image | flash image | RAM code | pool tail | RAM |
|---|---|---|---|---|
| plain 1005/1006 | 242,172 B | 44,316 B | 1,024 B | 56,740 of 98,304 B |
| E3 1007 | 243,864 | 45,184 | 1,024 | 57,172 |
| E3 + WP4 1018 | 249,688 | 50,908 | 26,412 (192,236 B left) | 57,528 |

Relative to the E3 baseline, WP4 adds 5,824 B of flash image, 5,724 B of RAM code, 25,388 B of pool tail and 356 B of RAM. The flag-off images are
byte-identical to before the work (plain `27ac21d2401fb49e`, E3 `820fe5ba8b07dba8`); 1018 was rebuilt after the recovery-flag edit and is byte-identical.

## 5. Not run: on-chip helper recovery (needs a separate approval)

Two research-only images exist (flag `OP_WP4_RECOVER`, default 0, flag-off builds unchanged): `docs/firmware/wp4rechang/BlackBox_1020.fwsc`
(CPU1 hangs 12 ms once, past the 8 ms join timeout: expect one late block, W_FELL > 0, no reset) and `docs/firmware/wp4recfault/BlackBox_1021.fwsc` (CPU1
calls a null pointer: expect a handled CPU1 fault, retirement, no reset). After either, CPU1 is barred until power-off, so each needs a power cycle
afterwards. **They were not flashed**; each flash needs the owner's approval.

## 6. Risks (unchanged)

CPU0 is the master: a CPU0 fault is a pedal reset the mailbox cannot retire. The audio interrupt holds CPU0 longer (about 1.49 ms of 2.90 ms). The two
cores share cache lines at the band boundary. Unaffected presets measured +0.2..0.5 points (layout effect, section 8.2a). Total work is +12 %.

## 7. Production integration recommendation

1. Integrate behind the flag, **default 0**, so the production image stays byte-identical until the owner switches it on. The kernel, hooks and tests are
   ready on branch `wp4-dual-core` (HEAD after this commit); nothing is pushed or merged.
2. The owner's decision (section 1) stands as the acceptance. The evidence it rests on is the A-B-B-A run, 6,794 on-chip parity checks, one clean cold
   start and 22 minutes of soak. Before **turning the flag on in a release**, the unrun items are cheap to close and are recommended: cold starts 2 and
   3, the parameter-extreme and preset-storm runs (`steps-extremes.json`, about 12 minutes, on 1018 and on the parity image 1019 for W_CHK), the helper-recovery
   images 1020/1021, and a by-ear listen (A/B captures against 1006).
3. Do not extend to Poly Fuzz or start WP5 on the strength of this record without that decision from the owner.
4. Keep clock, voltage, regulator, watchdog and audio buffering as they are (unchanged by this work).

## 8. State after the run

Production 1006 restored (`c2ping`: second core ON, load 21 %); reamp off; 52 presets and global settings identical to the backup; nothing pushed or merged.
