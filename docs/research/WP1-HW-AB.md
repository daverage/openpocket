# WP1 hardware A/B protocol (not yet run; flashing needs owner approval)

Question: does `wp1-o2-o1` (O2 steady-output skip, O1 half-band C unroll, O1 ERB half-band `rep`) lower CPU1 job time on the pedal, at the reference gain of -6.96% combined and -9.08% mean preset (measured at 372 MHz in `DSP-COST-372.md`)?

## Images (built, identical research overlay, 360 MHz)

| | A (reference) | B (candidate) |
| --- | --- | --- |
| Base | `b5706c5` (main) | `8cc0678` (`wp1-o2-o1`) |
| Overlay | `git diff b5706c5 e7aac92 -- engine/px_hwops.h firmware tools/op.mjs tools/dsp.mjs`, applied unchanged to both | same |
| Build | `OP_CHANNEL=wp1a360` | `OP_CHANNEL=wp1b360` |
| Shared flags | `OP_TEST_VERSION=106 OP_DSP_EXTRA='-DOP_C1DIAG=1 -DOP_REGDUMP=1 -DOP_CPU_MULT=270u -DOP_C1STAT=1 -DOP_C1SYNC=0'` | same |
| `.text` / `.ram_text` | 198,564 / 44,360 B | 198,964 / 44,772 B (+400 / +412) |
| `.data` / `.bss` / `.pool` | 288 / 56,756 / 40,424 B | identical |

No `OP_VRAISE`, no `OP_DCDC`: regulator and voltages are the stock configuration. 270 = stock 360 MHz. The overlay is research code (v106 clock, CPU1, counters), so A is not pure production main. The channel names have equal length, so layout does not change.

Package SHA-256 (`openpocket-wp1-tmp/ab-images/SHA256SUMS`):

- A BlackBox `6f8377a0...91c80`, PocketX `1327f5c2...ee934`
- B BlackBox `c8ea7277...59bfcd`, PocketX `39e74dab...65545`

## Procedure

1. Fixed setup for both images: same pedal, USB, power, temperature settle (5 min after boot), same recorded guitar loop played into the input at the same level, same four presets (Ziggy, Poly Fuzz, Poly Octaves, Studio Clean) saved in the same slots, no editor changes during a run.
2. Flash A, run the matrix, flash B, run the matrix, then repeat in the order B, A (A B B A) to separate drift from effect. Two takes per preset per image per pass.
3. For each take: select the preset, wait 1.5 s, run `node tools/research/iolat/c1sync.mjs LABEL --seconds 50 --presets "<preset>"` (from `openpocket-iolat`, branch `ur-research`). Log per-poll `runAvgUs`.
4. The metric is the median of per-poll `runAvgUs` (CPU1 job time) over the 33-47 s window. Per preset: change = (A - B) / A. Report the equal-weight mean of the four, and the combined change in summed job time. Also report median and peak DSP load and late blocks, as in `DSP-COST-372.md`.

## CPU1-active checks (both images, at the start, during and at the end of each run)

From the C1STAT words (`c1sync.mjs` polls; `--read` for a single read):

- bit 1 (CPU1 on) set; bits 4-7 (why off) zero; bits 8-15 (faults) zero;
- `jobs` counter rising between polls, `blocks` rising;
- `rej` (rejected jobs) zero; late blocks zero;
- `OP_C1SYNC` field equals 0 (bits 16-17);
- `secondCore` true in PING.

Any failed check voids the take. A run where CPU1 left is reported, not discarded.

Clock: run `node tools/research/iolat/regdump.mjs` once per image after boot; confirm PLL1 at 360 MHz and the same LDO/VDC14/SYSVDD codes on A and B (stock, no raise).

## Acceptance

- B shows lower CPU1 job time than A on the four-preset mean, with zero late blocks, zero rejections and zero faults in all takes.
- The gain is reported against the reference (-6.96% combined, -9.08% mean at 372 MHz) with its spread. A smaller gain at 360 MHz is expected to scale with cycle count, not to change sign.
- Audio check: the host tests are bit-exact for the engine and O2; the ERB `rep` asm is validated only by the on-target kernel result (128 of 128 bit-exact, `DSP-COST-372.md`). On this A/B, the Poly Octaves and Poly Fuzz audio is listened to for B (no clicks, no change in tone). USB-capture residuals on these presets are known to be inconclusive.
