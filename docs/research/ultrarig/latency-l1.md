# L1: UltraRig Alpha 14 digital capture-to-playback latency (static derivation)

Status: static, no hardware. Decoded app `a14rf_bb_app.bin`, decoder `pi32v2-isa` 058b89b. Offsets are app offsets (runtime 0x01C0xxxx = app + 0x1C0xxxx-0x97xxx mapping as in architecture.md). Disassembly re-read this session: input callback `0x97A12`, output callback `0x97B82`, publish `0x974AE`, CPU0 consumer `0x977DA`.

## Verified structure (A: instruction facts)
- Service S = 64 stereo frames at 48 kHz = 1.333 ms (I2S halves of `sr_points=128`).
- **Input** (`0x97A12`): accumulates services into a 128-frame slot (`slot = counter&3`, 512 B, offset reset at 128). On a full slot it increments the input-produced counter (`+536`) only if produced - consumed < 4 (else the block is dropped path). So a block is available at the end of its second service (2S after its first frame).
- **CPU0 task** (`0x977DA`): runs when produced != consumed (`+540`), processes the whole 128-frame block, then publishes **one whole 128-frame output slot** (`0x974AE`, counter `+728`, only when produced - consumed <= 3).
- **Output** (`0x97B82`): each service takes 64 frames from the oldest slot (`slot = cons&3`, offset 0/64), FIFO. Frames are written into the DMA half that plays after the half now playing, i.e. plays one service (S) after the callback (same driver convention as OpenPocket's 3T model, assumption 1 there).
- **No steady-state depth control**: the skip path (`0x042A2-0x042D8`) only trims when a realignment/skip counter is non-zero and always leaves `service + 64` frames; the alignment latch (`0x97C56`) holds the input/output sequence difference seen after startup (64 stable observations) and corrects *changes* to it. It preserves, not minimises, the offset set at startup.
- **Startup** (`0x97CCE`): playback enabled at the 4th output callback if the queue is non-empty (threshold 2 doubled). Alpha 14 adds the mailbox rewrite (`0x97E38`, `0x95F2C`) so an output half zero-filled because the queue was empty is rewritten if CPU0 publishes before the half starts playing.

## Derived latency (frames; S = 64)
Latency of every frame is constant inside a slot (the slot is read in order), so it is k*S:

| Case | k | Frames | ms @48 kHz |
|---|---|---|---|
| Best: late-publish recovery, publish before the half starts | 3 | 192 | 4.00 |
| Queue empty at publish, callback picks slot at first service after publish (needs P < S) | 4 | 256 | 5.33 |
| Startup as coded: 4th callback starts playback, first slot published at 2S+P so queue holds exactly one slot | 5 | 320 | 6.67 |
| Each additional slot left queued at startup (ring holds up to 4) | +2 | +128 | +2.67 |

The steady-state value is **set once at startup by the phase between the input stream and output callback count and by when CPU0 publishes**, and is then held. The code does not prove which row occurs on a given boot; with the coded priming (counters start with the streams) row 3, k = 5 (6.67 ms), is the expected case, **U** until a startup trace.

## Comparison with OpenPocket
OpenPocket v106 = 3T with T = 128 frames = 384 frames (8.71 ms @44.1 kHz; 8.00 ms if it ran 48 kHz). UltraRig expected 320 frames, range 192 to 320+ : **64 to 192 frames (1.3 to 4.0 ms @48 kHz) shorter**, i.e. 17% to 50% of OpenPocket's digital delay. Mechanism: 64-frame output service plus whole-slot publish after the second input service, versus OpenPocket's 128-frame ping-pong that wastes T - P (Stage 1 "avoidable wait"). This matches OpenPocket model B (64 I/O, 128 DSP: 5.80 ms = 2 blocks @44.1) closely: UltraRig 5S = 6.67 ms at 48k = 2.5 blocks of 128.

## Consequences
- Supports the L5 diagnosis direction: UltraRig reaches <= 5S by 64-frame I/O but uses **FIFO slot queue + mailbox recovery**, which OpenPocket candidate B (single-core, no queue) lacked. Candidate B's silence is not contradicted.
- Does NOT reproduce the 27% claim (L2): 13.1 vs 14 differ only in late handling; k values above are the same structure in both.
- Unresolved: actual startup phase (needs a trace or an event model with measured P/jitter), converter delay, whether CPU1 offload adds a service when the chain exceeds P > S, effect of 1024-frame realignment adjustments.

## Next
X3 (CPU1 wake path) stays the next static task; L1 does not need flash.

## Startup trace addendum (static, 2026-12-05): `0x97CCE`, `0x97E38`, `0x95F2C`

**Four quantities, kept apart.** (1) *Startup priming*: silence emitted before the first audio slot. (2) *Steady-state buffering*: k*S, fixed by the startup phase and then held. (3) *DSP algorithmic latency*: inside the effect (Normal delay line and window, High FFT frame), **not** in k; not derived here (D4 mappings are U). (4) *Measured end-to-end*: not available for UltraRig (L2 blocked). No typical playing latency is claimed from startup behaviour.

**Verified facts (A, instruction reads).**
- Output callback counter `[state+740]` is incremented once per output callback while the stream-active flag `[state+420]` is non-zero (`0x97CB6-0x97CC2`). The only stores found to `+740` are this increment; the stop path (`0x689C-0x68A6`) clears `+420` and `+712` only.
- Threshold word `[state+1435*4]` is initialised to **2** at `0x6844`. Playback starts when the counter >= 2*threshold = **4** *and* published (`+728`) != consumed (`+724`) (`0x97CCE-0x97CDC`). Otherwise the callback takes the zero-fill path. Callbacks 1-3 therefore output silence: startup priming of **at least 3 services (192 frames, 4.0 ms @48 kHz)** on first boot.
- Normal start path records a fill descriptor with state byte 2 (`0x97D04`); the empty-queue path records state 1 (`0x97E62`) with buffer, length and timestamp. The mailbox rewrite (`0x95F2C`) accepts a late publish only while the recorded half has not yet been played (elapsed ticks <= 40 x service-scale, `0x95F6A-0x95F6E`), rewrites that half from the newly published slot, and, if the state byte was 2, sets the alignment-latch-armed word `[+712] = 1` (`0x95FC0-0x95FC6`). The latch (`0x97C56-0x97CB0`, 64 stable observations of input-minus-output slot sequence) therefore only starts preserving the offset after playback has begun.

**What this resolves and what it does not.**
- The as-coded start rule is why row k=5 (L1 table) is the expected case when input and output streams start together and the first slot is published within one service of its completion. Rows k=3 and k=4 need the late-publish recovery path or a restart in which `+740` is already >= 4 (counter not reset on stop, **B**: no reset store found), in which case playback starts at the first callback with a non-empty queue.
- **Still U:** relative start order and phase of the input and output DMA streams (`0x6A00-0x6AD0`), CPU0 publish time P on a real boot, and whether `+740` is cleared by a bulk initialisation not found by the store search. Which of 3S/4S/5S occurs is therefore **not resolved** statically; it needs a boot trace or an event model.
- **Decision relevance:** none new. The structure (64-frame service, FIFO slot queue, mailbox recovery, latch holding the startup offset) is what matters for OpenPocket (E2/L5) and is established. The exact k does not change a decision while E2 remains hardware-gated. L1 residual closed as **sufficient**.
