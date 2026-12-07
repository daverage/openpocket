#!/usr/bin/env python3
"""WP9: artefact screen of LOWEST OCTAVE HQ on recorded guitar (GuitarSet mono mixes), two ln_render builds side by side, engine output only.
  peak          largest |sample| (full scale 1)
  nonfinite     NaN/inf samples (must be 0)
  hf_share_pct  share of the output's energy above 400 Hz (a -1 octave of a guitar is bass: more HF = more splice/gain-switch residue)
  step_p999_db  99.9th percentile of the 2.5 ms-hop change of the 5 ms RMS envelope (dB), where the envelope is within 40 dB of its take's peak:
                a gain that switches abruptly (a band muted or unmuted on a held note) shows as a large step
  python3 -I tools/research/ln_artefacts.py CAND REF [--takes 24 --offset 24 --range 0]"""
import argparse, os, subprocess, sys, tempfile
from pathlib import Path
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ln_guitarset import read_di, guitarset_dir
ap = argparse.ArgumentParser(); ap.add_argument("cand"); ap.add_argument("ref"); ap.add_argument("--takes", type=int, default=24)
ap.add_argument("--offset", type=int, default=24); ap.add_argument("--range", type=int, default=0)
a = ap.parse_args()
files = sorted((Path(guitarset_dir()) / "mono").glob("*_comp_mix.wav"))[a.offset:a.offset + a.takes]
RATE = 44100
def measure(exe):
    res = dict(peak=0.0, nonfinite=0, hf=[], steps=[])
    with tempfile.TemporaryDirectory() as d:
        jobs = []
        for w in files:
            i, o = os.path.join(d, w.stem + ".in"), os.path.join(d, w.stem + ".out"); read_di(w).astype("<f4").tofile(i); jobs += [i, o]
        subprocess.run([exe, str(a.range), *jobs], check=True)
        for w in files:
            y = np.fromfile(os.path.join(d, w.stem + ".out"), dtype="<f4")
            res["nonfinite"] += int((~np.isfinite(y)).sum()); y = np.nan_to_num(y)
            res["peak"] = max(res["peak"], float(np.abs(y).max()))
            sp = np.abs(np.fft.rfft(y)) ** 2; f = np.fft.rfftfreq(len(y), 1 / RATE)
            res["hf"].append(100 * sp[f > 400].sum() / (sp.sum() + 1e-30))
            hop, win = int(0.0025 * RATE), int(0.005 * RATE)
            e = np.sqrt(np.convolve(y * y, np.ones(win) / win, mode="valid"))[::hop]
            db = 20 * np.log10(e + 1e-9); live = db > db.max() - 40
            dd = np.abs(np.diff(db)); res["steps"].append(dd[live[1:] & live[:-1]])
    st = np.concatenate(res["steps"])
    return dict(peak=res["peak"], nonfinite=res["nonfinite"], hf_share_pct=float(np.mean(res["hf"])), step_p999_db=float(np.percentile(st, 99.9)), step_p99_db=float(np.percentile(st, 99)))
c, r = measure(a.cand), measure(a.ref)
print("%-14s %10s %10s" % ("", "candidate", "reference"))
for k in c: print("%-14s %10.3f %10.3f" % (k, c[k], r[k]))
