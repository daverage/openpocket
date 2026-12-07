#!/usr/bin/env python3
"""WP9: LOWEST OCTAVE HQ's level across the neck (single notes E2..E5, one per semitone), engine output vs input RMS, for two ln_render builds.
A harmonic note (partials 1..6 at 1/h) of 0.5 s each with gaps; level = RMS over the last 0.2 s of the note.  Reports per build mean/min/max (dB)
and the per-note difference candidate - reference.   python3 -I tools/research/ln_levels.py CAND [REF] [--range 0]"""
import argparse, os, subprocess, tempfile, numpy as np
RATE = 44100
ap = argparse.ArgumentParser(); ap.add_argument("cand"); ap.add_argument("ref", nargs="?"); ap.add_argument("--range", type=int, default=0)
ap.add_argument("--lo", type=int, default=40); ap.add_argument("--hi", type=int, default=76); ap.add_argument("--csv")
a = ap.parse_args()
mid = list(range(a.lo, a.hi + 1)); note, gap = int(0.5 * RATE), int(0.3 * RATE)
x = np.zeros((note + gap) * len(mid), dtype="<f4")
for k, m in enumerate(mid):
    f = 440 * 2 ** ((m - 69) / 12); t = np.arange(note) / RATE
    y = sum(np.sin(2 * np.pi * f * h * t) / h for h in range(1, 7) if f * h < 0.45 * RATE) * 0.1
    x[k * (note + gap): k * (note + gap) + note] = y * np.minimum(1, t * 200)
def levels(exe):
    with tempfile.TemporaryDirectory() as d:
        i, o = os.path.join(d, "i"), os.path.join(d, "o"); x.tofile(i)
        subprocess.run([exe, str(a.range), i, o], check=True); y = np.fromfile(o, dtype="<f4")
    r = []
    for k in range(len(mid)):
        s = k * (note + gap); sl = slice(s + note - int(0.2 * RATE), s + note)
        r.append(20 * np.log10(np.sqrt(np.mean(y[sl] ** 2)) / np.sqrt(np.mean(x[sl] ** 2)) + 1e-12))
    return np.array(r)
c = levels(a.cand); r = levels(a.ref) if a.ref else None
def st(v): return "mean %.1f  min %.1f  max %.1f  ripple(p-p) %.1f dB" % (v.mean(), v.min(), v.max(), v.max() - v.min())
print("cand E2..E5:", st(c)); print("cand E2..A3 (notes 40..57):", st(c[:18]))
if r is not None:
    print("ref  E2..E5:", st(r)); print("ref  E2..A3 (notes 40..57):", st(r[:18])); d = c - r
    print("cand-ref per note: mean %.1f  min %.1f  max %.1f dB" % (d.mean(), d.min(), d.max()))
    if a.csv: np.savetxt(a.csv, np.c_[mid, c, r, d], delimiter=",", header="midi,cand,ref,diff", fmt="%.2f")
