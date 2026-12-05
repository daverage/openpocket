# WP2-E3: the per-service timing record

Research flag `OP_E3` (default 0). A build without it is byte-identical to main (checked: `firmware/openpocket.bin` sha256 27ac21d2…, package `BlackBox_1005.fwsc` 7247ec2a…, both equal main 751e1a5). Image: `node tools/op.mjs package-e3` -> `docs/firmware/e3/BlackBox_1007.fwsc` (channel `e3`, test version 107, never the installer default).

## What is measured
All from the free-running TIMER4 (24 ticks/us, read by both cores; the clock `fm1_ticks()` and the C1STAT counters already use). No new hardware, interrupt or clock change.

| metric | written by | meaning |
|---|---|---|
| C1_RUN | CPU1 | the job `fn(arg)` on CPU1, start to end |
| C1_PICK | CPU1 | CPU0 published the job -> CPU1 started it (scheduling latency) |
| C1_TURN | CPU1 | CPU0 published the job -> CPU1 finished it |
| C0_WAIT | CPU0 | CPU0 blocked in `fm1_cpu1_wait` (0 = the job was ready) |
| C0_ENC | CPU0 | `a_block`/`a_enc`: input conversion, tuner capture, hand-over of the job |
| C0_DEC | CPU0 | `a_send`: output copy, USB audio, wait for the job |
| C0_GAP | CPU0 | between two `a_enc` entries (nominally one block): audio-interrupt lateness, long interrupt-masked stalls |

Per metric (struct `e3_t`, 10 words): `n`, `max` (since boot), `over` (calls above a limit), and a 1,024-call window: current `wmax`/`wsum`, the last completed window's `lmax`, `lsum` (mean = lsum/1024), and `lsum_max` (the worst completed window: the worst sustained load), `nwin`. Values clamp at 0x3FFFFF ticks (174 ms). Load % = window mean / block period (69,648 ticks = 2,902.9 us).

Limits for `over`: RUN, TURN > block period; PICK > 100 us; WAIT > 1 us; ENC, DEC > period/4; GAP > 1.25 periods.

## Read-out
PING extras (after the 9 block shares): one page per PING = figure `0x400|page`, then 12 words as 3 figures (14, 14, 4 bits). 7 pages = 8 header words + 7x10 metric words. Header: magic 0x45330001, window, period, metric count, blocks, late blocks, CPU1 jobs, self-measured cost (ticks x16: timer read << 16 | one `e3_add`). Reader: `node tools/research/e3/e3dump.mjs LABEL [--read] [--seconds N] [--presets 8,18,28,2 --dwell S]` (RAM-only preset selection, logs JSON lines to `docs/research/wp2/`). Needs `tools/node_modules` (`npm i` in `tools/`).

## Limits
- One writer per word, single-word atomicity only: a snapshot is spread over 7 PINGs, so words from different instants can disagree by a window roll. Every word on its own is whole.
- C0_GAP max includes preset-change interrupt masking (selecting a preset shows as one long gap); do not read a gap max taken across a preset change as steady-state jitter.
- With CPU1 retired (`FM1_CPU1_FALLBACK`) the C1 metrics stop (n stops rising) and CPU0 runs the DSP (visible in C0_ENC/DEC).
- C0_DEC includes the wait for CPU1's job (it is a_send's whole time).
- Window is in calls, not time: at 44.1 kHz/128 samples one window = 2.97 s of audio blocks.

## Cost of the instrumentation
Static (BlackBox build, same tree, flag on vs off): image 242,172 -> 243,864 B (+1,692), RAM code 44,316 -> 45,184 (+868), RAM 56,740 -> 57,172 (+432: the record, 7 x 40 B, the page buffer, the self-measurement). The flag-off build is byte-identical to main (`openpocket.bin` 27ac21d2..., `BlackBox_1005.fwsc` 7247ec2a...), checked after every change.

Dynamic, measured on the pedal at boot (interrupts not yet on, least of 16 runs of 256, header word 7): one `e3_add` 2.4-3.1 ticks = 0.10-0.13 us (about 37-46 cycles at 360 MHz), one timer read 1.56 ticks = 0.065 us. Hooks per audio block: CPU0 four `e3_add` and four timer reads (about 0.7 us, 0.024 % of the 2,902 us block); CPU1 three `e3_add` and two reads per job (about 0.4 us, 0.014 %). C1_RUN is stamped before its own `e3_add`s, so the CPU1 cost sits in C1_TURN (by 0.1 us), not in RUN.

On-pedal A/B, PING load and peak (1 % steps), E3 image against plain main `BlackBox_1005`, 40 s per preset, same method, stock 360 MHz:

| preset | E3 load mean / max, peak | plain main load mean / max, peak | late |
|---|---|---|---|
| Ziggy (28) | 58.81 / 59, 62 | 59 / 59, 62 | 0 / 0 |
| Poly Fuzz (8) | 43 / 43, 46 | 43 / 43, 46 | 0 / 0 |
| Poly Octaves (18) | 71.04 / 72, 74 | 71 / 71, 74 | 0 / 0 |
| Studio Clean (2) | 5 / 5, 5 | 5 / 5, 5 | 0 / 0 |

The difference is below PING's resolution on every preset; the true cost is the 0.02 % (CPU0) and 0.014 % (CPU1) above.

## Hardware qualification (BlackBox, stock 360 MHz, 2026-12-05)
- 600 s soak (USB reamp of a DI loop, presets 8, 18, 28, 2 in RAM, 150 s each): 289 snapshots, 0 late blocks, 0 errors, CPU1 on throughout, PING load max 72 %, peak max 74 %. Raw log kept with the evidence (`e3-wp2-e3-600s-*.log`).
- Results per preset: `WP2-FINDINGS.md`.
- The E3 image flashed for qualification was built from commit 73a36ba (`BlackBox_1007.fwsc` sha256 705af49f..., 243,852 B). Later commits only changed `ed_prof`'s dispatch so E7 and K6 can share the extras; the E3 code is unchanged (the final tree's E3 image is 243,864 B).
