#!/usr/bin/env python3
"""Reamp through the OpenPocket's USB audio (v102 prototype): play a DI into the pedal over USB, record what comes back.

The pedal must be in reamp mode (tools/research/usb_reamp.mjs sets it). The record stream's left channel is the pedal's
sound with all its effects, the right channel is the dry input as the pedal received it, frame-aligned with the left.
Writes <out>_wet.wav and <out>_dry.wav at 44.1 kHz, 24 bit (the pedal's USB rate is 44.1 kHz only)."""
import argparse
from math import gcd

import numpy as np
import sounddevice as sd
import soundfile as sf

RATE = 44100


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("source", help="the DI (any rate; mono, or the first channel is used)")
    ap.add_argument("out", help="output prefix")
    ap.add_argument("--device", default="OpenPocket")
    ap.add_argument("--gain-db", type=float, default=0.0, help="gain on the DI (0 dBFS = the pedal's ADC full scale)")
    ap.add_argument("--tail", type=float, default=1.5, help="seconds recorded after the DI ends")
    ap.add_argument("--check", action="store_true", help="only look for the device")
    args = ap.parse_args()

    dev = next((i for i, d in enumerate(sd.query_devices()) if args.device.lower() in d["name"].lower()
                and d["max_input_channels"] >= 2 and d["max_output_channels"] >= 2), None)
    if dev is None:
        ap.exit(1, f"No device named {args.device!r} with two inputs and outputs (USB AUDIO on?).\n")
    sd.check_input_settings(device=dev, channels=2, dtype="float32", samplerate=RATE)
    sd.check_output_settings(device=dev, channels=2, dtype="float32", samplerate=RATE)
    if args.check:
        print(f"found {sd.query_devices(dev)['name']}")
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
    rec = sd.playrec(play, RATE, device=(dev, dev), channels=2, dtype="float32")
    if sd.wait():
        ap.exit(1, "The audio stream dropped samples.\n")
    wet, dry = rec[:, 0], rec[:, 1]
    # the dry channel is the pedal's own input: find where it starts (the first sample above the noise) and cut both there
    act = np.nonzero(np.abs(dry) > 1e-3)[0]
    if not len(act):
        ap.exit(1, "The dry channel is silent: is reamp on (usb_reamp.mjs)?\n")
    start = max(0, int(act[0]) - int(0.05 * RATE))
    wet, dry = wet[start:], dry[start:]
    for name, sig in (("wet", wet), ("dry", dry)):
        sf.write(f"{args.out}_{name}.wav", sig, RATE, subtype="PCM_24")
    n = min(len(x), len(dry) - int(0.05 * RATE))
    d = dry[int(0.05 * RATE):int(0.05 * RATE) + n]
    err = float(np.max(np.abs(d - x[:n]))) if n > 0 else float("nan")
    print(f"wet peak {20 * np.log10(max(np.max(np.abs(wet)), 1e-9)):.1f} dBFS, dry-vs-DI max error {err:.5f} (16 bit: ~0.0001)")


if __name__ == "__main__":
    main()
