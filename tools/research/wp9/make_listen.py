#!/usr/bin/env python3
"""WP9: blind, level-matched A/B files from hardware captures of two images (same stimulus, same RANGE).
  python3 -I tools/research/wp9/make_listen.py CAPDIR LABEL_A LABEL_B STIMDIR OUTDIR [--seed N]
Per item the two renders are aligned (dry channel), cut to the same excerpt, matched to the SAME RMS over the excerpt (the mean of the two), and written as X / Y in a random order.
The key (which image is X) goes to OUTDIR/listen-KEY.json and is not to be read before the owner has answered. Two mixes per item: WET (the octave alone) and MIX (dry + octave, 1:1, as a player hears it).
"""
import argparse, json, os, random, sys
import numpy as np, soundfile as sf
R = 44100
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hw_analyse import load, align
ITEMS = [  # name, capture suffix, stimulus, excerpt start/end in stimulus seconds
    ("E2_to_E3_notes", "notes-r0", "notes", 0.8, 14.0),
    ("fifth_over_low_E_B2", "dyads-r0", "dyads", 0.5, 4.8),
    ("bass_change_under_chord", "dyads-r0", "dyads", 25.0, 33.5),
    ("take1_comping", "gs-r0", "gs", 2.0, 14.0),
    ("take3_comping", "gs-r0", "gs", 42.0, 54.0),
]
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("capdir"); ap.add_argument("a"); ap.add_argument("b"); ap.add_argument("stimdir"); ap.add_argument("out"); ap.add_argument("--seed", type=int, default=9)
    a = ap.parse_args(); os.makedirs(a.out, exist_ok=True); rnd = random.Random(a.seed); key = {}
    for name, suf, st, t0, t1 in ITEMS:
        stim = sf.read(os.path.join(a.stimdir, st + ".wav"), dtype="float32")[0]; seg = slice(int(t0 * R), int(t1 * R)); rend = {}
        for lab in (a.a, a.b):
            p = os.path.join(a.capdir, f"{lab}-{suf}.wav")
            if not os.path.exists(p): rend = None; break
            cap = load(p); k, _ = align(stim, cap); x = cap[k:k + len(stim)]; rend[lab] = (x[seg, 0], x[seg, 1])
        if rend is None: print("skip", name); continue
        for mixname in ("WET", "MIX"):
            sig = {l: (w if mixname == "WET" else d + w) for l, (w, d) in rend.items()}
            tgt = np.mean([np.sqrt(np.mean(v ** 2)) for v in sig.values()])
            order = [a.a, a.b]; rnd.shuffle(order)
            for tag, lab in zip("XY", order):
                y = sig[lab] * (tgt / np.sqrt(np.mean(sig[lab] ** 2))); pk = np.abs(y).max()
                if pk > 0.95: y = y * 0.95 / pk
                sf.write(os.path.join(a.out, f"{name}_{mixname}_{tag}.wav"), y.astype("f4"), R, subtype="PCM_24")
            key[f"{name}_{mixname}"] = {"X": order[0], "Y": order[1], "matched_rms_dbfs": float(20 * np.log10(tgt))}
    json.dump(key, open(os.path.join(a.out, "listen-KEY.json"), "w"), indent=1)
    open(os.path.join(a.out, "README.txt"), "w").write("Blind A/B: for each item X and Y are the same phrase through two firmware versions, in random order, level-matched (same RMS over the excerpt). WET = the octave-down alone, MIX = dry + octave 1:1. Say which you prefer, or that you hear no difference, and whether either has a note that jumps out in level (E2 especially).\n")
    print("wrote", len(key), "pairs to", a.out)
if __name__ == "__main__":
    main()
