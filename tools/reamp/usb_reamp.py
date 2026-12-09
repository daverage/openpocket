#!/usr/bin/env python3
"""Reamp through the OpenPocket's USB audio (v102 prototype): play a DI into the pedal over USB, record what comes back.

The pedal must be in reamp mode (tools/reamp/usb_reamp.mjs sets it). The record stream's left channel is the pedal's
sound with all its effects, the right channel is the dry input as the pedal received it, frame-aligned with the left.
Writes <out>_raw.wav (the pedal's own frames: wet left, dry right) and <out>_wet.wav and <out>_dry.wav at 44.1 kHz, 24 bit, on the DI's own timeline: the record stream runs on the pedal's\nclock (44,117.6 Hz) and is resampled back, so wet and dry line up with the DI sample for sample."""
import argparse
from math import gcd

import time

import numpy as np
import sounddevice as sd
import soundfile as sf
from scipy.interpolate import CubicSpline
from scipy.signal import correlate

RATE = 44100


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("source", help="the DI (any rate; mono, or the first channel is used)")
    ap.add_argument("out", help="output prefix")
    ap.add_argument("--device", default=None, help="part of the USB audio name (default: YAFX, or OpenPocket on firmware before v113)")
    ap.add_argument("--gain-db", type=float, default=0.0, help="gain on the DI (0 dBFS = the pedal's ADC full scale)")
    ap.add_argument("--tail", type=float, default=1.5, help="seconds recorded after the DI ends")
    ap.add_argument("--check", action="store_true", help="only look for the device")
    args = ap.parse_args()

    names = [args.device] if args.device else ["YAFX", "OpenPocket"]
    devs = [(i, d) for i, d in enumerate(sd.query_devices()) if any(n.lower() in d["name"].lower() for n in names)]
    din = next((i for i, d in devs if d["max_input_channels"] >= 2), None)     # macOS lists the pedal's two directions apart
    dout = next((i for i, d in devs if d["max_output_channels"] >= 2), None)
    if din is None or dout is None:
        ap.exit(1, f"No device named {' or '.join(names)!r} with two inputs and two outputs (USB AUDIO on?).\n")
    sd.check_input_settings(device=din, channels=2, dtype="float32", samplerate=RATE)
    sd.check_output_settings(device=dout, channels=2, dtype="float32", samplerate=RATE)
    if args.check:
        print(f"found input {din}, output {dout}")
        return

    x, sr = sf.read(args.source, dtype="float32", always_2d=True)
    x = x[:, 0]
    if sr != RATE:
        from scipy.signal import resample_poly
        g = gcd(RATE, sr)
        x = resample_poly(x, RATE // g, sr // g).astype(np.float32)
    x = x * np.float32(10 ** (args.gain_db / 20))
    peak = float(np.max(np.abs(x)))
    if peak > 1.0:
        ap.exit(1, f"The DI peaks at {peak:.2f} after the gain: it would clip.\n")

    lead = int(0.5 * RATE)                       # the pedal primes its playback ring first: silence in front
    play = np.zeros((lead + len(x) + int(args.tail * RATE), 2), np.float32)
    play[lead:lead + len(x), 0] = x
    rec = np.zeros_like(play)
    pos = [0, 0]
    flags = []

    def ocb(o, n, t, st):                        # (two plain streams with big buffers: a duplex PortAudio stream across the
        if st:                                   # pedal's two CoreAudio devices dropped about 500 frames now and then)
            flags.append("out " + str(st))
        a = pos[0]; m = max(0, min(n, len(play) - a))
        o[:] = 0; o[:m] = play[a:a + m]; pos[0] += n

    def icb(i, n, t, st):
        if st:
            flags.append("in " + str(st))
        a = pos[1]; m = max(0, min(n, len(rec) - a))
        rec[a:a + m] = i[:m]; pos[1] += n

    ins = sd.InputStream(device=din, channels=2, samplerate=RATE, blocksize=4096, latency="high", callback=icb, dtype="float32")
    outs = sd.OutputStream(device=dout, channels=2, samplerate=RATE, blocksize=4096, latency="high", callback=ocb, dtype="float32")
    ins.start(); outs.start()
    while pos[0] < len(play) + 4096 and pos[1] < len(rec):
        time.sleep(0.1)
    outs.stop(); ins.stop()
    if flags:
        print(f"warning: {len(flags)} stream status flags, first: {flags[0]}")
    wet, dry = rec[:, 0].astype(np.float64), rec[:, 1].astype(np.float64)
    act = np.nonzero(np.abs(dry) > 1e-3)[0]
    ref = np.nonzero(np.abs(x) > 1e-3)[0]
    if not len(act) or not len(ref):
        ap.exit(1, "The dry channel is silent: is reamp on (usb_reamp.mjs)?\n")

    first = max(0, int(act[0]) - int(0.05 * RATE))
    sf.write(f"{args.out}_raw.wav", rec[first:], RATE, subtype="FLOAT")      # the stream as the pedal made it: left wet, right dry, frame-exact
    # The record stream is in the pedal's frames (its clock, 44,117.6 Hz, the WAV calls it 44,100 Hz), the DI in the computer's:
    # follow the dry channel against the DI (a line fitted through chunks' lags), then bring wet and dry onto the DI's timeline.
    base = int(act[0]) - int(ref[0]) - lead + lead          # the dry's index of DI sample 0
    pts = []
    for t in np.arange(0.3, len(x) / RATE - 0.3, 0.5):
        k = int(t * RATE); seg = x[k:k + 4096].astype(np.float64)
        if len(seg) < 4096 or np.sqrt(np.mean(seg ** 2)) < 0.01:
            continue
        lo = max(0, k + base - 3000); win = dry[lo:k + base + 3000 + 4096]
        if len(win) < len(seg) + 10:
            continue
        cc = correlate(win, seg, mode="valid", method="fft")
        en = np.sqrt(np.convolve(win ** 2, np.ones(len(seg)), "valid")) * np.linalg.norm(seg) + 1e-12
        j = int(np.argmax(cc / en))
        if (cc / en)[j] > 0.9:
            pts.append((k, lo + j))                       # the DI's sample k is the dry's sample lo + j
    if len(pts) < 4:
        ap.exit(1, "The dry channel does not follow the DI (too few matching chunks).\n")
    ks = np.array([p[0] for p in pts], float); js = np.array([p[1] for p in pts], float)
    keep = np.ones(len(ks), bool)
    for _ in range(4):                                    # a line, outliers (a chunk matched at a wrong lag) dropped
        slope, icpt = np.polyfit(ks[keep], js[keep], 1)   # dry index = icpt + slope * DI index
        resid = js - (icpt + slope * ks)
        keep = np.abs(resid) < max(3.0, 4 * np.std(resid[keep]))
    resid = resid[keep]
    print(f"dry frames per DI sample {slope:.6f} ({(slope - 1) * 1e6:+.0f} ppm); fit residual max {np.max(np.abs(resid)):.1f} frames")
    n = len(x) + int(args.tail * RATE)
    idx = icpt + slope * np.arange(-int(0.05 * RATE), n)  # the dry's (fractional) index of each DI sample
    idx = idx[(idx >= 0) & (idx < len(dry) - 1)]
    t0 = np.arange(len(dry))
    out = {}
    for name, sig in (("wet", wet), ("dry", dry)):
        out[name] = CubicSpline(t0[int(idx[0]) - 8:int(idx[-1]) + 9], sig[int(idx[0]) - 8:int(idx[-1]) + 9])(idx)
        sf.write(f"{args.out}_{name}.wav", out[name].astype(np.float32), RATE, subtype="PCM_24")
    d = out["dry"][int(0.05 * RATE):int(0.05 * RATE) + len(x)]
    e = d - x[:len(d)]
    print(f"wet peak {20 * np.log10(max(np.max(np.abs(out['wet'])), 1e-9)):.1f} dBFS; dry vs DI after alignment: max error {np.max(np.abs(e)):.5f}, rms {np.sqrt(np.mean(e ** 2)):.5f} (16 bit: 0.00003)")


if __name__ == "__main__":
    main()
