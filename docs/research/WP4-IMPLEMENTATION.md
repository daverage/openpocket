# WP4 design B: POLY OCTAVES' bank on two cores (implementation, host-validated; hardware NOT yet run)

Status: implemented behind two default-off flags, validated on the host, **not flashed**. Everything under "Measured" below is a host
result or a build size. **No on-pedal benefit has been measured. The percentages in WP4-DESIGN.md and WP4-PROBE.md remain estimates.**
Owner decision this follows: design B (concurrent processing of independent DSP work inside the existing audio block, no extra
buffering latency), minimum viable split for one workload, the proven CPU1 mailbox untouched.

## 1. Correction to WP4-DESIGN.md section 1.3a

The preset "POLY OCTAVES" (18, `engine/px_dsp.c:723`, `PX_PIT_POLYOCT_HQ`, type 4) has been, since v105, **POLY OCTAVE 2**, the POG voicing
path (`rc_pitch`: `neu`, `pog.on = 1`, `pog.ranged`). The old non-SPLIT POLYOCT bank is no longer reachable from a user type. The bank that
runs is `erb_bank_t(..., SPLIT = 1)` over `erb_pband` (36 bands), STAB, and it is **not** free of cross-band terms:

| coupling | where | consequence for a band split |
|---|---|---|
| `pog_weights`: the +1 weight of band i (pg1) is refreshed 6 bands per step from its own and its two neighbours' `up_env` of the step before | `px_erb.h:368` | a band needs its neighbours' history (B1 before B2) |
| the RANGE gate: `gate_on` weights every band's -1; it is a function of **all** bands' `low_env`, two steps back (factory RANGE 100: `erb_pitch_range` 24.79 < 36, so the gate is ACTIVE in the factory preset) | `px_erb.h:228,327,349` | a serial gate sequence between the two passes |
| the sums over bands (raised, lowered, lowered2): float additions in band order | `px_erb.h:285,346` | reduce the helper's terms in band order after the master's range |

Design A and B in WP4-DESIGN.md section 3 stand; only the "no cross-band terms" statement for POLYOCT HQ was wrong. OCTFUZZ (`ofz.erb`,
Poly Fuzz) does use the non-SPLIT bank, which is why it is the natural next workload if this one works. It is not touched here.

## 2. What was built (flag `PX_WP4_ERB` in the engine, `OP_WP4_ERB` in the firmware; both default 0)

`engine/px_erb_par.h` (new, included from `px_erb.h` only under the flag). One 64-sample call of the bank (16 bank steps) runs as:

1. **A** (master, serial): the two input half-band stages over all 64 samples -> the 16 bank inputs `bx[]`.
2. **B1** (two cores, split by bands at `m`): per band, its own recursion only: the filter, power, `erb_inverse_root`, `up_env`, `low_env`. Every
   step's real, imag, power, inverse root, `up_env`, `low_env` is stored (the history, 6 x 36 x 16 floats).
3. **gate sequence** (master): `gate_on[k]` for the 16 steps from the `low_env` history, in the original's order (16 x 36 compares).
4. **B2** (two cores, same split): per band, the `pg1`/`pg2` refresh from the history (neighbours included: B1 is complete), the +1 terms, the -1
   and -24 terms with the gate weight, phase and quarter. The master's range adds into the sums; the helper's range stores its terms.
5. **reduce** (master): the helper's terms added to the sums in band order, then the closing expression and the POG voicing biquads.
6. **C** (master, serial): the output half-band stages over all samples.

Every float operation is the single-core bank's, on the same operands, in the same order: bit-exact by construction, then proven (section 4).
The helper works on staged copies of the byte state (`half_phase`, `quarter`: two cores never write one 32-bit word) and writes each band back
when it is finished, with a `done` counter, so a helper that dies leaves only whole bands and the master finishes from the first unfinished one.

**Master/helper roles.** CPU0 is the master. When `px_engine_wp4_wants()` is true, `a_block` (the audio interrupt) runs the whole `dsp_block()` on
CPU0 with `px_wp4_on = 1`, and the engine forks each pass to CPU1 through the existing mailbox (`fm1_cpu1_run` / `fm1_cpu1_wait`, polling, check
word, retirement, fallback: unchanged). Two engine calls per 128-frame block, two passes each: **4 fork/join pairs per block**. Otherwise the
existing path (whole block on CPU1, CPU0 free) is taken, unchanged. Latency: the output of block N is made inside the interrupt of block N, as the
existing CPU0 fallback path already does; `a_send` then collects nothing (`a_job` stays 0). No buffering was added.

**Eligibility** (`erb_l_eligible`): POLYOCT HQ / POLY OCTAVE 2, `pog.on`, `up_stab`, `low_sel == 0`, no 2' / 2 2/3' / 8' voices (`h1*up`, `h3*up`,
`h4*up + o2` all 0), no onset path (`tr`, `hx` 0), not at rest. The factory POLY OCTAVES preset qualifies (h1=h3=h4=o2=tr=hx=dsq=0). Anything else
(Poly Fuzz, Ziggy, Studio Clean, any other pitch type, a bank at rest) takes the single-core path.

**Split adaptation** (`wp4_after` in `px_audio.h`): the first band of the helper's range `px_wp4_m` starts at 14 (of 36) and is adapted every 16
blocks so that the master's wait at the join and the helper's idle time are both small (helper finish vs master finish, both passes summed,
divided by one band's cost on both sides; step <= 3, bounds 2..34). It is a throughput balancer, not a correctness mechanism: every `m` is
bit-identical.

**Kernel style.** Short loops over bands and steps (W0/W1 class); no unrolled W2/W4-style bodies. The kernels (`erb_l_b1`, `erb_l_b2`,
`erb_l_pass`, `erb_octaves_par`, `px_wp4_lane_b`) are in the RAM code window like the rest of the audio path.

**Unchanged:** clock, voltage, regulator, watchdog, audio buffering, the mailbox and its retirement path, every pitch algorithm, the shared
engines.

## 3. Files

| file | change |
|---|---|
| `engine/px_erb_par.h` | new: the kernel, job struct (in `PX_POOL_TAIL`), hooks, eligibility |
| `engine/px_erb.h`, `px_dsp.h`, `px_dsp.c` | flag default 0, hook declarations, `px_wp4_stat_t`, `pitch_run` branch, `px_engine_wp4_wants` |
| `firmware/px_audio.h` | `wp4_fork` / `wp4_join` hooks, the wants path in `a_block`, `wp4_after` |
| `firmware/px_e3.h` | six more CPU0 metrics under the flag: `W_MAKE` (dsp_block makespan), `W_JOIN0/1` (join waits), `W_RED` (serial tail), `W_FELL` (passes the master finished itself, 0..4 a block), `W_M` (the split) |
| `firmware/build.sh`, `firmware/openpocket.c`, `tools/op.mjs` | RAM lists, flag default, `package-wp4` (E3 + WP4, version 118) |
| `tools/research/e3/e3dump.mjs` | reads the longer record (page count from the header's metric count) |
| `tests/engine/wp4_erb_test.c`, `tests/run_tests.sh` | the parity test (also built with ThreadSanitizer) |

E3's CPU1 metrics (`C1_RUN`, `C1_PICK`, `C1_TURN`) then describe the helper's passes (two jobs a call, so `n` doubles); `C0_WAIT` includes both
joins. The `W_*` per-call figures (`W_JOIN0/1`, `W_RED`, `W_M`) sample the block's second engine call.

## 4. Measured on the host

All with the pedal's arithmetic (`-fno-builtin -ffp-contract=off`, `firmware/px_math.c`).

| check | result |
|---|---|
| `tests/engine/wp4_erb_test.c`: 9 presets (POLY OCTAVES, no -24, +1 only, -1 only, -24 only, RANGE 0 (gate off), 50, 1, bank at rest) x voices-on/off mid-run x splits m = 0,1,4,10,13,20,25,26,40 (>= 36 = all on the master) x {serial, helper inline, helper on a second thread, helper dies after 0/4/8/0 bands}, with a 60-block digital-silence segment; hashes every output block **and the whole `erb_pitch` state** against `px_wp4_on = 0` | all bit-identical |
| same, ThreadSanitizer; ASan + UBSan | clean |
| negative controls (mutated kernel: gate step index, neighbour refresh step) | caught by the test |
| `tests/equiv.sh HEAD` with `-DPX_WP4_ERB=1 -DPX_WP4_ON_DEFAULT=1` (the whole engine in two-range mode) | identical, 1032 runs, 44,055 calls through the two-range path |
| `tests/protected.sh --golden`, same flags | identical to the stored hashes, 936 + 472 runs |
| `tests/pitch_qa.sh HEAD -- --bit-exact`, same flags (PL-1) | 0 worse, 0 better, 586 within tolerance, 105 hashes same / 0 changed |
| full `tests/run_tests.sh`, flag off | passes (the committed wasm engine was rebuilt: binary byte-identical, only `px_engine.wasm.sources` changed) |
| flag-off identity, images rebuilt after all edits | plain `openpocket.bin` 27ac21d2401fb49e..., BlackBox_1005 7247ec2aa669a271...; E3 `openpocket-e3.bin` 820fe5ba..., BlackBox_1007 725b0ab6c4250fe9...: **unchanged** |

The host test cannot show timing, cache or bus behaviour. It shows that the arithmetic, the ordering and the failure recovery are right.

### 4b. The on-device parity image (flag `PX_WP4_CHECK` / `OP_WP4_CHECK`, `package-wp4-check`, version 1019)

A USB reamp/TESTSIG capture cannot prove sample-exact parity: where the input stream starts against the engine's 64-sample call and the
decimation phase differs on every start, so two captures never line up bit for bit. So parity is checked **on the chip**, against the original
code: every 64th two-core call, CPU0 copies the bank's state (2,168 B) and the 64 input samples before the call and keeps the output and a hash
of the state after it; CPU1 then runs the ORIGINAL single-core `erb_octaves` on the copy and compares every output word and the final state, bit
for bit. The verdict goes to E3 (`W_CHK`: n = checks, `over` = checks that differed, `max` = the worst; `W_CHK_NV` = samples without a verdict:
CPU1 busy or retired, or a knob changed under the check). This tests the real two-core band split on the real chip (cache lines shared at the
band boundary, the mailbox, CPU1's code) against the proven bank.
It is a correctness image, **not a timing image**: CPU0 waits for a pending check at the start of the next block, which costs time on sampled
blocks. Timing is read only from 1018. Host: the checker matches 5,476 sampled calls with 0 mismatches and flags all 5,476 when the output is
tampered; ThreadSanitizer clean. Sizes: flash image 250,556 B, RAM code 51,508 B, pool tail 29,140 B. 1018 is byte-identical with and without the
check code in the tree (f8a741d9...).

## 5. Size (builds, `tools/op.mjs`)

| image | flash image | RAM code window | pool tail | RAM total |
|---|---|---|---|---|
| plain (release, flag off) | 242,172 B | 44,316 B | 1,024 B | 56,740 / 98,304 B |
| E3 (the matched baseline, 1007) | 243,864 B | 45,184 B | 1,024 B | 57,172 B |
| E3 + WP4 (1018) | 249,688 B | 50,908 B | 26,412 B | 57,528 B |

WP4 over E3: +5,824 B flash image, +5,724 B RAM code (35,096 B of the window free), +25,388 B pool tail (192,236 B left before the RAM code), +356 B
other RAM. `tools/check_calls.py`: no direct flash/RAM call. Stack: the master runs the engine on the interrupt stack as the existing CPU0
fallback does; the additions are a 256-byte block in `pitch_run` and small frames (read `irqStackFree` from PING: it was 7,616 B).

## 6. Risks and what is not covered

- **A CPU0 fault is a pedal reset and is not retirable.** In the existing design a CPU1 fault retires CPU1 and CPU0 carries on. In design B CPU0
  is the master inside the interrupt: the helper's loss is recoverable (join < 0, the master finishes the range, later blocks single-core), a
  master fault is not.
- **The interrupt runs long.** In the wants path the audio interrupt holds CPU0 for the block's whole DSP time, like the existing fallback.
  UI/USB/MIDI on CPU0 get what is left. The 85 % shed/bypass judge still applies (`dsp_load` is unchanged).
- **Two cores on one structure.** Bands [0,m) and [m,36) touch different words of `erb_pitch` (z1, z2, up_env, low_env, pg1, pg2 are floats; the
  byte arrays are staged), but neighbouring bands share cache lines. Whether the cache and bus behave is exactly what the hardware run decides;
  the host cannot. The 4 joins a block add sync cost the probe estimated, not measured.
- **Join timeout 8 ms** (`FM1_CPU1_TIMEOUT_US`) is unchanged; a late helper retires CPU1 as today.
- The kernel stores a 15 KB history and 10 KB of terms per call: extra memory traffic that the single-core bank does not have. Whether the second
  core's gain exceeds it is a measurement.
- `px_wp4_stat` timestamps are the second engine call's. Per-block figures are per 128-frame block, per-call figures sample one of two.
- Only POLY OCTAVE 2 at CHARACTER 0 (eligible voices) is supported. Poly Fuzz (`ofz.erb`, non-SPLIT) is the next workload if this one works, and is
  not started.
- No production claim: acceptance needs 3 physical cold starts and a 60-minute soak; probe soaks are not qualification.

## 7. Hardware comparison plan (requires the owner's approval; nothing is flashed until then)

Matched images, same clock/voltage/regulator/watchdog, one change: **baseline = E3 image BlackBox_1007; candidate = E3 + WP4 `BlackBox_1018`**
(`node tools/op.mjs package-wp4`; identity 1018), plus the parity image 1019 once (correctness only). Presets: Poly Octaves (18) is the subject; Poly Fuzz, Ziggy, Studio Clean as regressions (they
must show the existing path, `W_*` n = 0). A-B-B-A, read with `tools/research/e3/e3dump.mjs`, 10 minutes a state for the A/B reads (routine soak
rule). Per state, the same TESTSIG/guitar-equivalent input:

| quantity | source |
|---|---|
| CPU0 useful + waiting time; CPU1 time | E3 `C0_ENC`, `W_MAKE`, `W_JOIN0/1`, `C1_RUN` |
| DSP critical path | `W_MAKE` (candidate) vs the job's `C1_TURN` (baseline) |
| average / worst deadline utilisation | PING `load`, `peak`; E3 window means and `lsum_max` as % of the 2,902 us period |
| sync / contention cost | `W_JOIN0/1`, `W_RED`, `C1_PICK`, `W_FELL` |
| the split's settling | `W_M` |
| faults, rejected, late blocks | E3 header `late`, `fm1_cpu1_mb.rejected`, fault count, `W_FELL` |
| numerical parity | the parity image 1019 (4b): `W_CHK` over = 0 for the whole run, n in the thousands; the same on the cold start. An audible check by ear/USB capture is secondary (not sample-exact by construction) |
| RAM + firmware size | section 5 |
| latency | unchanged by design; confirm with the USB loopback figure |

Acceptance for the experiment: parity exact (or any difference explained), no faults/rejected/late blocks, and a measured reduction in average and
worst utilisation over the baseline. If it fails: diagnose the specific implementation failure (join cost, contention, memory traffic, a
fault) before deciding anything; do not repeat the W2/W4 synthetic experiments unless the real implementation shows a related failure.
Restore the production image 1006 afterwards and verify it:

```
B=~/Documents/GitHub/Ultrarig/research-private/evidence/wp1-hw-ab/backup
node tools/op.mjs flash --confirm-flash --package $B/BlackBox_1006.fwsc --manifest $B/manifest.json
node ../openpocket-iolat/tools/research/iolat/backup.mjs     # presets against presets-before.json
node tools/research/c2probe/c2ping.mjs                      # second core ON
```
