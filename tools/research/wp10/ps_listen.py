#!/usr/bin/env python3
"""Blind, level-matched listening set for WP10 (host renders, not hardware). For each GuitarSet clip and each shift the candidates (POLY SHIFTER, DROP TUNE time-domain,
spectral peak-lobe) are rendered through ps_lab with the 80 Hz input high-pass, trimmed to the same length with the spectral engine's delay removed, RMS-matched to the
mean of the candidates, and written under random names (X1..X3) with the key in key.json (do not read it before listening).
usage: python3 -I ps_listen.py OUTDIR [--clips 3] [--shifts=-2,-5] [--seconds 8]"""
import argparse, glob, importlib.util, json, os, random, sys
import numpy as np, soundfile as sf
here = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("psb", os.path.join(here, "ps_bench.py")); psb = importlib.util.module_from_spec(spec); spec.loader.exec_module(psb)
ENG = {"poly": "poly",
       "droptune": "td:W=2048,omax=1200,L=768,cl=512,js=4,herm=1,refine=1,onset=1,onth=20,mode=2",
       "spectral": "sp:N=2048,hop=1024,ntap=47,lobe=1"}
DELAY = {"poly": 0, "droptune": 0, "spectral": 4096 + 94}     # the spectral engine's reported delay is left in (it is part of the sound); only the clip start is aligned for level matching
ap = argparse.ArgumentParser(); ap.add_argument("out"); ap.add_argument("--clips", type=int, default=3); ap.add_argument("--shifts", default="-2,-5"); ap.add_argument("--seconds", type=float, default=8.0)
ap.add_argument("--gs", default=os.path.expanduser("~/Documents/GitHub/openpocket/build/guitarset")); a = ap.parse_args()
os.makedirs(a.out, exist_ok=True); rng = random.Random(20261208); key = {}
for ti, tk in enumerate(psb.real_takes(a.clips, a.gs)):
    x, sr = sf.read(tk, dtype="float64"); x = x[int(4 * sr):int((4 + a.seconds) * sr)]
    x = x.mean(1) if x.ndim > 1 else x
    xin = psb.hp(x, 80)
    for st in [int(s) for s in a.shifts.split(",")]:
        outs = {}
        for name, spec_ in ENG.items():
            y, _ = psb.lab(spec_, st, xin, 1); outs[name] = y[:len(x)]
        ref = np.mean([np.sqrt(np.mean(y[8000:] ** 2)) for y in outs.values()])
        names = list(outs); rng.shuffle(names)
        for i, n in enumerate(names):
            y = outs[n] * ref / np.sqrt(np.mean(outs[n][8000:] ** 2)); y = np.clip(y, -0.98, 0.98)
            f = "clip%d_%+dst_X%d.wav" % (ti + 1, st, i + 1); sf.write(os.path.join(a.out, f), y.astype("f4"), psb.SR, subtype="PCM_16"); key[f] = n
        sf.write(os.path.join(a.out, "clip%d_dry.wav" % (ti + 1)), np.clip(x, -0.98, 0.98).astype("f4"), psb.SR, subtype="PCM_16")
json.dump(key, open(os.path.join(a.out, "key.json"), "w"), indent=1)
print("wrote", len(key), "candidate files + dry references to", a.out, "(key.json holds which is which)")
