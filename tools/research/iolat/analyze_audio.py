#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# research/io-latency: noise floor, spurs and crackle of the unnormalised WAVs of audiotest.mjs.   python3 analyze_audio.py DIR [DIR2 ...]
# Per file and channel: RMS and A-weighted RMS in dBFS (after discarding the first 2 s), the strongest spectral peaks (Welch, 16384 points, 20 Hz to 20 kHz, listed when more than
# 12 dB above the local median level), and an impulse count (samples more than 8 sigma from a 2 kHz high-passed signal, per minute). Numbers only; nothing is normalised.
import sys, glob, os, json
import numpy as np
from scipy import signal
import soundfile as sf

def aw(f):
    f2 = f * f
    ra = (12194.0**2 * f2 * f2) / ((f2 + 20.6**2) * np.sqrt((f2 + 107.7**2) * (f2 + 737.9**2)) * (f2 + 12194.0**2))
    return ra / 0.7943  # about 0 dB at 1 kHz (ra(1k) = 0.7943)

def db(x): return 20 * np.log10(max(x, 1e-12))

def analyse(path):
    x, fs = sf.read(path, always_2d=True, dtype="float64")
    x = x[int(2 * fs):]
    out = {"file": path, "fs": fs, "secs": round(len(x) / fs, 1), "ch": []}
    for c in range(x.shape[1]):
        y = x[:, c] - np.mean(x[:, c])
        f, p = signal.welch(y, fs, nperseg=16384, window="hann")
        band = (f >= 20) & (f <= 20000); df = f[1] - f[0]
        rms = db(np.sqrt(np.sum(p[band]) * df)); arms = db(np.sqrt(np.sum(p[band] * aw(f[band]) ** 2) * df))
        med = signal.medfilt(10 * np.log10(p[band] + 1e-30), 301); lv = 10 * np.log10(p[band] + 1e-30)
        pk, _ = signal.find_peaks(lv - med, height=12, distance=3)
        peaks = sorted([(float(f[band][i]), float(lv[i] - med[i]), float(10 * np.log10(p[band][i] * df))) for i in pk], key=lambda t: -t[1])[:10]
        hp = signal.sosfilt(signal.butter(4, 2000, "hp", fs=fs, output="sos"), y)
        s = np.std(hp); imp = int(np.sum(np.abs(hp) > 8 * s)) if s > 0 else 0
        out["ch"].append({"rms_dbfs": round(rms, 2), "a_weighted_dbfs": round(arms, 2),
                          "peaks_hz_over_median_db_level": [[round(a, 1), round(b, 1), round(c_, 1)] for a, b, c_ in peaks],
                          "impulses_8sigma_per_min": round(imp / (len(y) / fs / 60), 1), "peak_abs": round(float(np.max(np.abs(x[:, c]))), 6)})
    return out

if __name__ == "__main__":
    res = []
    for d in sys.argv[1:]:
        for f in sorted(glob.glob(os.path.join(d, "c*.wav"))):
            r = analyse(f); res.append(r)
            print(os.path.basename(os.path.dirname(f)), os.path.basename(f), json.dumps(r["ch"]))
    json.dump(res, open("audio-analysis.json", "w"), indent=1)
