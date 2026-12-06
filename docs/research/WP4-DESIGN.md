# WP4: concurrent DSP on CPU0 and CPU1 (design, not implemented)

Branch `wp4-dual-core` from main 8a4b0ed. Nothing here is built or flashed. Baseline for performance and audio: main /
BlackBox_1006 at stock 360 MHz. Every figure not taken from WP2 hardware measurements is labelled **ESTIMATE**.
Line numbers refer to this tree.

## 0. Corrections to the brief (from the code)

- **The DSP hot path runs from RAM, not flash.** `firmware/build.sh:77-88` renames the sections of `px_engine_part`,
  `pitch_run`, `erb_octaves`, `erb_bank`, `drive_buffer`, `gate_run`, `bs_run`, `dsp_block`, `fm1_cpu1_wait` and ~35
  others to `.ram_text.dsp.*`, placed in RAMTEXT (`firmware/app.ld:19,31`, 0x15000 bytes). The comment in
  `fm1_cpu1.h:21` ("the job itself runs from the flash") is the generic BSP text. **Exception:** non-inlined callees
  that are not in the list stay in flash, e.g. `triode_block` (`engine/px_drive_os.h:215`, `noinline`, absent from
  `build.sh:80-84`). Whether `fx_tick`, `pxp_ff_tick`, `pxp_vw_tick`, `as_tick`, `bst_tick` are inlined is not
  verifiable without the map file (open question Q3).
- **Memory facts (handbook, not measured by us):** no data cache in front of SRAM; the instruction cache (flash XIP)
  is shared by both cores; RAM code fetches ~1.5 cycles/word; "cores do not slow each other's accesses"
  (`Ultrarig/research-private/optimisation-register.md` P1-3; `docs/HARDWARE-HANDBOOK.md:46-50,454`). The last claim
  is the one WP4 depends on and is unverified for two cores both running RAM code against POOL data.
- **"Independent voices" in Poly Octaves.** Preset 18 is `PX_PIT_POLYOCT_HQ` (`engine/px_dsp.c:723`). It does not run
  voice loops; it runs one ERB filter bank (`erb_octaves` -> `erb_bank_t`, `engine/px_erb.h:223-360,414-440`) whose
  octave voices are reductions over the same bands. The parallel axis is **bands**, not voices. Independent voice loops
  exist only in the delay-line shifters (`ps_voice_run` over `e->ps_nv`, `px_dsp.c:2368-2370`).
- **ERRATUM (WP4 implementation): section 1.3a's "POLYOCT HQ has no cross-band terms" is wrong for the preset.** Poly Octaves (18) is POLY OCTAVE 2
  (since v105): the SPLIT bank with `pog_weights` neighbour terms and the RANGE gate active at the factory RANGE 100. The non-SPLIT POLYOCT bank is
  no longer a user type; only OCTFUZZ (Poly Fuzz) has it. The implemented split therefore runs two band passes with a serial gate sequence between
  them (docs/research/WP4-IMPLEMENTATION.md section 1).
- **`g_eng` is ~250 KB in POOL** (`firmware/px_audio.h:80`); a scratch copy of the engine for a probe does not fit.
- **The part argument is dead:** `PX_PART_ALL` only (`px_dsp.h:395`, `(void)part` at `px_dsp.c:2557`).

## 1. Dependency analysis

### 1.1 Current schedule (verified)

`a_enc` -> `a_block` (`px_audio.h:304-344`): `a_collect` (previous job), input conversion, tuner capture, `a_commit`,
`fm1_cpu1_run(dsp_job)` (`:336`), return. `a_dec` -> `a_send` (`:345-366`): `a_collect` -> `fm1_cpu1_wait`
(`:251`), then copies `a_res` to the output. So CPU0 publishes, leaves, re-enters for `a_dec` within microseconds
(`px_aorder.h:4-19`) and spins for the job. `dsp_job` = `dsp_block` (`:150-162`): `a_commit`, two calls of
`px_engine_process` on 64 frames (`:155-156`, `A_FR`=128 at `:76`), `dsp_out` (NaN net, mutes, fade, volume glide,
soft clip, conversion; `:163-216`), `dsp_load` (load, peak, xrun, shed judge; `:217-232`). Wait failure: the block
is lost and CPU0 goes single-core (`:251`, `a_c1_off`).

`px_engine_part` (`px_dsp.c:2509-2886`) per 64-frame call:
1. `px_tick` (`:2511`, body `:1975-1992`): BST edit, the 40-field glide (`GL_F`, `:1843-1856`, one shared counter
   `gl_left`), per-block fades `bf/bfa/bfd`, and `run.on[b] = 0` when a fade-out ends.
2. Plan: block list `st[]` from `e->ord` and `run.on`, trims `tr[]` that read gliding fields of COMP, MOD, PITCH,
   SFX, SYN (`:2522-2555`).
3. Input stage on `xb[64]` (`:2561-2571`): DC blocker, global HP, `hum_input` (in place, `:2199-2222`),
   `suppressor_detect` -> sidechains `sg[]/hf[]` (`:2570`), `triode_block` (`:2571`).
4. The chain, block by block over 64 samples (`:2572-2868`), each with optional fade mix (`dryb`, `:2579-2580,
   2861-2866`) and timing into `e->pf[b]/pfs[b]` (`:2867`).
5. Output stage (`:2869-2884`): global EQ, output DC, `patch_g`, global limiter, soft limiter.

### 1.2 Coupling table

| stage / block | state | cross-block coupling | in-place `xb` | recursive (no time split) |
|---|---|---|---|---|
| px_tick | `bf/bfa/bfd/run.on`, 40 glide fields across COMP, triode, PITCH, SFX, FILTER, SYN, DRIVE(ofz), MOD, `patch_g` | writes fields read by every block; one `gl_left` (`:1979-1983`) | n/a | per-tick sequence |
| input DC/HP/hum/triode | `dc_*`, `g_hp`, `hum*`, `triode.*` | `triode_block` uses static `px_os_u/px_os_d` (`px_drive_os.h:119,161,217`), shared with DRIVE oversampling | yes | yes |
| suppressor detect | `e->suppressor.*` | produces `sg/hf` for GATE wherever GATE sits in `ord`; GATE's `suppressor_sample` writes other fields of the same struct (`:2190-2197`) | reads only | yes |
| GATE | `gate_*` | consumes `sg/hf` | yes | yes |
| COMP | `cmp_*`, look-ahead ring | trim from `cmp_mix` | yes | yes |
| PITCH | `ps_*`, `erb_pitch`, `pog`, lowest | scratch `px_run_y[0]/px_ps_xs[0]` (`:2126-2127`); writes `e->dn` (`:2290-2372`) | yes | yes (rings, bank) |
| SYN | `bs`, organ, `sqs` | scratch `px_run_y[1]/px_ps_xs[1]` (disjoint from PITCH) | yes | yes |
| SFX, FILTER, BST, EQ, MOD | own sub-structs | none found beyond `e->dn`, trims, glides | yes | yes |
| DRIVE | `ff`, `ad`, `ofz` | `drive_buffer` uses static `px_os_d/m/t` (`px_drive_os.h:119,145,161`) | yes | yes |
| output stage | `g_eq`, `odc_*`, `g_lim_g` | `patch_g` glides | yes | yes |
| anti-denormal `e->dn` | one float | written per sample by the loops at `:2563,2619` and by run routines; read at `:2564,2631` | | |
| firmware | `a_commit` writes the engine (knobs, globals, unshed), `dsp_load` calls shed (`px_audio.h:126-131,226-230`) | must run with no lane active | | |

No tracker or analysis state is shared between PITCH and SYN in this tree: they use disjoint scratch indices and
separate state (`px_banksyn.h` has no reference to `ps_*` or `erb_pitch`; grep). Every block is recursive, so a
64-frame sub-block cannot be split in time, and sub-block B always depends on A's final state for every block.

### 1.3 The four kinds of parallelism

- **(a) Intra-block data parallelism.** ERB bank: per bank step, band i updates only `z1[i], z2[i], quarter[i],
  half_phase[i], up_env[i], low_env[i]` (`px_erb.h:240-347`); outputs are sums over bands in index order
  (`raised`, `lowered`, `raised2/3`, `mid8`). Cross-band terms: `use_sel` prefix sum `below` (`:254-266`, LOWEST HQ
  only; `low_sel=0` for POLYOCT HQ, `px_dsp.c:945`), the POLY2 range gate (`:228,327-353`, SPLIT only) and
  `pog_weights` neighbours (`:368-384`, POG only). For POLYOCT HQ and OCTFUZZ the bands are independent apart from the
  ordered sums. Delay-line voices (`ps_voice_run`) are independent apart from the ordered `y[k] +=` and scratch `xs`.
  Bit-exactness needs the reductions done in the original order from stored per-band terms.
- **(b) Pipeline parallelism.** With the I/O structure unchanged, the only bit-exact pipeline is across the chain
  over the two existing 64-frame sub-blocks: stage 1 = blocks before a split index, stage 2 = the rest. S1(B) and
  S2(A) touch disjoint state and can overlap. No added latency. A block-granular pipeline (one 128-frame block of
  extra latency, 2.9 ms) changes the I/O latency structure and still gives nothing for a single dominant block:
  rejected.
- **(c) Functional offload.** The only analysis that can run beside the chain is `suppressor_detect` (and
  `hum_detect` when HUM is AUTO): small, preset-specific. No housekeeping in the audio path is large enough to matter.
- **(d) CPU0 during the wait.** CPU0 is idle for 59-72 % of the period on heavy presets (WP2-FINDINGS:17). Any of
  (a)/(b) is how that time becomes audio capacity; "yield to the main loop" gives UI time only.

## 2. Synchronisation and contention cost model

**Measured (WP2, E3):** pickup C1_PICK 0.12 us mean (window lsum 2,863 ticks / 1,024 jobs = 2.8 ticks); WAIT = RUN -
1 us; ENC 68.5 us (2.4 %); E3 hooks 0.1-0.13 us each; period 2,902.9 us (69,648 ticks).
**Not measured:** cost of one `csync`, cost of a second publish/wait per block, cross-core contention.
**ESTIMATE:** a handoff (`fm1_cpu1_run` with check + 2 `csync`, pickup, `fm1_cpu1_wait` exit) h ~ 1-2 us
(0.03-0.07 %); negligible next to contention.

Contention is modelled as a slowdown factor sigma >= 1 on work while both cores compute (sigma0 for CPU0, sigma1 for
CPU1). Sources: SRAM bank/bus arbitration for RAM code fetch and POOL data; the shared i-cache for the flash-resident
remainder (`triode_block`, unknown inlining); the shared FFT unit (not used by any shipped effect:
optimisation-register P1-2, so excluded). **sigma is the unknown that decides WP4.** Range carried: 1.0 (handbook
claim) to 1.3 (**ESTIMATE**, pessimistic).

Deadline: CPU0 must have the block before `a_send` copies it; completion = ENC + makespan T. Today T = J (CPU1 RUN).
Worst measured J: Poly Octaves window ~74 %. Shed acts at 85 % (`dsp_block` `lim` 85u, `:161`).

**Formulas** (all % of period; s = serial non-lane work per block (commit, plan, `dsp_out`, load), **ESTIMATE** 1.5;
h = handoffs):
- Two-stage pipeline (A), stage loads a, b per 128-frame block:
  T_A = s + a/2 + sigma * max(a/2, b/2) + b/2 + 2h. Ceiling at a = b, s = 0, sigma = 1: 4/3 = 1.33x.
- Band split (B) of a kernel of load K with serial share q (decimate, upsample, mix) and reduction r:
  T_B = J - K + qK + sigma * (1-q)K/2 + r + 2h.

**Per preset** (J and block shares measured; splits and q, r **ESTIMATE**):

| preset | J | A: best (sigma 1) | A: realistic (sigma 1.15) | B: best (sigma 1) | B: realistic (sigma 1.2) |
|---|---|---|---|---|---|
| Ziggy (28, user preset; order unknown) | 59.3 | a 21.8, b 36: T 48.4, 1.23x | T 51.1, 1.16x | no ERB | - |
| Poly Fuzz (8, OCTFUZZ) | 43.4 | split inside DRIVE after the bank (`px_dsp.c:2585-2589`), bank share p 0.3-0.6: T 33.4-36.5, 1.19-1.30x | T 35-38, 1.14-1.24x | bank K ~ 40p, q 0.15: T ~ 33-38, 1.15-1.3x | 1.1-1.25x |
| Poly Octaves (18, POLYOCT HQ) | 71.7 (74 worst) | a ~2, b ~68: T ~ 70.6, 1.02x | ~1.0x | K 68, q 0.15, r 2.5: T 45.3, 1.58x | T 51.1, 1.40x (worst window ~53) |
| Studio Clean (2) | 5.2 | fixed cost dominates; < 0.5 % gain | ~0 | none | - |

Worked example, Poly Octaves B realistic: 71.7 - 68 + 0.15*68 + 1.2*0.85*68/2 + 2.5 + 0.1 = 51.1.
Worked example, Ziggy A best: 1.5 + 10.9 + max(10.9, 18) + 18 = 48.4 (a = 59.3 - 1.5 - 36 = 21.8 with BST in stage 1,
b = DRIVE 35 + FILTER 1; assumes DRIVE late in the chain, which is not verified).

Honest reading: A helps chains with two or more heavy blocks (Ziggy-like), ceiling 1.33x; it does nothing for a
preset dominated by one block. B helps exactly the presets that set the worst case today (ERB users), ceiling ~1.7x
for that block; it is kernel-specific (five types share `erb_octaves`: POLYOCT HQ, POG HQ, POLY2 HQ, LOWEST HQ,
OCTFUZZ), and LOWEST HQ / POLY2 / POG carry cross-band terms (1.3a) that need extra passes.

## 3. Candidates

Shared prerequisite for every candidate: **CPU0 becomes the master of each block** and forks pieces to CPU1 with
the existing `fm1_cpu1_run(fn, arg)` / `fm1_cpu1_wait()` (`fm1_cpu1.h:281-332`), unchanged: one job at a time, check
word, retire, FALLBACK=1 (`firmware/openpocket.c:14`). Two jobs per block instead of one. If `run` returns 0 CPU0
does the piece itself (bit-exact, serial); if `wait` returns -1 the block is lost exactly as today (`px_audio.h:251`)
and every later block runs serially on CPU0. No reverse mailbox, no new shared flag polled by CPU1 inside a job, no
interrupt wake.

Ranking = generic benefit x confidence / risk (qualitative; numbers in section 2).

| rank | candidate | presets helped | genuine overlap? | effort | risk |
|---|---|---|---|---|---|
| 1 | A: two-stage sub-block pipeline over the chain | multi-heavy-block chains (Ziggy 1.16-1.23x; Poly Fuzz only with an intra-DRIVE split point); any user chain with balanced blocks; ceiling 1.33x | yes | medium | medium |
| 2 | B: ERB band split (POLYOCT HQ, OCTFUZZ first) | the current worst case (Poly Octaves 1.4-1.58x), Poly Fuzz partly | yes | medium-high | medium |
| 3 | E: delay-line voice split (`ps_voice_run`, HARMONY/DETUNE/POLY SHIFTER) | small presets (WHAMMY job 7 %, register H2) | yes | low | low |
| 4 | C: sidechain offload (`suppressor_detect` beside the chain before GATE) | Noisy Room class only | yes, tiny | low | low |
| 5 | D: run part of the chain on CPU0 *after* CPU1 (shift, no overlap) | none: moves time, T unchanged | no | - | - (rejected) |
| 6 | F: block-granular pipeline (+2.9 ms latency) | not the single-block worst case | yes | high | changes I/O latency (rejected) |

### A: two-stage pipeline

Mechanism (per 128-frame block, all on the existing API):
```
CPU0 (a_block)                                CPU1
commit; choose split k (only here)
tick1(A); plan1(A); S1(A)       -> run S2(A)  S2(A)  (tick2/plan2 values carried in the job descriptor)
tick1(B); plan1(B); S1(B)                      ...
wait S2(A); tick2(B); plan2(B)  -> run S2(B)   S2(B) + output stage + dsp_out + load end stamp
return; a_send: wait S2(B) (as today)
```
Code changes: split `px_engine_part` into `px_lane_pre` (input stage, sidechains), `px_lane_span(e, plan, from, to,
xb, sg, hf)` and `px_lane_post` (output stage) behind a new entry `px_engine_pipe_*`; `px_engine_process` keeps
calling them serially, so the host engine path is one code path. Split `px_tick` into per-block field groups (a
static table block -> glide fields; triode with the input stage, `patch_g` with the output stage); `gl_left` decrement
and k computed once per sub-block in the plan. `e->dn` becomes a local per lane (it is a pure function of k parity).
Per-lane scratch for `px_os_u/d/m/t` (~2.6 KB, POOL; **ESTIMATE** from `px_drive_os.h:119-162`). `xb/sg/hf` handed
over in a per-sub-block lane buffer written by CPU0 before `run` (its `csync`, `fm1_cpu1.h:294`) and read by CPU1
after pickup. `px_audio.h`: `a_block` runs the schedule above under `#if OP_WP4_PIPE` (default 0); `dsp_block`
unchanged for the fallback path. Split k: argmin of max(sum pfs before, sum after) over `ord`, recomputed only at
the 128-frame boundary (moving k while S2(A) is in flight would run a block for B before A).
Parity: same operations per sample in the same order; each block's state touched by one core per sub-block; ticks
are per-field independent. Expect bit-exact; prove with `tests/equiv.sh` for every k and both orders of the
concurrent pair.
Failure modes: a missed field in the tick partition (race, audible only rarely); stack on CPU0 in the ISR (the
serial fallback already runs `dsp_block` there, so the frame is known to fit when fallback has run; open Q6);
partition flapping. Degrades: `run` 0 -> serial on CPU0; retire -> today's lost block, then serial.
E3: new metrics C0_S1 (CPU0 lane time), C1_S2 (CPU1 lane time, both jobs), C0_JOIN (wait for S2(A)), C0_MAKESPAN
(a_block entry to S2(B) completion stamp), split k; E7 unchanged.
Benefit: section 2. Regression risks: register R1-R5.

### B: ERB band split

Mechanism: restructure `erb_octaves2` for one 64-frame call into: decimate all 64 inputs to 16 bank inputs
(serial, the same arithmetic as `px_erb.h:424-429` in the same order), bank over the 16 steps with bands [0, m) on
CPU0 and [m, nb) on CPU1, each storing its per-band terms per step, reduction in band order (bit-exact: each sum is
the same sequence of adds from 0.0f), then upsample and mix (serial). Valid because nothing feeds the bank's output
back into its input within a call and the voice levels are constant within a sub-block (they change only in
`px_tick`). The idle reset (`:419-422`) is evaluated per sample on parameters constant over the call. Start with
POLYOCT HQ and OCTFUZZ (no cross-band terms); POG and POLY2 need `pog_weights` / gate done on the master between
steps; LOWEST HQ needs the `below` prefix in a second pass: defer.
Memory: terms ~ nb x 16 x 4-6 floats per lane, ~6.6 KB (**ESTIMATE**), POOL or CRAM (open Q5).
Parity: `tests/equiv.sh` plus `tests/pitch_qa.sh` (identical metrics expected).
Failure: wrong ordering of a reduction (bit diff, caught by equiv); scratch overflow. Degrades like A.
E3: C0_BANK, C1_BANK, C0_JOIN per call.

### E, C (low value, kept for completeness)

E: voice v >= 1 on CPU1 into its own `t[k]`, added in voice order after the join; per-lane `xs` scratch. C:
`suppressor_detect` on CPU1 while CPU0 runs pre-GATE blocks; join before GATE. Both bit-exact by construction; both
help only small presets.

## 4. First experiment: contention probe (OP_C2PROBE)

Purpose: measure sigma0 and sigma1 per preset class before any engine refactor. It decides between A/B and the
fallback.

- **Flag** `OP_C2PROBE` (default 0; flag-off build byte-identical to main, checked like E3). Requires `OP_E3=1`.
  `OP_C2PROBE_W` selects the workload. No change to `fm1_cpu1.h`, clock, voltage, watchdog or audio output.
- **Hook:** `a_block` (`px_audio.h:336-338`), after a successful `fm1_cpu1_run`, on **odd** audio blocks only: CPU0
  runs workload W of fixed size, then returns. Even blocks are the interleaved control (same preset, same seconds).
  CPU0's interrupt time stays enc + max(W, J); cap W at 1,000 us (34 %) so it never exceeds today's wait on the heavy
  presets.
- **Calibration of W alone:** once per 256 blocks, W runs in `a_block` *before* the publish (CPU1 idle-polling, the
  same background it has in production). Gives W_alone.
- **Workloads** (all write only their own scratch, never audio data):
  - W1 `erb`: `erb_octaves` on a private `px_erb_octave` (in POOL) fed with a_in, real RAM code and the shared
    coefficient tables. The realistic case for B.
  - W2 `drive`: `drive_buffer` on a private `px_drive_state` with private scratch (needs the per-lane scratch of A,
    so build it with a probe-only copy of the buffers). The realistic case for A.
  - W3 `flash`: the same float loop as a function kept out of `RAM_DSP` (flash, through the shared i-cache).
  - W4 `stream`: read-modify-write sweep over 16 KB of POOL (bus/SRAM bank pressure).
- **Records (E3 extension, 2 new `e3_t`):** C0_PROBE (W's time concurrent), C0_PROBE_ALONE; C1_RUN split by block
  parity (C1_RUN_P for probe blocks). Read with `tools/research/e3/e3dump.mjs` (new metric names), presets 8, 18, 28,
  2, 150 s each, then repeat with USB reamp.
- **Derived:** sigma1 = mean C1_RUN_P / mean C1_RUN (even); sigma0 = C0_PROBE / C0_PROBE_ALONE, corrected for the
  part of W that ran after the job ended (W > J on Studio Clean: report it separately).
- **Pass/decision thresholds** (W1 and W2, worst of the four presets):
  - sigma0, sigma1 <= 1.10: proceed with the primary (A, then B). Expected gains as the section 2 "best" column.
  - 1.10 < sigma <= 1.30: proceed with B first (largest gain survives: Poly Octaves >= 1.3x at sigma 1.3), A only for
    chains where the model gives >= 10 %.
  - sigma > 1.30 on W1/W2, or any late block, rejected job, misread or GAP max > 2,915 us: stop the dual-core
    work; take the fallback.
  - W3 >> W1 (flash slower under concurrency): every lane function must be in `RAM_DSP`; check the map before A/B.
  - W4 informs only (worst-case data pressure).
- **Safety:** 600 s soak per image with the WP3 protocol (three cold starts, E7 verdict), flash approval required.

## 5. Recommended architecture

**Primary: CPU0-master fork-join over the unchanged mailbox, with A (pipeline) as the generic mechanism and B
(ERB band split) as its first kernel extension.** Two forks per block. Single-core fallback is the existing serial
path, unchanged.

**Fallback (if the probe shows sigma > 1.30, or A/B fail parity or soak):** keep the production single-job schedule
(byte-identical), and spend WP4 effort on per-kernel single-core work under E3 (WP2-FINDINGS item 3). No dual-core
change ships.

Implementation steps (each small; each needs its host test green before the next):

| step | change | host test | hardware acceptance |
|---|---|---|---|
| 0 | probe (section 4) | build flag-off byte-identical | soak per section 4; decision |
| 1 | `e->dn` local per routine; per-lane `px_os_*` scratch (lane 0 = existing) | `tests/run_tests.sh`, `tests/equiv.sh main` identical | none (byte-identical behaviour; optional E3 A/B: load within 1 %) |
| 2 | split `px_engine_part` into pre / span / post; `px_engine_process` calls them serially | `equiv.sh main` identical; golden `tests/engine/protected_golden.txt` | E3 A/B: RUN within 1 % (call overhead) |
| 3 | split `px_tick` into per-block field groups + plan struct (k, gl step, fades, trims) | `equiv.sh` identical; new host test: every field of `GL_F` assigned to exactly one group (static assert / table walk) | none |
| 4 | host lane emulator: runs S1(A), S1(B)/S2(A) in both orders, S2(B), for every split k | identical hashes to serial for all 852 equiv runs x all k; pthreads build under ThreadSanitizer, no report | none |
| 5 | firmware `OP_WP4_PIPE` (default 0): schedule of section 3A in `a_block`, E3 metrics, k fixed from `pfs` at block boundary, auto-off to serial after 8 blocks with makespan > serial estimate | `tests/test_e3.c` extended; `tests/test_aorder.c` (late/early order) still green | per-core utilisation from C0_S1/C1_S2; peak and late blocks (0); GAP max <= 2,915 us; output parity: USB-reamp capture of a DI loop, sample-identical to main on the four presets; three cold starts; 600 s soak; production later: 60 min soak |
| 6 | B for POLYOCT HQ and OCTFUZZ (`OP_WP4_ERB`) | `equiv.sh` identical, `pitch_qa.sh` identical | as step 5; Poly Octaves worst window target <= 55 % (**ESTIMATE** from section 2) |
| 7 | optional E, then POG/POLY2 cross-band passes | as 6 | as 5 |

Output parity on hardware: the capture method in `tests/test_usb_audio.c`/USB reamp gives a bit comparison only if
the input is deterministic; use OP_TESTSIG (`px_audio.h:266-303`) on both images and compare the USB capture hashes,
or accept a per-block hash recorded in E7 (open Q7).

## 6. Risk register and invariants

| id | risk | likelihood | effect | detection / mitigation |
|---|---|---|---|---|
| R1 | contention sigma larger than the probe shows under real lane code | medium | gains shrink; T could exceed J slightly | E3 makespan; auto-off to serial (step 5) |
| R2 | unprotected shared field (tick partition, scratch) | medium | rare bit errors, clicks, hard to reproduce | static field table, TSan host build, equiv for all k |
| R3 | more CPU1 reads of CPU0-written RAM per block (lane buffers) under the known misread | low-medium | corrupt audio on susceptible units, not caught by the check word | same exposure class as `a_in` today (128 floats); add a per-buffer checksum in the job descriptor (CPU1 verifies, refuses -> serial) |
| R4 | longer CPU0 ISR body in `a_block` (lane work before return) | low | USB/TIMER5 preempts as today; main loop gets more time, not less | C0_GAP, ENC, UI responsiveness |
| R5 | shed/load semantics change (pct is now makespan) | medium | shed may trigger at a different point | define pct = makespan; compare shed counts vs main |
| R6 | lost-block behaviour on retire leaves lane state half-advanced | as today | one click, then serial | identical class to today's `a_c1_off` |
| R7 | ERB scratch placement (CRAM is served by the cache controller) | low | i-cache interference | probe W3/W1 placement variant |

Must NOT change: `fm1_cpu1.h` (mailbox words, check word, csync placement, timeout 8 ms, retire, bar, FALLBACK=1);
the single-core fallback path (`dsp_block` on CPU0); clock (360 MHz), voltages, regulator; watchdog mode; interrupt
wake (parked); I/O latency structure (block in `a_block`, out in the same interrupt sequence via `a_send`,
`px_aorder.h`); effect algorithms and output (bit-exact target; any deviation is a defect, not a tolerance); 64-frame
`px_tick` cadence; `dsp_out`; E3/E7 flag-off byte identity.

## 7. Open questions only hardware (or the map file) can answer

- Q1 sigma0/sigma1 for RAM code + POOL data on both cores (the probe).
- Q2 cost of a second publish/wait per block (C0_JOIN with an empty S2 job).
- Q3 which lane callees are in flash (`openpocket.map`: `triode_block`, `fx_tick`, `pxp_ff_tick`, `pxp_vw_tick`,
  `as_tick`); RAMTEXT free space after adding lane functions (brief says ~41 KB; not verified here).
- Q4 internal split of DRIVE OCTFUZZ (bank vs `drive_buffer`) and of PITCH POLYOCT HQ (bank vs half-band filters):
  needs `px_clock` stamps inside the block (E3 debug build).
- Q5 POOL free space for ~10 KB of lane/term scratch, or whether CRAM is safe for it under concurrency.
- Q6 CPU0 ISR stack headroom with lane code (fallback exercises it; was fallback ever run on this tree on hardware?).
- Q7 a deterministic on-device parity check (TESTSIG + capture hash, or an E7 per-block hash).
- Q8 Ziggy's chain order (user preset 28): decides whether DRIVE lands in stage 2 and the A estimate holds.
- Q9 whether more CPU1 reads of shared RAM per block change the misread rate on susceptible units (needs one).
