#!/usr/bin/env python3
"""Stage 1 timing model: digital I/O latency of the OpenPocket pipeline vs I/O service interval.

Assumptions (from firmware/px_audio.h, px_aorder.h; the driver semantics are UNVERIFIED on hardware):
  * DMA is ping-pong. An IRQ fires when a half completes; the callback fills the output half that
    starts playing at the NEXT half boundary (the half that just finished playing).
  * DSP quantum is 128 frames. Processing of block N starts when its 128th input frame has been
    delivered (the IRQ that completes it), runs on CPU1 for P, and the result is written at the first
    output service at or after the result is ready.
  * Converter delay (ADC/DAC) is excluded: identical in both configurations.
  * Current firmware collects at the next IRQ regardless of when CPU1 finished (collect waits if late).
Output: latency of an input frame at position x within its block (0 = first frame), in ms, and mean.
"""
import sys
FS = 44100.0
def lat(io, dsp, P_ms, immediate_collect):
    """io, dsp in frames. P_ms: CPU1 processing time of one DSP block. Returns (first_frame, last_frame, mean) in ms."""
    T_io = io / FS * 1000.0
    T_dsp = dsp / FS * 1000.0
    # input block spans [0, T_dsp]; processing starts at the IRQ that completes it (= T_dsp, an IRQ boundary)
    start = T_dsp
    if immediate_collect:
        ready = start + P_ms
        # first service at/after `ready` (services at multiples of T_io), writes slot that starts one service later
        k = int(-(-(ready) // T_io))          # ceil
        # the first-64 (io-sized) chunk of the output block is written at service k and plays at (k+1)*T_io
        play0 = (k + 1) * T_io
    else:
        # current: collected only at the next IRQ after dispatch = T_dsp later, fills slot that plays one T_io later
        play0 = start + T_dsp + T_io
    # chunk c (io-sized) of the output block must be written at a service >= ready; chunks beyond the first
    # are written at following services and play one service after
    n_chunks = dsp // io
    plays = [play0 + c * T_io for c in range(n_chunks)]
    # sample at input position x plays at plays[c] + (x - c*T_io)  (same chunk-relative offset)
    first = plays[0] - 0.0
    last = plays[-1] + (T_io - 1.0 / FS * 1000) - (T_dsp - T_io) if n_chunks > 1 else plays[0] + T_dsp - 1.0 / FS * 1000
    # delay for input frame x: playtime - arrivaltime
    ds = [plays[min(int(x * FS / 1000.0) // io, n_chunks - 1)] + (x - (min(int(x * FS / 1000.0) // io, n_chunks - 1)) * T_io) - x
          for x in [i / FS * 1000.0 for i in range(dsp)]]
    return min(ds), max(ds), sum(ds) / len(ds)
rows = []
print(f"{'config':<34}{'P ms':>6}{'load%':>7}{'min':>8}{'max':>8}{'mean':>8}")
for P_pct in (20, 35, 50, 60, 78, 90):
    P = 128 / FS * 1000 * P_pct / 100
    for name, io, imm in (("A  128 I/O, collect at next IRQ (now)", 128, False),
                          ("A' 128 I/O, ideal collect", 128, True),
                          ("B   64 I/O, collect at first service", 64, True)):
        a, b, m = lat(io, 128, P, imm)
        print(f"{name:<34}{P:6.2f}{P_pct:7d}{a:8.2f}{b:8.2f}{m:8.2f}")
    print()
