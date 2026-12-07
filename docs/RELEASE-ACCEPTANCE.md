# Release acceptance checklist (outstanding items)

No checklist of this name existed before 2026-12-07 (searched; the nearest are `docs/research/WP4-ACCEPTANCE.md` section 3 and the per-feature `docs/BLE-TEST.md`, `docs/MIDI-TEST.md`, `docs/SYNTH2-HARDWARE-TEST.md`, `docs/HARDWARE-HANDBOOK.md`). This file collects what is still open for a release. Base: main a8b570f, a FROZEN DEVELOPMENT CORE, not fully release-qualified.

| # | Item | State | How to close |
|---|------|-------|--------------|
| 1 | By-ear listening check of the frozen core | OPEN (owner) | Blind files `evidence/wp8-hw/listen/` (key withheld in `listen-KEY-*.json`); owner records preference/artefacts, then the key is opened |
| 2 | Bypass re-engage shed comparison vs 1050 | OPEN (owner) | Owner presses bypass for 90 s: `shedwatch --slot 18 --seconds 90`, on 1052 and on 1050; compare shed counts, late must stay 0 |
| 3 | Bluetooth-connected testing | OPEN | Run the shed/late watch and a soak with a BLE client connected |
| 4 | Physical analogue round-trip latency (M15) | OUTSTANDING: -2.90 ms is derived, NOT measured | Loopback measurement on the BlackBox at OP_IOQ=64 vs 128 |
| 5 | Pocket X qualification | OPEN | Separate service-level and soak run on a Pocket X before distribution |
| 6 | Stage C (372 MHz, configuration 4) | PARKED by the owner | Not run; the 372 start-up mute is documented only |
| 7 | One unexplained transient preset-hash read after cold start 3 | OPEN (data intact) | Repeat cold starts, log the hash read path |
| 8 | Publish: push, release package in `docs/firmware`, Pocket X flash | NOT APPROVED | Owner approval required |

Nothing is pushed and nothing is flashed without the owner's approval.
| 8 | WP9 LOWEST OCTAVE HQ layout (branch wp9-lowest-note, flag `PX_LOW_LAYOUT`, default off) | HARDWARE VALIDATED on one BlackBox 2026-12-07 (timing, 10-min soak, isolation, levels: `docs/research/WP9-LOWEST-NOTE.md` s9); **by-ear verdict OPEN (owner)**, **patent review OUTSTANDING (not legal clearance)**, E2/G2 minor third not isolated at hpf 80 | Owner listens to `evidence/wp9-hw/listen/` (key withheld), decides the default flip and a local merge; counsel on R1/R4 |
