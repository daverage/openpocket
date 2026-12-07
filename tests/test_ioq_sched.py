#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# WP7 (docs/research/WP7-AUDIO-SCHEDULING.md): the audio service schedule as an event model, with the pedal's own measured figures (WP2 E3 findings, WP4 acceptance).
# It does three things and states what each one does not show:
#  1. latency in frames for each structure, from a sample-accurate timeline, under the one driver convention that is still an assumption (a_dec's half plays one service
#     after the callback, i.e. after the half now playing: STAGE1-LATENCY.md assumption 1; the hardware comparison measures the DIFFERENCE, which does not depend on it);
#  2. the work of each service against the time to the next service (the condition candidate B failed): a service whose work is longer than the interval overlaps the next;
#  3. the margin of the 64-frame quantum per preset, and how much unevenness between the two 64-frame calls of a 128-frame block it tolerates.
# Numbers in microseconds at 44,117.6 Hz (the pedal's real I2S rate). No hardware, no randomness.
import sys
FS = 44117.647
T128 = 128 / FS * 1e6                       # 2901.3 us
# measured CPU1 job time per 128-frame block (WP2-FINDINGS.md section 1, BlackBox 360 MHz) and worst window (share of the period)
PRESETS = {  # name: (mean us, worst-window us)
    "Studio Clean": (150.9, 150.9),
    "Poly Fuzz":    (1258.0, 1258.0 * 1.00),
    "Ziggy":        (1721.6, 1721.6 * 1.02),
    "Poly Octaves": (2081.7, 0.74 * T128),             # worst window about 74 %
    "Poly Octaves, WP4 two-core": (0.474 * T128, 0.474 * T128),   # WP4-ACCEPTANCE.md: worst 1024-block window 47.4 %
}
ENC128, ENC128_REAMP = 68.5, 110.8          # CPU0 input conversion per 128-frame block (WP2: ENC)
DEC_OVER = 5.0                               # C0_DEC - RUN (the output copy and the wait's own cost), per service
USB_POLL = 40.0                              # one poll while a USB audio stream is open, up to 40 us each ms (px_aorder.h header)
LATE_ENTRY = 18.0                            # the interrupt's lateness: GAP maxima 2,919 against 2,901 us with USB reamp (WP2-FINDINGS.md section 1)
CALL_FIXED = 12.0                            # extra fixed cost of one more engine call + dsp_block entry + dispatch (WP5: about 57-64 us per 128-frame block, mostly per sample; allow 12 us a call)

fails = 0
def check(cond, what):
    global fails
    print(("ok   " if cond else "FAIL ") + what)
    fails += 0 if cond else 1

# ---- 1. latency from a timeline (frames) ----
def latency_frames(S, dsp_quantum, write_delay_services=0):
    """Frame 0 of a block is captured at time 0. A service every S frames. The block of dsp_quantum frames is complete after dsp_quantum frames of input;
    its sound is written at the first service at or after completion (+ work, assumed < S), and plays one service after that (the half after the one now playing).
    Returns the delay of every frame of the block from its capture to its play."""
    lat = []
    for i in range(dsp_quantum):
        cap = i
        done = dsp_quantum                  # the block is complete when its last frame is in
        svc = -(-done // S) * S             # the service that finds it complete (a multiple of S)
        write = svc + write_delay_services * S
        play_start_of_chunk = write + S     # the half written there plays from one service later
        chunk = i // S                      # which output half of the block carries the frame
        # a block of several halves: half c is written at service svc + c*S (one write a service) and plays from write + S
        play = (svc + chunk * S + S) + (i % S)
        lat.append(play - cap)
    return lat
for name, S, Q in (("release: 128-frame services, 128-frame DSP", 128, 128), ("WP7: 64-frame services, 64-frame DSP", 64, 64)):
    l = latency_frames(S, Q)
    print("  %-46s latency %d..%d frames = %.2f..%.2f ms" % (name, min(l), max(l), min(l) / FS * 1e3, max(l) / FS * 1e3))
l128 = latency_frames(128, 128); l64 = latency_frames(64, 64)
check(set(l128) == {256} and set(l64) == {128}, "release 256 frames (2 blocks), WP7 128 frames: every frame, no jitter inside the block")
print("  (the earlier STAGE1 model's 384 frames needs the output written one service AFTER the job, which px_audio.h's a_send does not do: it waits for the job in the same interrupt, WP2 C0_WAIT = RUN - 1 us)")

# ---- 2. work against the interval, for each structure ----
def work(P128, enc, structure):
    if structure == "release":   return P128 + enc + DEC_OVER, T128
    if structure == "wp7":       return P128 / 2 + CALL_FIXED + enc / 2 + DEC_OVER, T128 / 2
    if structure == "B":         return P128 + enc + DEC_OVER, T128 / 2            # candidate B (IO64): 128-frame DSP run in one 64-frame service
print("\n  work of one service against the interval to the next (us), USB poll and entry lateness added; reamp's ENC where marked")
print("  %-28s %-9s %9s %9s %7s" % ("preset", "structure", "work", "interval", "share"))
rows = {}
for pname, (mean, worst) in PRESETS.items():
    for st in ("release", "wp7", "B"):
        w, iv = work(worst, ENC128_REAMP, st)
        w += USB_POLL + LATE_ENTRY
        rows[(pname, st)] = (w, iv)
        print("  %-28s %-9s %9.0f %9.0f %6.1f%%" % (pname, st, w, iv, 100 * w / iv))
check(rows[("Ziggy", "B")][0] > rows[("Ziggy", "B")][1], "candidate B's structure on Ziggy: the service's work is longer than the interval (the overlap that gave silence, STAGE1 section 10)")
check(all(rows[(p, "wp7")][0] < 0.92 * rows[(p, "wp7")][1] for p in PRESETS), "WP7's structure: every measured preset leaves 8 % or more of the interval, USB poll and reamp's conversion included")
check(all(rows[(p, "release")][0] < rows[(p, "release")][1] for p in PRESETS), "the release: every measured preset fits its interval (the figures are consistent with the measured 0 late blocks)")

# ---- 3. tolerance to uneven calls ----
print("\n  how uneven the two 64-frame calls of a block may be before a service reaches 92 % of its interval (the shed limit is 85 % of the interval for 4 blocks):")
S64 = T128 / 2
for pname, (mean, worst) in PRESETS.items():
    fixed = CALL_FIXED + ENC128_REAMP / 2 + DEC_OVER + USB_POLL + LATE_ENTRY
    k = (0.92 * S64 - fixed) / (worst / 2)
    print("  %-28s the heavier call may be %.2f x half the block" % (pname, k))
    if pname != "Poly Octaves":
        check(k >= 1.15, "%s: the heavier call may be at least 1.15 x half the block (the host shows 1.00 +-0.04, tools/research/wp7/chunk_host.c; the pedal's own E3 figures settle it)" % pname)
k = (0.92 * S64 - (CALL_FIXED + ENC128_REAMP / 2 + DEC_OVER + USB_POLL + LATE_ENTRY)) / (PRESETS["Poly Octaves"][1] / 2)
print("  Poly Octaves (single core, 74 %% worst window): tolerance %.2f x: the heaviest preset is the one the hardware step must watch" % k)
check(k > 1.0, "Poly Octaves single-core still fits its interval with even calls (tolerance above 1.00)")
print("\nWP7 service schedule model: %s" % ("ok (0 failures)" if not fails else "%d FAILURES" % fails))
sys.exit(1 if fails else 0)
