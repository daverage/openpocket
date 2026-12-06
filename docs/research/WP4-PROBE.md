# WP4 contention probe: first hardware results, the CPU1 fault, and the revised probe (for review, nothing flashed)

Branch `wp4-dual-core` (base main 8a4b0ed), worktree `~/Documents/GitHub/openpocket-wp4`. Nothing committed, pushed or merged.
Production firmware is unchanged (flag-off byte identity, section 6). The pedal is back on production **BlackBox_1006**
(sha256 26f17405…), 52 presets and slots identical to the pre-test backup, global settings as before (section 7).

## 1. Summary

- The first probe image (**BlackBox_1014**, approved for flashing) ran on hardware. Studio Clean completed all four workloads.
  On Poly Fuzz, W0 (ERB, flash code) and W1 (drive, RAM code) completed one 3072-block segment each, and **W2 (64 biquads of flash
  code on CPU0) made CPU1 hardware-fault** a few blocks into its segment. The engine's own supervisor retired the second core
  (`gave_up = 4` FAULT, `faults = 1`), the pedal carried on single-core, **0 late blocks, 0 xruns**, and the probe aborted as designed.
  Poly Octaves and Ziggy never ran (the second core stays off until the pedal is power-cycled).
- **Measured so far, no contention beyond noise:** sigma1 (CPU1's job slowed by CPU0's workload) is 1.00 to 1.01 for W0, W1, W2 and W3 on Studio
  Clean and 1.00 to 1.01 for W0 and W1 on Poly Fuzz (a 1.28 ms job); sigma0 (the workload slowed by CPU1) 1.00 to 1.02. Only W3 (a deliberately
  bus-heavy RAM sweep) lengthens CPU0's own makespan, by what its own work takes.
- **The fault is a finding, not yet an explanation.** The fault registers (PC, RETS, DBG, EMU) live in a RAM struct the 1014 image does not
  report, and they were gone when 1006 was flashed. What the probe did record (section 4) cannot tell the hypotheses apart.
  The revised probe (**BlackBox_1015**, built, host-tested, **not flashed**) records all of it and lets W2 be run alone, beside its RAM twin W4.
- No architecture recommendation yet, and the revised projections wait for Poly Octaves and Ziggy. What the fault changes is in section 8.

## 2. What ran (1014)

Method as in `WP4-DESIGN.md` and `firmware/px_c2probe.h`: on a probe block CPU1 runs the normal job (in production the whole chain) while
CPU0 runs a private workload in short chunks until the job completes; on a control block CPU0 does not. Probe and control alternate by block
parity, the assignment flips every 256 blocks, order ABBA. Per block: CPU1's job time, makespan, publish / pick / detect / wait costs; per
chunk: CPU0's time beside CPU1 against alone (at boot and in service).

Workloads: W0 the production ERB bank (`erb_octaves`, flash-resident `erb_octaves2`) on a private state; W1 the production Fuzz Face clipper
with oversampling on private state; W2 64 biquads written out, 5928 bytes of **flash** code; W3 a 16 KB read-modify-write sweep of POOL.

Raw evidence, kept: `docs/research/wp4/c2-pilot-2026-12-06T1319Z.log` (Studio Clean, full decoded record), `c2-run1-2026-12-06T1320Z.log` (Poly Fuzz),
`c2-crash1-raw-2026-12-06T1338Z.json` (the aborted record's 7152 raw words and the last PING, read before 1006 was restored); copies in
the maintainers' local evidence store. The first pilot attempt (`…T1314Z`) completed on the pedal but the driver's wait condition failed
(home preset equal to the target, so `seq` never moved); fixed in `c2dump.mjs` (it now never uses the target as the home preset). Its record was lost
when the preset was restored and a new experiment began; the second pilot repeated it.

## 3. Results

Segment = 3072 blocks (half probe, half control). Job times in us. "alone" = the same chunk on CPU0 with CPU1 idle (boot calibration and in service).

### Studio Clean (slot 2; CPU1 job 151 us; load 5 %; all 8 segments, 0 late blocks, 0 xruns, second core on throughout)

| workload | CPU1 job control / probe (mean) | sigma1 mean / p99 / max | sigma0 vs boot-alone / in service | makespan x (mean / p99) | chunks per probe block |
|---|---|---|---|---|---|
| W0 erb (flash code) | 151.04 / 151.25 | 1.00 / 1.00 / 1.00 | 1.02 / 1.00 | 1.04 / 1.07 | 6 |
| W1 drive (RAM code) | 151.04 / 152.67 | 1.01 / 1.03 / 1.01 | 1.01 / 1.00 | 1.07 / 1.07 | 8 |
| W2 flash (5.9 KB flash code) | 151.04 / 151.12 | 1.00 / 1.00 / 1.00 | 1.01 / 1.00 | 1.03 / 1.04 | 2 |
| W3 stream (16 KB sweep) | 151.04 / 151.18 | 1.00 / 1.00 / 1.00 | 1.01 / 1.00 | 1.62 / 1.61 | 1 |

Synchronisation (mean / max us, control): publish 0.27 / 2.5; pick 0.25 / 0.67; wait 151.0 / 153 (it is the job); detect 1.3 / 4.2 (probe: 8 to 138
mean, which is chunk granularity, a chunk being 20 to 285 us: CPU0 notices the end after finishing its chunk). The "makespan x" figures are CPU0
doing its own work in the block, not CPU1 slowed.

### Poly Fuzz (slot 8; CPU1 job about 1.28 ms; load 44 %; one segment of each of W0, W1 then the fault)

| workload | CPU1 job control / probe (mean) | sigma1 mean / p99 / max | sigma0 vs boot-alone / in service | makespan x (mean / p99) | chunks per probe block |
|---|---|---|---|---|---|
| W0 erb (flash code), 1536 + 1536 blocks | 1275.6 / 1284.8 | 1.01 / 1.01 / 1.01 | 1.01 / 1.00 | 1.01 / 1.03 | 49 |
| W1 drive (RAM code), 1536 + 1536 blocks | 1275.6 / 1280.3 | 1.00 / 1.00 / 1.00 | 1.00 / 1.00 | 1.02 / 1.02 | 63 |
| W2 flash, 3 + 3 blocks, **STOPPED: CPU1** | 1275.3 / 1290.3 | n/a (3 blocks) | n/a | n/a | 17 |

Only one of W0's and W1's two ABBA segments ran (the second halves come after W2). WP2 measured Poly Fuzz at 43.4 % load; these runs show 44 %.

### Not measured

Poly Octaves (18) and Ziggy (28): the probe aborted before them. Block shares per preset (`a_pf`) were captured only for Studio Clean and Poly Fuzz. **No
projection of A or B on a heavy preset can be made from this data.**

## 4. The fault

What the 1014 record holds (decoded from `c2-crash1-raw-…json` and the run log):

- Status: `ABORT`, segment 2 (W2), `k = 5`, `amask 4`, `why [0,0,64,0]` (W2: CPU1), `cpu1 {on 0, rejected 0, faults 1, gaveUp 4}`; `gaveUp 4 =
  FM1_CPU1_FAULT` (`fm1_cpu1.h`: 1 misread, 2 late, 3 barred, 4 fault, 5 silent). **A fault, not a misread (`rejected 0`) and not a timeout.**
- W2 got 3 probe blocks (17 chunks per block on average); the mean "detect" of W2's blocks is 1022 us with a 2974 us maximum
  (against 6 to 20 us for every other workload), i.e. **CPU1 was late or stalled in the last block before the fault was raised** (a job takes 1.28 ms,
  the period is 2.9 ms). Probably not a coincidence; not proof of cause.
- gap max 2903.6 us (one period): CPU0's audio interrupt never ran late. 0 late blocks, 0 xruns, `load 44 peak 45`.
- Studio Clean ran the same W2 code, from the same cold-start flash state, for 3072 blocks without trouble. The difference on Poly Fuzz is what CPU1 runs:
  the whole preset (DRIVE is 40 % of its block time; the OCTFUZZ path calls `erb_octaves2`, 8.5 KB, and the valve path `triode_block`, both flash-resident, WP4-DESIGN Q3; whether this preset's CPU1 job actually executes them was not measured).
- **Not recorded by the 1014 image:** the fault's DBG_MSG / EMU_MSG / PC / RETS / `cpu` field (`fm1_cpu1_fault`, a plain RAM struct), CPU1's stack depth,
  the mailbox words, the branch trace, any supply or clock reading. They cannot be read from the host afterwards and were lost when the pedal was
  re-flashed (as the plan required: restore after preserving all that the image reported).

### What the repository says (no new claims; read for this task)

- `docs/archive/whats-new/WHATS-NEW-v40.md`, `HARDWARE-HANDBOOK.md`: flash code runs through an instruction cache **shared by both cores**; before v40 a
  heavy preset's code did not fit and the cores pushed each other out, which showed up as load, then `BYP`; v40 moved the audio path to RAM (about 75 KB),
  "the stock firmware copies its whole per-sample library into RAM". Open question in the handbook: "the code-cache cost of running the DSP from flash on
  both cores (suspected once, never measured in isolation)": this probe's W2/W4 measure it.
- `fm1_cpu1.h`: a fault the debug unit reports about CPU1 (a fetch outside the PC limits, a bus error) is **taken by CPU0**, so the recorded `pc` / `rets`
  are CPU0's, unless `fault.cpu` is 1. (The 1014 image could not say which.) CPU1 holds, CPU0 retires it at its next look and carries on alone.
- Handbook: "some units misread shared RAM on CPU1 (0x00200000 where 0 is stored, more often under load)"; with the radio on, misreads and a CPU0 bus
  error at an address with bit 21 set were cured only by the stock firmware's whole power set-up. So **supply or clock marginality is a known neighbour
  of this symptom**, and the heaviest sustained current we have asked of both cores together is exactly what W2 adds.
- The CPU1 stack is 2816 B with a hardware limit that traps an overrun (a fault of that kind would also read as a CPU1 fault).

### Hypotheses, ranked by what the evidence supports, with the measurement that separates them

| # | Hypothesis | For | Against | Separated by |
|---|---|---|---|---|
| H1 | Simultaneous flash-code execution on both cores (CPU0 W2's 5.9 KB straight line beside CPU1's flash-resident `erb_octaves2` / `triode_block`) through the shared i-cache / flash controller causes a fetch error or a long stall on CPU1 | the stall before the fault; W2 is the only workload that adds a big distinct flash footprint; W0 uses the same flash code CPU1 uses (shares cache lines) and passed | W2 ran 3072 blocks with CPU1 on Studio Clean (a light preset; how much flash code its CPU1 job executes was not measured); the first 2 W2 job times were normal (1290 vs 1275 us) | **W2 against W4 (same instructions, RAM)**: if W4 is clean on Poly Fuzz and W2 faults, it is the flash code. The fault's DBG bits and the CPU1 trace say what kind |
| H2 | Supply / clock marginality under the highest sustained load of both cores (W2 is dense float code on CPU0 while CPU1 is at 44 %) | handbook: misreads rise under load; bit-21 misread pattern | the pedal ran W1 (heavier by chunk count) without trouble; no readings yet | W4 (same arithmetic, same current) faulting too; the hardware snapshots (clock, VDC14, SYSVDD, battery reading) before and after; a second unit or powering by cell versus USB |
| H3 | A CPU1 stack or guard trap from a deep path that W2's timing happens to hit | a CPU1 fault is how it would read | the stack and guards belong to CPU1's job, which W2 does not touch | CPU1 stack depth in the record |
| H4 | A probe defect: W2 corrupts something CPU1 uses (data race, FP exception, bad pointer) | "do not assume": it is possible | W2 touches `c2p_fz`, `c2p_rng` only (CPU0-owned), runs without trouble beside a light job; a CPU0 FP exception would be CPU0's own fault (crash + bar), not CPU1's `gave_up 4` | the twin checksum (W2 and W4 produce identical numbers), the mailbox and `fn` words, the CPU0 trace |
| H5 | The marginal part is the bus (RAM arbitration) | none specific | W3 (pure bus) is clean on Studio Clean | not W3 on Poly Fuzz yet |

Do not read these as findings: the data does not select one. H1 and H2 are the live ones and the twin is built to split them.

## 5. The revised probe (BlackBox_1015, built, host-tested, NOT flashed)

Everything in `firmware/px_c2probe.h`, `px_midi_io.h`, `openpocket.c` (`c2p_service`), `build.sh`, `tools/research/c2probe/`, behind `OP_C2PROBE`.

1. **Workloads independently selectable.** A Control Change (CC 119, value = bits W0..W4, any channel setting that accepts it) sets the mask; a
   boot selects nothing (the experiment ends at once; nothing probes a preset until asked). A workload not in the mask has no segment.
   `c2dump.mjs --w 0+1+3,4,2` runs every (preset, run) pair as its own experiment, in the order given. A second-core fault ends the pair it happens in and the
   script **stops (exit 4)** with the pair index; the second core stays off until the pedal is power-cycled; then `--from N`. Nothing is retried or worked around.
   At the end the driver sends mask 0 before it restores the user's preset, so nothing probes it.
2. **W4 = W2's twin in RAM.** One inline body expanded twice (`C2P_W2_BODY`): `c2p_wflash` (flash, `0x02002b36`) and `c2p_wram` (RAM code window,
   `0x01c5ff64`), same state, same 16-sample chunk, same scheduling. **Verified byte for byte in the built ELF: both are 5928 bytes and 0 bytes differ.**
   ABBA order is W0 W1 W2 **W4 W3 W3 W4** W2 W1 W0 (10 segments, 3072 blocks each). Each W2/W4 segment resets its state and PRNG first, and the first 4096
   chunk results go into a checksum, so the pedal itself shows whether W2 and W4 computed the same numbers (reader: "IDENTICAL").
3. **The fault's evidence** (main loop, read-only, when a segment set ends or the second core faults, `c2p_service`): DBG_MSG with its CPU1/CPU0 bit
   groups, EMU_MSG, PC and RETS (symbolised with `symbols-1015.txt`), the core that took the exception, the fault count and echoes; the mailbox (request,
   complete, rejected, misread, jobs, function); CPU1's stack depth; the last W2 result and PRNG; CPU0's branch trace; **where CPU0 was** (workload, block,
   chunks in the last loop, time since `a_block` began); and the exact flags the capture saw.
4. **Supply and clock state**: three snapshots (boot, run start, last): the clock and control registers, VDC14, SYSVDD, the P33 analog registers, the boot
   power words, and the battery's ADC reading with the charge bit and gauge, the same set `e7_collect` reads, plus the battery. They are configuration
   plus one analogue reading, not a measurement of the core rail; there is no ADC for that on this board.
5. **One thing that needs your explicit decision: `C2P_ETM1` (default on).** It sets bit 0 of CPU1's branch-trace control, `0x1EEF3C0`, once, after the
   second core is running, and reads CPU1's four last-branch registers after a fault. It is the only way to see CPU1's own place of failure. Its
   address is inferred (CPU1's interrupt bank is CPU0's `+0x200`, as is its EMU bank; CPU0's ETM bank is `0x1EEF1C0`): **unverified hardware assumption,
   a write to a register of the second core.** The capture reports whether bit 0 took (`etm1On`). Build with `-DC2P_ETM1=0` to remove it (the
   fault would then still give DBG, EMU, CPU0's place, the stack and the supplies). My recommendation is to flash with it on; it is yours to veto.
6. **Faults are not suppressed.** No change to `fm1_cpu1.h`, the fault handler, the retirement, the mailbox check or the abort rule (CPU1 trouble still ends
   the whole experiment; every other stop condition still ends only its workload).

Resources: RAM 94,500 of 98,304 bytes (3,804 free; was 86,676 with four workloads: the fifth workload's histograms), RAM code window 59,528 of 86,016.
`c2p_wram` takes 5.9 KB of the RAM code window.

### Proposed run plan (each step one pair, in this order; the pedal needs a power cycle after any step that faults)

| step | preset | workloads | why |
|---|---|---|---|
| 1 | Studio Clean | 0+1+3, 4, 2 | pipeline check of the new image against the 1014 numbers; W4 and W2 each alone |
| 2 | Poly Fuzz | 4 (RAM twin) | does the same code, from RAM, fault? |
| 3 | Poly Fuzz | 2 (flash) | repeat of the fault, now with the full evidence |
| 4 | Poly Fuzz | 0+1+3 | the other workloads' second ABBA halves |
| 5 | Poly Octaves, Ziggy | 0+1+3, 4, 2 | the measurements still owed |

Total diagnostic runtime is well over the owner's 600 s rule. The cold-start and 60-minute soak remain mandatory for any production acceptance, not for this diagnostic.

## 6. Verification

- Flag-off identity (rebuilt after these changes): plain `openpocket.bin` 27ac21d2401fb49e15aaf428c7b863b7604cd75dbfa57d6635dd8e6dfb971682,
  `BlackBox_1005.fwsc` 7247ec2aa669a27143a7e5a69707fec2ce62fd9f90b41c9807f6705c988a9a23 (== main); E3-only `openpocket-e3.bin` 820fe5ba…, `BlackBox_1007.fwsc` 725b0ab6… (== the baseline E3 image).
  **No production byte changed.**
- 1014: sha256 fb9a802fa18699e590533fde500ceb5aec2576a73e92f95413d75f6d3f981f82 (flashed, then replaced by 1006).
- 1015: `BlackBox_1015.fwsc` sha256 23664ecad5bd3fd0b2d6e1bb97ede00de36c5a1c0911bac231a2495188178362, manifest `docs/firmware/c2probe/manifest.json`, symbols
  `symbols-1015.txt`, map `openpocket-1015.map` (same directory, untracked). `flash --dry-run` of 1015 passed ("would update BlackBox_1006 -> BlackBox_1015. Nothing was written").
- Host: `tests/test_c2probe.c` (9062 words, 756 pages: schedule, selection, mask, resets, the F region, stop attribution), `tests/test_c2probe_reader.mjs`
  (layout, fault decoding, symbol lookup, twin checksum), `tests/engine/c2probe_test.c` (two-thread bit parity of the engine beside the workloads). Full suite: see the hand-off.

## 7. Restore

`flash` of the backup `BlackBox_1006.fwsc` (sha256 26f1740572a82a78c690cf5d60fffba9ae40efb992ed0ea13d207bfcf5ab3b3c): "the pedal reports BlackBox_1006".
After: 52 presets and 52 slots equal to `presets-before.json` (JSON-equal), slot 26, tuner 440, hpf 80, EQ flat, limiter 0, tuner lights 1, USB audio on, reamp off,
second core on, load 21 %, 0 xruns. (Files in the maintainers' local evidence store.)

## 8. What this means for A (pipeline) and B (ERB band split)

Nothing is decided; this is what the data does and does not say.

- **Where there is data, the dual-core cost is small.** Two cores doing unrelated RAM-resident work (W1), a bus-bound sweep (W3) and a flash-resident
  kernel that CPU1 also uses (W0) slow each other by 0 to 2 %. B's kernel is W0 (the production ERB code, flash-resident, on private state), and on Poly Fuzz
  it passed 1536 probe blocks with sigma1 = 1.01.
- **The open risk is flash code running on both cores at once**, which is what W2 is and what B (and A, whose second stage would also run flash-resident
  code such as `erb_octaves2`) would do in production. Until W2/W4 are explained, a design that depends on two cores executing different flash code
  simultaneously carries a risk we cannot size: the symptom was a CPU1 fault, which the fallback turns into single-core operation (survivable, not
  acceptable as a product behaviour).
- **Safer reading, already in the repository's history:** v40 moved the audio path into RAM for exactly the shared-cache reason. If W4 is clean and W2 is not, the cheap
  mitigation is the same move for the flash-resident kernels (`erb_octaves2` 8.5 KB, `triode_block` 1.3 KB) before either A or B is built: a single-core
  question too, and not done. If W4 faults as well, the cause is supply / clock, and no code placement fixes it.
- Revised projections (the `T_A` / `T_B` formulas with measured sigma and the shares of Poly Octaves and Ziggy) are **not made**: they need those two presets.

## 9. For your review before any flash

Approve or change: (a) the 1015 image as built (sha above), (b) `C2P_ETM1` on or off, (c) the run plan, (d) that the pedal may be power-cycled between
steps by hand (the second core stays off after a fault until then). Flash command, once approved:
`node tools/op.mjs flash --confirm-flash --package docs/firmware/c2probe/BlackBox_1015.fwsc --manifest docs/firmware/c2probe/manifest.json`,
then `node tools/research/c2probe/c2dump.mjs chk --read`, then the plan above, then restore 1006 from
the local pre-run preset backup (kept out of the repository) and verify the 52 presets and global settings as in section 7.

## 10. Hardware results (2026-12-06, BlackBox_1016 then 1017, both `C2P_ETM1=0`; pedal restored to 1006)

Images: 1016 sha a9d79c0e... (the build the run plan was approved for; its .fwsc was overwritten by an accidental rebuild, symbols/map kept as
`symbols-1016.txt`, `openpocket-1016.map`). 1017 sha d2f19bad... = 1016 + the previous boot's crash record (`fm1_crash`, `.noinit`) copied into new F-region
words 128..167 (`C2P_FX_CRASH`; NFX 128 -> 168); same layout (`c2p_wram` 0x01c5ff64, `c2p_wflash` 0x02002b36, 5928 B each), no ETM1 write (literal 0x1EEF3C0 absent),
host tests (probe logic 9102 words/759 pages, reader, engine parity) pass. Evidence: `docs/research/wp4/c2-{s1,s2,crash2,crash3,s4,s5,s6}-*` (also kept in the maintainers' local evidence store).

### 10.1 Measured: a second job beside the production chain (CPU0 working while CPU1 runs the chain), per 2903 us block
| preset (slot) | CPU1 chain J (us, % block) | + publish/enc = makespan | CPU0 work done in that window | sigma1 (CPU1 slowdown) | sigma0 (CPU0 slowdown) | late / >95 % blocks | faults |
|---|---|---|---|---|---|---|---|
| Studio Clean (2) | 150 (5.2 %) | 220 | W1 8 chunks (~160 us) | 1.00-1.01 (W0/W1/W3, W2, W4) | 0.98-1.03 | 0 / 0 | 0 |
| Poly Fuzz (8) | 1274 (43.9 %) | 1344 | W0 ERB 49 chunks (1.28 ms), W1 drive 62.5 chunks (1.27 ms), W3 5 x 285 us | 1.01 / 1.00 / 1.01 | 1.01 / 1.00 / 1.01 | 0 / 0 | 0 |
| Poly Octaves (18) | 2147 (74.0 %) | 2217 | W0 ERB 83 chunks (2.17 ms), W1 105 chunks (2.13 ms), W3 8 | 1.01 / 1.00 / 1.01 | 1.01 / 1.00 / 1.01 | 0 / 0 | 0 |
| Ziggy (28) | 1739 (59.9 %) | 1809 | W0 ERB 67 chunks (1.75 ms), W1 85.6 chunks (1.74 ms), W3 7 | 1.01 / 1.01 / 1.01 | 1.01 / 1.00 / 1.01 | 0 / 0 | 0 |

Each cell: 10 ABBA segments x 3072 blocks (30720 blocks per workload set, ~95 s), second core on throughout, 0 xruns, 0 retirements, supply/clock snapshots
unchanged boot -> start -> last. Chunk times in service equal the alone times (W0 26.1 us, W1 20.4 us, W3 287 us). W3 (16 KB read-modify-write sweep of POOL, a bus-bound load)
slows nothing measurably (sigma <= 1.01); its larger makespan is only the 285 us chunk overshooting the window. CPU0's detect/hand-off latency is about half a chunk (9-25 us for
W0/W1).

**Additional processing capacity, measured:** CPU0 can run extra work for the whole time the chain runs on CPU1, i.e. **1.27 ms (44 %) of the block on Poly Fuzz, 1.74 ms (60 %) on
Ziggy, 2.15 ms (74 %) on Poly Octaves, 0.15 ms (5 %) on Studio Clean**, with a cost of at most 1 % to either core and no late block. After the chain finishes CPU0 has a further
~0.1-2.7 ms of the block free (its own IRQ/encode cost is 68.5 us), usable only by a pipeline (design A), not inside the same block's deadline.

**W2 / W4 checksums:** W2 (flash) and W4 (RAM) produced the same checksum 2544710059 over 3840 chunks in every segment of both Studio Clean runs, i.e. the same arithmetic. Their twin check
inside one run was not possible (each ran in its own experiment).

### 10.2 Faults
- 1014 (previous session): W2 (flash biquads) on Poly Fuzz, CPU1 hardware fault after 3 probe blocks, fault registers lost; fallback retired CPU1, 0 xruns.
- 1016 Studio Clean: W2 and W4 clean (10 segments each).
- 1016 Poly Fuzz W4 (RAM twin), first W4 segment, ~1400 blocks (~4 s) in: **the whole pedal soft-reset** (reset source SOFT 0x40, not watchdog); second core barred until power-off (the
  existing "one core until power-off" safety); probe state lost. Read from `.noinit` after the fact via 1017 (it survived the flash): `fm1_crash` count 1, vec 1 (exception), **EMU_MSG 0x2 = illegal
  instruction on CPU0**, DBG_MSG 0, PC 0x01c608a4 = `c2p_wram+0x940` (a plain `r6 = imm32` FPU-code instruction in W4's straight-line biquad body, executed correctly thousands of times before),
  RETS 0x01c62872 = `a_enc+0x84e` (W4 runs in the audio ISR's spin on CPU0), ETM0: c2p_wram+0x2a2, c2p_wram+0, a_enc+0x84a, a_enc+0x7f8, uptime 154554 ms. Full register frame in
  `c2-crash3-raw-*.json` (words 128+). The pedal then needed a power cycle (done by hand) before more runs.
- **So W4 faults too: the cause is not specific to flash-resident code.** Both copies of the same 5.9 KB unrolled-FPU body failed on Poly Fuzz (CPU1 fault with the flash copy, CPU0 illegal instruction with the RAM copy)
  and ran clean on Studio Clean. The production-code workloads W0 (the flash ERB kernel), W1, W3 never faulted (4 presets x 30720 blocks each). Per the owner's instruction W2/W4 were **not** repeated and the fault was not made a
  prerequisite. Open hypotheses (not tested): long straight-line instruction fetch on both cores at once beyond what the i-cache holds; an FPU/decoder hazard that needs both cores issuing heavy FPU at once.
  A fault on CPU0 resets the pedal; the CPU1 retirement fallback cannot catch it.
- Not run (stop rule / no new evidence): W2 and W4 on Poly Octaves and Ziggy.

### 10.3 Recommendation (not implemented)
1. **Design B (split the heavy block's independent units, e.g. Poly Octaves' voices/ERB bands, between CPU1 and CPU0)** is the practical choice: it uses the capacity above, adds no latency, and the kernels it would run on CPU0 are the production ones
   (W0 is the Poly Fuzz ERB bank itself) which ran clean at sigma <= 1.01. Estimate, not measured (assumes the split halves the parallel part K, K/block = PITCH 71 % Octaves, DRIVE 40 % Poly Fuzz, DRIVE+BST ~41 % Ziggy, sigma 1.01,
   ~40 us hand-off, 70 us encode): chain+enc 76 % -> ~43 % on Poly Octaves, 46 % -> ~28 % Poly Fuzz, 62 % -> ~43 % Ziggy. Real gain depends on splitting state without sharing it.
2. **A (pipeline, one block of extra latency 2.9 ms)** only if B's state split proves impractical; it can use all of CPU0's ~2.8 ms but costs latency and the same concurrency risk.
3. Conditions before either: CPU0 must only run kernels of the W0/W1 class (short loops, small code) until the W2/W4 fault is understood, because a CPU0 fault is a pedal reset, not a retirement; keep the CPU1 retirement/fallback as is;
   a build must pass cold starts and a soak (10 min, the standing rule) on the heavy presets with the real split code. Moving `erb_octaves2` (8.5 KB) and `triode_block` into RAM remains a single-core question and is **not** a cure for what W4 showed.
4. A and B are NOT implemented; WP5 not started; nothing committed, merged or pushed.

### 10.4 Pedal state
Restored: BlackBox_1006 (sha 26f17405...) flashed, 52 presets + slots identical to `presets-before.json`, slot 26, tuner 440, hpf 80, eq flat, limiter 0, usbOn, reamp off. The second-core flag was not re-read after the restore.
