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
- Static: image +1,608 B flash+RAM image (242,172 -> 243,780 B), RAM code +860 B (44,316 -> 45,176), RAM data +336 B (record 7x40 B + ids).
- Dynamic: measured on the target at boot (header word 7), see `WP2-FINDINGS.md`.
