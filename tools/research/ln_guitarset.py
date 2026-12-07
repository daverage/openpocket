#!/usr/bin/env python3
"""WP9: LOWEST OCTAVE HQ's lowest-note isolation on recorded guitar (GuitarSet mono pickup mixes), scored on the ENGINE'S OUTPUT.

The 69.6 % in docs/research/LOWEST-OCTAVE-BENCH.md scored a different thing (the v51 resonator selector's emitted pitch, code retired
from the tree); it is NOT comparable to this tool. Here the engine's wet octave-down output is analysed (Hann FFT, default 8192 samples
= 186 ms, hop 2048) in frames where the set of sounding annotated notes is unchanged over the whole window (each note at least 30 ms old
at the window start). Per frame with >= 2 notes: wanted = power in +-3 % of f_low/2; unwanted = the largest power at f_n/2 over the other
notes at least 3 semitones above and not an exact octave multiple of the lowest (those share a partial). R = unwanted/wanted in dB.
  correct   R <= 0 dB   (the lowest note's octave is the loudest of the candidates: the analogue of 'selected the lowest')
  isolated  R <= -10 dB (the upper notes' octaves are 10 dB below)
  lost      wanted < -40 dB re the frame's loudest candidate band (the lowest note's octave is missing)
Paired by frame with a second run (--vs): dWanted = candidate wanted power / reference wanted power (dB), median.
Needs build/guitarset (mono/*_comp_mix.wav and annotation/*.jams). Host only.

  python3 -I tools/research/ln_guitarset.py build/ln_render [--vs build/ln_render_base] [--takes 24 --offset 24 --range 0 --win 8192]
"""
import argparse, json, os, subprocess, sys, tempfile, wave
import numpy as np

RATE = 44100
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GS = [os.environ.get("GUITARSET", ""), os.path.join(ROOT, "build", "guitarset"), os.path.expanduser("~/Documents/GitHub/openpocket/build/guitarset")]

def guitarset_dir():
    for d in GS:
        if d and os.path.isdir(os.path.join(d, "mono")): return d
    sys.exit("ln_guitarset: GuitarSet not found (set GUITARSET=dir containing mono/ and annotation/)")

def read_di(path):
    with wave.open(str(path), "rb") as s:
        if (s.getframerate(), s.getsampwidth(), s.getnchannels()) != (RATE, 2, 1): raise ValueError(f"{path}: expected 44.1 kHz mono PCM16")
        return np.frombuffer(s.readframes(s.getnframes()), dtype="<i2").astype("<f4") / 32768.0

def jams_notes(fn):
    d = json.load(open(fn)); out = []
    for an in d["annotations"]:
        if an["namespace"] != "note_midi": continue
        data = an["data"]
        if isinstance(data, dict): data = [dict(time=t, duration=du, value=v) for t, du, v in zip(data["time"], data["duration"], data["value"])]
        for o in data: out.append((o["time"], o["time"] + o["duration"], round(o["value"])))
    return sorted(out)

def hz(m): return 440.0 * 2 ** ((m - 69) / 12)

def frames(notes, n, win, hop, settle=0.03):
    """(centre sample, sorted midi tuple) for windows whose note set does not change and whose notes are old enough"""
    res = []
    for s in range(0, n - win, hop):
        a, b = s / RATE, (s + win) / RATE
        act = [m for t0, t1, m in notes if t0 + settle <= a and t1 >= b]
        anyn = [m for t0, t1, m in notes if t0 < b and t1 > a]
        if len(set(anyn)) == len(set(act)) and len(act) >= 2: res.append((s, tuple(sorted(set(act)))))
    return res

def band(sp, f, rel=0.03):
    k0, k1 = f * (1 - rel) * a_len / RATE, f * (1 + rel) * a_len / RATE
    i0, i1 = int(np.floor(k0)), int(np.ceil(k1)) + 1
    return float(sp[max(i0, 1):i1].sum()) + 1e-30

def score(exe, args, files, gs):
    global a_len
    a_len = args.win
    w = np.hanning(args.win)
    rows = []
    with tempfile.TemporaryDirectory() as d:
        jobs = []
        for wav in files:
            x = read_di(wav); i, o = os.path.join(d, wav.stem + ".in"), os.path.join(d, wav.stem + ".out")
            x.tofile(i); jobs += [i, o]
        subprocess.run([exe, str(args.range), *jobs], check=True)
        for wav in files:
            x = read_di(wav); y = np.fromfile(os.path.join(d, wav.stem + ".out"), dtype="<f4")
            notes = jams_notes(os.path.join(gs, "annotation", wav.stem.removesuffix("_mix") + ".jams"))
            for s, ms in frames(notes, len(y), args.win, args.hop):
                low = ms[0]; oth = [m for m in ms[1:] if m - low >= 3 and (m - low) % 12]
                if not oth: continue
                sp = np.abs(np.fft.rfft(y[s:s + args.win] * w)) ** 2
                wanted = band(sp, hz(low) / 2); un = max(band(sp, hz(m) / 2) for m in oth)
                rows.append((wav.stem, s, low, len(ms), wanted, un, (ms[-1] - low)))
    return rows

def summarize(rows, ref=None):
    wnt = np.array([r[4] for r in rows]); un = np.array([r[5] for r in rows])
    R = 10 * np.log10(un / wnt)
    out = {"frames": len(rows), "correct_pct": 100 * float(np.mean(R <= 0)), "isolated_pct": 100 * float(np.mean(R <= -10)),
           "lost_pct": 100 * float(np.mean(10 * np.log10(wnt / np.maximum(wnt, un)) < -40)), "R_median_db": float(np.median(R))}
    # lost = the lowest note's octave sits 40 dB under the loudest candidate band
    out["lost_pct"] = 100 * float(np.mean(10 * np.log10(wnt / np.maximum(wnt, un)) < -40))
    if ref is not None:
        rw = np.array([r[4] for r in ref]); assert len(rw) == len(wnt)
        dd = 10 * np.log10(wnt / rw); out["dWanted_median_db"] = float(np.median(dd)); out["dWanted_p10_db"] = float(np.percentile(dd, 10))
    return out

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("exe"); ap.add_argument("--vs"); ap.add_argument("--takes", type=int, default=24); ap.add_argument("--offset", type=int, default=24)
    ap.add_argument("--range", type=int, default=0); ap.add_argument("--win", type=int, default=8192); ap.add_argument("--hop", type=int, default=2048)
    ap.add_argument("--json")
    a = ap.parse_args()
    gs = guitarset_dir()
    from pathlib import Path
    files = sorted((Path(gs) / "mono").glob("*_comp_mix.wav"))[a.offset:a.offset + a.takes]
    if len(files) != a.takes: sys.exit("requested GuitarSet takes are missing")
    rows = score(a.exe, a, files, gs); ref = score(a.vs, a, files, gs) if a.vs else None
    r = summarize(rows, ref); print(json.dumps(r))
    if a.json: json.dump(r, open(a.json, "w"))

if __name__ == "__main__":
    main()
