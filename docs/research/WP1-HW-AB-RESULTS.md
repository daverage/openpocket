# WP1 hardware A/B results (BlackBox, 360 MHz, 2026-12-05)

Protocol: `WP1-HW-AB.md`. A = `b5706c5` + research overlay (`wp1a360`, SHA-256 `6f8377a0...91c80`). B = `8cc0678` + the same overlay (`wp1b360`, `c8ea7277...59bfcd`). Same pedal, clock (PLL1 mult 270, 360 MHz), LDO, VDC14 3 / SYSVDD 11, USB reamp of the same DI (`build/hb-rep-cpu1/di.wav`), saved presets, and CPU1 settings (C1SYNC=0). Flash order A, B (two passes, no reflash between), A. Each pass: two takes of Ziggy, Poly Fuzz, Poly Octaves, Studio Clean. Job time = median of per-second interval means over 33-47 s (`matrix_results.py` method).

## CPU1 job time, us per job (four takes per image)

| Preset | A median | B median | Reduction | Pairwise range (16 A/B pairs) | A / B take spread | Late blocks A / B | 372 MHz reference |
| --- | ---: | ---: | ---: | --- | --- | --- | ---: |
| Ziggy | 1819.85 | 1694.27 | **6.90%** | 6.69 to 7.04% | 0.24% / 0.13% | 0 / 0 | 7.24% |
| Poly Fuzz | 1362.90 | 1241.79 | **8.89%** | 8.67 to 8.98% | 0.17% / 0.17% | 0 / 0 | 9.31% |
| Poly Octaves | 2180.26 | 2085.70 | **4.34%** | 4.09 to 4.77% | 0.42% / 0.29% | 0 / 0 | 4.59% |
| Studio Clean | 174.77 | 152.12 | **12.96%** | 12.96 to 12.97% | 0.00% / 0.01% | 0 / 0 | 15.19% |

- Combined job time (sum of the four medians): A 5537.78 us, B 5173.88 us, **-6.57%** (reference -6.96%).
- Mean preset reduction: **-8.27%** (reference -9.08%); standard deviation across presets 3.15.
- Reported DSP load (median / peak), A vs B: Ziggy 62/66 vs 58/62, Poly Fuzz 47/50 vs 42/47, Poly Octaves 75/79 vs 71/76, Studio Clean 6/8 vs 5/7.
- Measurement variability is 0.0-0.4% across takes and flashes, an order of magnitude below the smallest effect (Poly Octaves, 4.3%).
- The gain is the same sign and size as at 372 MHz; smaller values at a lower clock are not a failure (not required to match).

## CPU1 integrity (all runs of A1, B1, B2, A2, soak and cold starts)

CPU1 on, why-off 0, faults 0, rejections 0, C1SYNC 0, jobs rising on every second of every capture (`capture.mjs` aborts otherwise); late blocks 0; start and end `c1sync --read` and `regdump` of every pass show 360 MHz and VDC14 3 / SYSVDD 11 on both images. Saved preset settings JSON identical across all captures.

## On-target audio parity (`align.py` method, `parity.txt`)

Median wet residual by pair type (windows with dry residual below -40 dB):

| Preset | A vs A | B vs B | A vs B |
| --- | --- | --- | --- |
| Ziggy | -59.5, -59.0 | -58.8, -58.6 | -59.2 to -58.5 |
| Studio Clean | -71.2, -70.9 | -70.7, -70.4 | -71.5 to -70.8 |
| Poly Fuzz | -3.2, -17.6 | -22.4, -10.7 | -22.5 to -3.2 |
| Poly Octaves | -9.7, -8.9 | -12.6, -10.4 | -13.6 to -8.8 |

Ziggy and Studio Clean: A vs B equals A vs A, so they are equivalent within USB capture repeatability. Poly Fuzz and Poly Octaves are not repeatable even on one image (their residuals are -3 to -22 dB), so the capture comparison is inconclusive for them, as at 372 MHz. Equivalence for those presets rests on the host bit-exact tests and the on-target ERB kernel result (128 of 128 bit-exact, `DSP-COST-372.md`).

## Stability of B

- 60-minute active soak (loop of the DI, four presets in 12 five-minute windows): 1,240,600 jobs, 0 late blocks, 0 faults, 0 rejections, 0 polling errors, median load 57%, peak 74%, verdict PASS. Median job time per preset: Poly Fuzz 1242.30, Poly Octaves 2086.30, Ziggy 1694.30, Studio Clean 152.10 us.
- Three physical cold starts (watcher `cold-watch.sh`; an earlier attempt was discarded because its readback ran while the pedal re-enumerated): unavailable 19, 9 and 9 s; each showed boot counter 1, power-on reset source, 360 MHz, VDC14 3 / SYSVDD 11, CPU1 jobs 8887, 9106 and 8846 at readback, 0 faults, rejections and late blocks. All PASS.

## Restoration

The known-good package (cumulative C1BASE, `26f17405...3b3c`, 372 MHz, `v106 C1BASE`) was re-flashed after testing. The register dump and timing probe match the pre-test dump, all 52 presets, slot list and global settings are identical to the backup, the active slot is restored to 26, USB Audio on, reamp off.

## Caveats

- Both images carry the research overlay (v106 clock code, diagnostics, C1STAT), so this is not a production-configuration measurement.
- Raw captures, timings and logs: `openpocket-iolat/build/wp1ab/` (untracked); backups: `openpocket-wp1-tmp/backup/`.
