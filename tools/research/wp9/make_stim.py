#!/usr/bin/env python3
"""WP9 hardware stimuli (44.1 kHz mono PCM16), the same harmonic-note model as tools/research/pitch_qa.c (partial h at 1/h, 6 partials):
  notes.wav   E2..E5 one semitone per 0.5 s note + 0.3 s gap, amplitude 0.12 (like the PL-1 fixtures)  -> level across the neck
  dyads.wav   E2/B2, E2/B2 weak, E2/E3, E2/G2, D2/A2 weak (3 s each, 1 s gaps), the staggered onset (B2 then E2) and the bass change under E3+G#3
  gs.wav      GuitarSet comping takes 24..27 (the first 20 s of each, native level)
python3 -I tools/research/wp9/make_stim.py OUTDIR"""
import os, sys, wave
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from ln_guitarset import read_di, guitarset_dir
from pathlib import Path
R = 44100
def note(x, a, b, f, amp=0.12, fund=1.0):
    n = int((b - a) * R); t = np.arange(n) / R
    y = sum((amp / h) * (fund if h == 1 else 1.0) * np.sin(2 * np.pi * f * h * t + h * 0.7 + f * 0.01) for h in range(1, 7) if h * f < 0.45 * R)
    r = R // 1000; g = np.ones(n); g[:r] = np.arange(r) / r; g[-r:] = np.arange(r, 0, -1) / r
    i = int(a * R); x[i:i + n] += (y * g).astype("f4")
def hz(m): return 440 * 2 ** ((m - 69) / 12)
def wav(path, x):
    with wave.open(path, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(R); w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
x = np.zeros(int(1.0 * R) + 37 * int(0.8 * R), "f4")
for k, m in enumerate(range(40, 77)): note(x, 1.0 + 0.8 * k, 1.5 + 0.8 * k, hz(m))
wav(os.path.join(out, "notes.wav"), x)
DY = [(82.41, 123.47, 1.0), (82.41, 123.47, 0.25), (82.41, 164.81, 1.0), (82.41, 98.0, 1.0), (73.42, 110.0, 0.25)]
segs = []; T = 1.0
for lo, hi, fu in DY: segs.append((T, 3.0, lo, hi, fu)); T += 4.0
x = np.zeros(int((T + 4 + 4 + 4) * R), "f4")
for t0, d, lo, hi, fu in segs: note(x, t0, t0 + d, lo, fund=fu); note(x, t0, t0 + d, hi)
t0 = T + 0.2                     # staggered onset: B2 held, E2 joins 1.1 s later
note(x, t0, t0 + 3.0, 123.47); note(x, t0 + 1.1, t0 + 3.0, 82.41)
t0 += 4.0                        # bass change under E3 + G#3: E2 then A2
note(x, t0, t0 + 3.0, 164.81, 0.06); note(x, t0, t0 + 3.0, 207.65, 0.06); note(x, t0 + 0.1, t0 + 1.3, 82.41); note(x, t0 + 1.3, t0 + 3.0, 110.0)
wav(os.path.join(out, "dyads.wav"), x[: int((t0 + 3.5) * R)])
gs = Path(guitarset_dir()) / "mono"
takes = sorted(gs.glob("*_comp_mix.wav"))[24:28]
wav(os.path.join(out, "gs.wav"), np.concatenate([read_di(t)[: 20 * R] for t in takes]))
print("wrote notes.wav dyads.wav gs.wav to", out, [t.name for t in takes])
