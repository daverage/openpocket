#!/usr/bin/env python3
# Objective A/B of two captures of the same stimulus and settings: aligns them on the dry channel (right), then the effect channel (left): null (difference) level, peak, RMS, spectrum difference, impulse count.
#   python3 -I ab_audio.py A.wav B.wav [more pairs...]    (pairs: A1 B1 A2 B2 ...)
import sys
import numpy as np
import soundfile as sf
from scipy import signal
def load(p):
    x, sr = sf.read(p, dtype="float64"); return x, sr
def db(v): return 20 * np.log10(max(v, 1e-12))
def align(a, b):
    n = min(len(a), len(b), 44100 * 20)
    c = signal.fftconvolve(a[:n], b[:n][::-1], mode="full"); lag = int(np.argmax(np.abs(c)) - (n - 1))
    return lag
for i in range(0, len(sys.argv) - 2, 2):
    (a, sr), (b, sr2) = load(sys.argv[1 + i]), load(sys.argv[2 + i])
    if a.ndim < 2 or b.ndim < 2: print("need stereo"); continue
    lag = align(a[:, 1], b[:, 1])
    if lag > 0: a2, b2 = a[lag:], b
    else: a2, b2 = a, b[-lag:]
    n = min(len(a2), len(b2)) - 4410; a2, b2 = a2[2205:2205 + n], b2[2205:2205 + n]
    dry_diff = a2[:, 1] - b2[:, 1]; fx_diff = a2[:, 0] - b2[:, 0]
    rms = lambda v: float(np.sqrt(np.mean(v * v)))
    print(f"\n{sys.argv[1+i]}  vs  {sys.argv[2+i]}: lag {lag} samples ({lag/sr*1000:.2f} ms), compared {n/sr:.1f} s")
    for nm, x, y, d in (("dry (R)", a2[:, 1], b2[:, 1], dry_diff), ("effects (L)", a2[:, 0], b2[:, 0], fx_diff)):
        pa, pb = float(np.max(np.abs(x))), float(np.max(np.abs(y)))
        print(f"  {nm:12s} rms A {db(rms(x)):7.2f} dBFS  B {db(rms(y)):7.2f}  peak A {db(pa):7.2f}  B {db(pb):7.2f}  difference rms {db(rms(d)):8.2f} dBFS  max |diff| {db(float(np.max(np.abs(d)))):8.2f}  identical samples {100.0*np.mean(d == 0):.2f} %")
    # spectrum difference (Welch) of the effects channel: level in third-octave-ish bands
    f, pa = signal.welch(a2[:, 0], sr, nperseg=16384); _, pb = signal.welch(b2[:, 0], sr, nperseg=16384)
    edges = [40, 80, 160, 320, 640, 1280, 2560, 5120, 10240, 20000]
    print("  effects band level difference B-A (dB): " + "  ".join(f"{lo}-{hi}Hz:{10*np.log10((pb[(f>=lo)&(f<hi)].sum()+1e-20)/(pa[(f>=lo)&(f<hi)].sum()+1e-20)):+.2f}" for lo, hi in zip(edges[:-1], edges[1:])))
    for nm, x in (("A", a2[:, 0]), ("B", b2[:, 0])):
        hp = signal.sosfilt(signal.butter(4, 2000, "hp", fs=sr, output="sos"), x); thr = 8 * np.std(hp)
        print(f"  impulses (>8 sigma of the 2 kHz high-passed effects) {nm}: {int(np.sum(np.abs(hp) > thr))}")
