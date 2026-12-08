#!/usr/bin/env python3
"""WP10 pitch-shifter benchmark. Renders engines through build/ps_lab on synthetic and recorded guitar and scores them.
  python3 -I tools/research/wp10/ps_bench.py --engines poly,td:W=1024 --shifts -2,-5 [--hpf 80|0|both] [--real N] [--json out.json] [--keep DIR]
Engine spec: NAME[:key=value,key=value] (NAME is a ps_lab engine). Metrics (every one is a number a regression gate can read):
  pitch_cents      error of the strongest partial of a sustained note against the exact shifted pitch
  wanted/orig/other_pct  share of the spectrum energy (40 Hz..8 kHz) on the shifted partials of the notes that play / on their ORIGINAL partials / elsewhere
  am_pct           amplitude modulation of the lowest shifted partial (envelope std/mean in a +-15 Hz band): the splice / beating figure
  hf_db            energy above 6 kHz relative to the whole output (synthetic notes have none: splice clicks and aliasing)
  harm_dev_db      per-harmonic-index level change against the input (std over indices 1..8, after removing the mean): tone preservation
  onset_ms         pluck: time from the input's 10 % attack point to the output's (the latency a player feels), rise_ratio: 10-90 % rise time out / in
  burst_ms         noise burst: first-wet latency
  alias_db         a 13 kHz sine shifted up 12 st: energy at the fold-back frequency re the input
  ns_mean/p99/max, state_bytes   host time per 64-frame block (proxy; compare to POLY SHIFTER's measured 26 % on the pedal) and the engine's state
"""
import argparse, glob, json, os, subprocess, sys, tempfile
import numpy as np
from scipy import signal
import soundfile as sf
SR = 44100
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
LAB = os.path.join(ROOT, "build", "ps_lab")
def hz(m): return 440.0 * 2 ** ((m - 69) / 12.0)
NOTE = {"E2": 40, "B2": 47, "E3": 52, "G#3": 56, "B3": 59, "E4": 64, "A2": 45, "D3": 50, "G3": 55, "A3": 57, "C3": 48, "G2": 43, "D2": 38}

def pluck(f0, dur, amp=0.12, tau=1.0, B=2e-5, nh=12, ph=0.0):
    n = int(dur * SR); t = np.arange(n) / SR; y = np.zeros(n)
    for k in range(1, nh + 1):
        fk = k * f0 * np.sqrt(1 + B * k * k)
        if fk > 0.45 * SR: break
        y += amp / k ** 0.9 * np.exp(-t / (tau / (1 + 0.25 * (k - 1)))) * np.sin(2 * np.pi * fk * t + ph + 0.7 * k)
    a = int(0.0004 * SR); y[:a] *= np.arange(a) / a
    return y
def place(x, y, t0):
    a = int(t0 * SR); x[a:a + len(y)] += y[:max(0, len(x) - a)]
def synth_chord(names, dur, tau, stagger=0.0, total=None):
    x = np.zeros(int((total or dur + 0.5) * SR))
    for i, nm in enumerate(names): place(x, pluck(hz(NOTE[nm]), dur, tau=tau, ph=i * 0.9), 0.3 + i * stagger)
    return x

def make_stimuli():
    S = {}
    S["sine220"] = dict(x=0.15 * np.sin(2 * np.pi * 220 * np.arange(4 * SR) / SR), notes=[(220.0, 0.8, 3.6)], kind="sus")
    for nm in ("E2", "A3"): S["sus_" + nm] = dict(x=synth_chord([nm], 4.0, 40.0, total=4.5), notes=[(hz(NOTE[nm]), 0.8, 4.0)], kind="sus")
    S["chord_pw"] = dict(x=synth_chord(["E2", "B2", "E3"], 4.0, 40.0, total=4.5), notes=[(hz(NOTE[n]), 0.8, 4.0) for n in ("E2", "B2", "E3")], kind="sus")
    ce = ["E2", "B2", "E3", "G#3", "B3", "E4"]
    S["chord_E"] = dict(x=synth_chord(ce, 4.0, 40.0, total=4.5), notes=[(hz(NOTE[n]), 0.8, 4.0) for n in ce], kind="sus")
    S["chord_Am_lo"] = dict(x=synth_chord(["A2", "E3", "A3"], 4.0, 40.0, total=4.5), notes=[(hz(NOTE[n]), 0.8, 4.0) for n in ("A2", "E3", "A3")], kind="sus")
    S["strum_E"] = dict(x=synth_chord(ce, 3.0, 1.6, stagger=0.014, total=4.0), notes=[(hz(NOTE[n]), 0.8, 2.5) for n in ce], kind="sus")
    pl = ["E2", "A2", "D3", "G3", "E2", "A2", "D3", "G3"]; x = np.zeros(int(6 * SR)); ev = []
    for i, nm in enumerate(pl): place(x, pluck(hz(NOTE[nm]), 0.6, amp=0.2, tau=0.5), 0.3 + 0.6 * i); ev.append(0.3 + 0.6 * i)
    S["plucks"] = dict(x=x, events=ev, kind="pluck")
    r = np.random.default_rng(7); x = np.zeros(int(2 * SR)); n = int(0.12 * SR); b = r.standard_normal(n) * 0.2; b[:int(0.0002 * SR)] *= np.linspace(0, 1, int(0.0002 * SR)); x[int(0.5 * SR):int(0.5 * SR) + n] = b
    S["burst"] = dict(x=x, events=[0.5], kind="burst")
    S["alias13k"] = dict(x=0.2 * np.sin(2 * np.pi * 13000 * np.arange(2 * SR) / SR), kind="alias")
    return S

def hp(x, f):
    return signal.sosfilt(signal.butter(2, f, "hp", fs=SR, output="sos"), x) if f else x

def lab(spec, st, x, passes=3):
    name, _, opts = spec.partition(":"); opts = [o for o in opts.split(",") if o]
    with tempfile.TemporaryDirectory() as d:
        i, o = os.path.join(d, "i"), os.path.join(d, "o"); x.astype("<f4").tofile(i)
        r = subprocess.run([LAB, name, str(st), i, o, "--passes", str(passes)] + opts, capture_output=True, text=True)
        if r.returncode: raise SystemExit("ps_lab failed: " + r.stderr)
        return np.fromfile(o, dtype="<f4").astype("f8"), json.loads(r.stdout)

def pspec(y, a, b, nfft=32768):
    seg = y[int(a * SR):int(b * SR)]; w = np.hanning(len(seg)); P = np.abs(np.fft.rfft(seg * w, nfft)) ** 2
    return np.fft.rfftfreq(nfft, 1 / SR), P
def comb_mask(fr, freqs, tol=0.02, nh=8, fmax=8000):
    m = np.zeros(len(fr), bool)
    for f in freqs:
        for k in range(1, nh + 1):
            c = f * k
            if c > fmax: break
            m |= np.abs(fr - c) <= tol * c + 2.0
    return m
def shares(y, notes, r, a, b):
    fr, P = pspec(y, a, b); band = (fr >= 40) & (fr <= 8000)
    mw = comb_mask(fr, [f * r for f in notes]); mo = comb_mask(fr, notes) & ~mw
    tot = P[band].sum() + 1e-30
    return 100 * P[band & mw].sum() / tot, 100 * P[band & mo].sum() / tot, 100 * P[band & ~mw & ~mo].sum() / tot
def peak_cents(y, f_exp, a, b):
    fr, P = pspec(y, a, b, 65536); m = (fr > f_exp * 0.92) & (fr < f_exp * 1.08); k = np.argmax(P * m)
    if 0 < k < len(P) - 1:
        l, c, rr = np.log(P[k - 1] + 1e-30), np.log(P[k] + 1e-30), np.log(P[k + 1] + 1e-30); k = k + 0.5 * (l - rr) / (l - 2 * c + rr)
    return 1200 * np.log2((k * SR / 65536) / f_exp)
def am_pct(y, f, a, b):
    bw = max(15.0, 0.0)
    sos = signal.butter(3, [max(10.0, f - bw), f + bw], "bp", fs=SR, output="sos"); z = signal.sosfilt(sos, y)
    seg = z[int(a * SR):int(b * SR)]; e = np.abs(signal.hilbert(seg))[int(0.1 * SR):-int(0.1 * SR)]
    from scipy.ndimage import uniform_filter1d
    tr = uniform_filter1d(e, int(0.4 * SR), mode='nearest')         # the natural decay of the note is not modulation
    q = e / (tr + 1e-12); return 100 * np.std(q)
def hf_db(y, a, b):
    fr, P = pspec(y, a, b); return 10 * np.log10(P[fr > 6000].sum() / (P.sum() + 1e-30) + 1e-14)
def harm_levels(y, f0, a, b, nh=8, tol=0.025):
    fr, P = pspec(y, a, b); out = []
    for k in range(1, nh + 1):
        m = np.abs(fr - k * f0) <= tol * k * f0 + 2.0; out.append(10 * np.log10(P[m].sum() + 1e-30))
    return np.array(out)
def env(y, fc=1000):
    return signal.sosfilt(signal.butter(2, fc, "lp", fs=SR, output="sos"), np.abs(y))
def attack(e, te, pre=0.005, post=0.12):
    a, b = int((te - pre) * SR), int((te + post) * SR); s = e[a:b]; p = s.max()
    i10 = int(np.argmax(s >= 0.1 * p)); i90 = int(np.argmax(s >= 0.9 * p)); return i10 / SR * 1000, (i90 - i10) / SR * 1000, p

def score_synth(spec, st, S, hpf, passes):
    r = 2 ** (st / 12.0); res = {}; times = []
    for nm, s in S.items():
        x = hp(s["x"], hpf); y, t = lab(spec, st, x, passes); times.append((nm, t))
        if s["kind"] == "sus":
            lo = min(n[0] for n in s["notes"]); a, b = 1.4, min(s["notes"][0][2], 3.6) if nm != "strum_E" else 2.4
            w, o, ot = shares(y, [n[0] for n in s["notes"]], r, a, b)
            res[nm] = dict(wanted_pct=w, orig_pct=o, other_pct=ot, am_pct=am_pct(y, lo * r, 1.0, b + 0.2), hf_db=hf_db(y, a, b))
            if nm in ("sus_E2", "sus_A3", "sine220"): res[nm]["pitch_cents"] = peak_cents(y, lo * r, a, b)
            if nm in ("sus_E2", "sus_A3"):
                hi, ho = harm_levels(x, lo, a, b), harm_levels(y, lo * r, a, b); d = (ho - hi) - np.mean(ho - hi); res[nm]["harm_dev_db"] = float(np.std(d)); res[nm]["level_db"] = float(np.mean(ho - hi))
        elif s["kind"] == "pluck":
            ei, eo = env(x), env(y); L = []; R = []
            for te in s["events"]:
                ti, ri, pi = attack(ei, te); to, ro, po = attack(eo, te, pre=0.005, post=0.25); L.append(to - ti); R.append(ro / max(ri, 0.05))
            res[nm] = dict(onset_ms=float(np.mean(L)), onset_ms_max=float(np.max(L)), rise_ratio=float(np.mean(R)))
        elif s["kind"] == "burst":
            ei, eo = env(x, 4000), env(y, 4000); ti, _, _ = attack(ei, 0.5); to, _, _ = attack(eo, 0.5, post=0.2); res[nm] = dict(burst_ms=to - ti)
        elif s["kind"] == "alias":
            if st > 0:
                fa = SR - 13000 * r; fr, P = pspec(y, 0.5, 1.8); m = np.abs(fr - fa) < 150; _, P0 = pspec(x, 0.5, 1.8); res[nm] = dict(alias_db=10 * np.log10(P[m].sum() / (P0.sum() + 1e-30) + 1e-14))
    return res, dict(times)

def jams_notes(path):
    import json as J
    d = J.load(open(path)); out = []
    for a in d["annotations"]:
        if a["namespace"] == "note_midi":
            for o in a["data"]:
                out.append((o["time"], o["time"] + o["duration"], o["value"]))
    return out
def real_takes(n, gs):
    takes = sorted(glob.glob(os.path.join(gs, "mono", "*_comp_mix.wav")))
    step = max(1, len(takes) // n); return takes[::step][:n]
def score_real(spec, st, takes, gs, hpf, passes, seg=(4.0, 16.0)):
    r = 2 ** (st / 12.0); W, H = 8192, 4096; sh = []; tm = []
    for tk in takes:
        x, sr = sf.read(tk, dtype="float64"); x = x[int(seg[0] * sr):int(seg[1] * sr)]
        if x.ndim > 1: x = x.mean(1)
        notes = jams_notes(os.path.join(gs, "annotation", os.path.basename(tk).replace("_mix.wav", ".jams")))
        y, t = lab(spec, st, hp(x, hpf), passes); tm.append(t)
        for a in range(0, len(x) - W, H):
            t0, t1 = seg[0] + a / SR, seg[0] + (a + W) / SR
            act = [hz(m) for (s0, s1, m) in notes if s0 <= t0 + 0.05 and s1 >= t1 - 0.05]   # sounding through the whole frame
            if not act: continue
            w, o, ot = shares(y, act, r, a / SR, (a + W) / SR); sh.append((w, o, ot))
    sh = np.array(sh); return dict(frames=len(sh), wanted_pct=float(sh[:, 0].mean()), orig_pct=float(sh[:, 1].mean()), other_pct=float(sh[:, 2].mean())), tm

IDLE = {}
HDR = "%-46s %6s %6s %6s %6s %6s %6s %6s %6s %6s %6s %6s %6s %6s" % ("engine|shift|hpf", "cents", "pw_AM", "E_AM", "str_AM", "pw_wan", "E_wan", "hf_dB", "hrm_dv", "ons_ms", "ons_mx", "rise_x", "brst", "cost")
def row(key, r):
    g = lambda s, k: r.get(s, {}).get(k, float("nan"))
    cost = (r["cost"]["strum_E"]["ns_mean"] - r["cost"]["idle_ns"]) / 1000.0
    real = (" real wan %.1f oth %.1f" % (r["real"]["wanted_pct"], r["real"]["other_pct"])) if "real" in r else ""
    return "%-46s %6.1f %6.1f %6.1f %6.1f %6.1f %6.1f %6.1f %6.2f %6.1f %6.1f %6.2f %6.1f %5.2fus" % (key, g("sus_E2", "pitch_cents"), g("chord_pw", "am_pct"), g("chord_E", "am_pct"), g("strum_E", "am_pct"), g("chord_pw", "wanted_pct"), g("chord_E", "wanted_pct"),
        g("strum_E", "hf_db"), g("sus_E2", "harm_dev_db"), g("plucks", "onset_ms"), g("plucks", "onset_ms_max"), g("plucks", "rise_ratio"), g("burst", "burst_ms"), cost) + real
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--engines", required=True); ap.add_argument("--shifts", default="-2,-5"); ap.add_argument("--hpf", default="80")
    ap.add_argument("--real", type=int, default=0); ap.add_argument("--json"); ap.add_argument("--passes", type=int, default=3)
    a = ap.parse_args(); S = make_stimuli(); out = {}
    gs = os.path.expanduser("~/Documents/GitHub/openpocket/build/guitarset"); takes = real_takes(a.real, gs) if a.real else []
    print(HDR)
    for hpf in ([0, 80] if a.hpf == "both" else [float(a.hpf)]):
        for spec in a.engines.split(";"):
            for st in [float(s) for s in a.shifts.split(",")]:
                res, times = score_synth(spec, st, S, hpf, a.passes); key = f"{spec}|{st:+g}|hpf{int(hpf)}"
                res["cost"] = {k: dict(ns_mean=v["ns_mean"], ns_p99=v["ns_p99"], ns_max=v["ns_max"]) for k, v in times.items() if k in ("strum_E", "plucks")}
                res["state_bytes"] = times["strum_E"]["state_bytes"]
                res["cost"]["idle_ns"] = IDLE.setdefault(hpf, lab("idle", 0, hp(S["strum_E"]["x"], hpf), a.passes)[1]["ns_mean"])
                if takes: res["real"], _ = score_real(spec, st, takes, gs, hpf, a.passes)
                out[key] = res; print(row(key, res), flush=True)
    if a.json: json.dump(out, open(a.json, "w"), indent=1)
if __name__ == "__main__":
    main()
