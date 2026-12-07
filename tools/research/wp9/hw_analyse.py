#!/usr/bin/env python3
"""WP9: analyse hardware captures (tools/research/wp9/hwcap.sh) against the host engine on the same stimuli.
  python3 -I tools/research/wp9/hw_analyse.py CAPDIR LABEL STIMDIR HOSTEXE_BASE HOSTEXE_CAND [--json OUT]
Per capture: the dry (right) channel is cross-correlated with the stimulus to find the start; the wet (left) channel from there is scored:
  notes  level of each note E2..E5 (RMS of the wet over RMS of the stimulus, 0.20-0.45 s into the note), per RANGE; host renders of the same stimulus give the prediction
  dyads  power at lo/2 and hi/2 (+-3 %), steady window 1.0-3.0 s, unwanted/wanted in dB
  gs     the GuitarSet frame score of tools/research/ln_guitarset.py on the captured output
"""
import argparse, json, os, subprocess, sys, tempfile
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from ln_guitarset import jams_notes, frames, band, guitarset_dir
import ln_guitarset as G
from pathlib import Path
R = 44100
def hz(m): return 440 * 2 ** ((m - 69) / 12)
def load(p):
    x, sr = sf.read(p, dtype="float32"); assert sr == R and x.shape[1] == 2, (sr, x.shape); return x
def align(stim, cap):
    """sample index in cap where stim starts (from the dry channel), by FFT cross-correlation"""
    d = cap[:, 1]; n = min(len(stim), len(d)); a = stim[:n]; b = d[: n + 4 * R]
    N = 1 << int(np.ceil(np.log2(len(a) + len(b))))
    c = np.fft.irfft(np.fft.rfft(b, N) * np.conj(np.fft.rfft(a, N)), N)[: len(b)]
    k = int(np.argmax(c)); g = float(c[k] / (np.dot(a, a) + 1e-30))
    return k, g
HPF_HZ = 80.0   # the pedal's global input high-pass (the stored default; the host engine renders without it, so it is applied here, 2nd order Butterworth, measured to reproduce the hardware dyads exactly)
def render_host(exe, stim, rng):
    if HPF_HZ:
        from scipy import signal
        stim = signal.sosfilt(signal.butter(2, HPF_HZ, "hp", fs=R, output="sos"), stim).astype("float32")
    with tempfile.TemporaryDirectory() as d:
        i, o = os.path.join(d, "i"), os.path.join(d, "o"); stim.astype("<f4").tofile(i)
        subprocess.run([exe, str(rng), i, o], check=True); return np.fromfile(o, dtype="<f4")
def rms(x): return float(np.sqrt(np.mean(x.astype("f8") ** 2)) + 1e-12)
def notes_levels(wet, stim):
    out = []
    for k in range(37):
        t0 = 1.0 + 0.8 * k; a, b = int((t0 + 0.20) * R), int((t0 + 0.45) * R)
        out.append(20 * np.log10(rms(wet[a:b]) / rms(stim[a:b])))
    return np.array(out)
def spec_band(y, f):
    w = np.hanning(len(y)); sp = np.abs(np.fft.rfft(y * w)) ** 2
    k0, k1 = f * 0.97 * len(y) / R, f * 1.03 * len(y) / R
    return float(sp[max(1, int(np.floor(k0))): int(np.ceil(k1)) + 1].sum()) + 1e-30
DY = [(82.41, 123.47), (82.41, 123.47), (82.41, 164.81), (82.41, 98.0), (73.42, 110.0)]
DYN = ["E2B2", "E2B2w", "E2E3", "E2G2", "D2A2w"]
def dyad_unw(wet):
    r = {}
    for k, (lo, hi) in enumerate(DY):
        t0 = 1.0 + 4.0 * k; y = wet[int((t0 + 1.0) * R): int((t0 + 3.0) * R)]
        r[DYN[k]] = 10 * np.log10(spec_band(y, hi / 2) / spec_band(y, lo / 2))
    return r
def gs_score(wet, takes, gs):
    rows = []
    G.a_len = 8192; w = np.hanning(8192)
    for t, wav in enumerate(takes):
        y = wet[t * 20 * R:(t + 1) * 20 * R]
        notes = jams_notes(os.path.join(gs, "annotation", wav.stem.removesuffix("_mix") + ".jams"))
        for s, ms in frames(notes, len(y), 8192, 2048):
            low = ms[0]; oth = [m for m in ms[1:] if m - low >= 3 and (m - low) % 12]
            if not oth or s + 8192 > len(y): continue
            sp = np.abs(np.fft.rfft(y[s:s + 8192] * w)) ** 2
            rows.append((band(sp, hz(low) / 2), max(band(sp, hz(m) / 2) for m in oth)))
    wn = np.array([r[0] for r in rows]); un = np.array([r[1] for r in rows]); Rr = 10 * np.log10(un / wn)
    return dict(frames=len(rows), correct_pct=100 * float(np.mean(Rr <= 0)), isolated_pct=100 * float(np.mean(Rr <= -10)), R_median_db=float(np.median(Rr)))
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("capdir"); ap.add_argument("label"); ap.add_argument("stimdir"); ap.add_argument("exe_base"); ap.add_argument("exe_cand")
    ap.add_argument("--json"); ap.add_argument("--hpf", type=float, default=80.0, help="global input high-pass modelled on the host (0 = none)"); ap.add_argument("--host", choices=["base", "cand"], default=None, help="which host build predicts this image (default: from the label: ...1055/1053 base, 1056/1054 cand)")
    a = ap.parse_args(); global HPF_HZ; HPF_HZ = a.hpf
    host = a.host or ("cand" if any(s in a.label for s in ("1054", "1056")) else "base")
    exe = a.exe_cand if host == "cand" else a.exe_base
    stim = {n: sf.read(os.path.join(a.stimdir, n + ".wav"), dtype="float32")[0] for n in ("notes", "dyads", "gs")}
    res = {"label": a.label, "host_model": host}
    gs = guitarset_dir(); takes = sorted((Path(gs) / "mono").glob("*_comp_mix.wav"))[24:28]
    for r in (0, 1, 25, 50, 100):
        p = os.path.join(a.capdir, f"{a.label}-notes-r{r}.wav")
        if not os.path.exists(p): continue
        cap = load(p); k, g = align(stim["notes"], cap); wet = cap[k:k + len(stim["notes"]), 0]
        hw = notes_levels(wet, stim["notes"]); ho = notes_levels(render_host(exe, stim["notes"], r), stim["notes"])
        res[f"notes_r{r}"] = dict(align=k, dry_gain=g, hw=hw.tolist(), host=ho.tolist(), diff_mean=float((hw - ho).mean()), diff_absmax=float(np.abs(hw - ho).max()),
                                  hw_E2=float(hw[0]), host_E2=float(ho[0]), hw_mean=float(hw.mean()), hw_ripple_E2_A3=float(hw[:18].max() - hw[:18].min()))
    p = os.path.join(a.capdir, f"{a.label}-dyads-r0.wav")
    if os.path.exists(p):
        cap = load(p); k, g = align(stim["dyads"], cap); wet = cap[k:k + len(stim["dyads"]), 0]
        res["dyads"] = dict(hw=dyad_unw(wet), host=dyad_unw(render_host(exe, stim["dyads"], 0)))
    p = os.path.join(a.capdir, f"{a.label}-gs-r0.wav")
    if os.path.exists(p):
        cap = load(p); k, g = align(stim["gs"], cap); wet = cap[k:k + len(stim["gs"]), 0]
        res["gs"] = dict(hw=gs_score(wet, takes, gs), host=gs_score(render_host(exe, stim["gs"], 0), takes, gs))
    print(json.dumps({k: (v if k in ("label", "host_model") else {kk: vv for kk, vv in v.items() if kk not in ("hw", "host") or k in ("dyads", "gs")}) for k, v in res.items()}, indent=1))
    if a.json: json.dump(res, open(a.json, "w"))
if __name__ == "__main__":
    main()
