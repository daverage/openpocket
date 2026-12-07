#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# WP7: analogue round trip of the pedal, the matched-filter method of docs/research/io-latency/STAGE1-LATENCY.md section 7: 40 Hann-windowed 1.5 kHz bursts of 96 samples at
# -6 dBFS, 250 ms apart, each at a random sub-block offset.
#   rtlat.py make  STIM.wav            writes STIM.wav (48 kHz, 2 ch: the same burst train on both) and STIM.json (burst start samples)
#   rtlat.py analyze STIM.json REC.wav [--ref]
#        without --ref   the delay of every burst in the recording (both input channels summed): pedal + interface + the rig's constant; the recording's start is not locked to the
#                        playback's, so only DIFFERENCES between two pedal images measured on the same rig mean anything (STAGE1 section 7)
#        with --ref      the rig as the loopback: NUX out 1 -> pedal in, pedal out -> NUX in 1, and NUX out 2 -> NUX in 2 by a short cable. The delay is the onset in input 1 minus the
#                        onset in input 2: the interface's own delay and the start offset both cancel, the figure is the pedal's (converters and digital) plus its cables
#   rtlat.py selftest                  makes a train, delays it by known amounts with noise (with and without a reference), and checks the analysis finds them to 0.02 ms
import sys, json
import numpy as np
SR = 48000
def burst():
    n = 96; t = np.arange(n); return (0.5 * np.hanning(n) * np.sin(2 * np.pi * 1500.0 * t / SR)).astype(np.float32)
def make(path_wav, seed=7, count=40, spacing=0.25):
    import wave
    rng = np.random.default_rng(seed); b = burst()
    n = int((count + 4) * spacing * SR); x = np.zeros(n, np.float32); starts = []
    for k in range(count):
        s = int((k + 2) * spacing * SR) + int(rng.integers(0, 256)); x[s:s + len(b)] += b; starts.append(s)
    st = np.stack([x, x], 1)
    with wave.open(path_wav, "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.clip(st, -1, 1) * 32767).astype("<i2").tobytes())
    json.dump({"sr": SR, "starts": starts, "len": len(b)}, open(path_wav.rsplit(".", 1)[0] + ".json", "w"))
def read(path):
    import soundfile as sf
    x, sr = sf.read(path, dtype="float32", always_2d=True); return x, sr
def onsets(rec, sr, starts, blen):
    y = rec.sum(axis=1) if rec.ndim > 1 else rec
    m = burst(); c = np.correlate(y, m, "full")[len(m) - 1:]               # c[i]: match of a burst beginning at i
    # the delay is unknown but fixed within a run: take the first burst's best lag in a wide window, then each burst in a narrow window around it
    s0 = starts[0]; w0 = c[s0:s0 + int(0.2 * sr)]; lag0 = int(np.argmax(np.abs(w0)))
    out = []
    for s in starts:
        a = s + lag0 - 200; seg = np.abs(c[a:a + 401]); i = int(np.argmax(seg)); p = a + i
        if 0 < i < len(seg) - 1:
            l, m0, r = seg[i - 1], seg[i], seg[i + 1]; d = 0.5 * (l - r) / (l - 2 * m0 + r) if (l - 2 * m0 + r) != 0 else 0.0
        else: d = 0.0
        out.append((p + d - s) / sr * 1000.0)
    return np.array(out)
def analyze(stim_json, rec_wav, ref=False):
    meta = json.load(open(stim_json)); rec, sr = read(rec_wav)
    if sr != meta["sr"]: sys.exit("recording is %d Hz, the stimulus %d" % (sr, meta["sr"]))
    if ref:
        if rec.shape[1] < 2: sys.exit("--ref needs two input channels")
        d = onsets(rec[:, 0], sr, meta["starts"], meta["len"]) - onsets(rec[:, 1], sr, meta["starts"], meta["len"])
    else:
        d = onsets(rec, sr, meta["starts"], meta["len"])
    print("n %d  mean %.3f ms  std %.3f  min %.3f  max %.3f" % (len(d), d.mean(), d.std(), d.min(), d.max()))
    return d
def selftest():
    import tempfile, os
    tmp = tempfile.mkdtemp(); p = os.path.join(tmp, "s.wav"); make(p)
    meta = json.load(open(os.path.join(tmp, "s.json"))); x, _ = read(p)
    for delay_ms in (3.0, 11.317, 54.84):
        n = int(delay_ms / 1000 * SR); frac = delay_ms / 1000 * SR - n
        y = np.zeros_like(x[:, 0]); y[n:] = x[:len(x) - n, 0]
        y = (1 - frac) * y + frac * np.concatenate([[0], y[:-1]])
        y = y + 0.002 * np.random.default_rng(1).standard_normal(len(y)).astype(np.float32)
        d = onsets(np.stack([y, y], 1), SR, meta["starts"], meta["len"])
        err = abs(d.mean() - delay_ms)
        print("  delay %.3f ms: found %.3f (std %.3f)" % (delay_ms, d.mean(), d.std()))
        if err > 0.02 or d.std() > 0.02: print("FAIL"); sys.exit(1)
        # with a reference: the rig adds 7.123 ms to both channels (interface and start offset), the pedal delay_ms to the first only
        rig = int(7.123e-3 * SR); z = np.zeros_like(x[:, 0]); z[rig:] = x[:len(x) - rig, 0]
        y2 = np.zeros_like(z); y2[rig + n:] = x[:len(x) - rig - n, 0]; y2 = (1 - frac) * y2 + frac * np.concatenate([[0], y2[:-1]])
        rec2 = np.stack([y2, z], 1) + 0.002 * np.random.default_rng(2).standard_normal((len(z), 2)).astype(np.float32)
        d2 = onsets(rec2[:, 0], SR, meta["starts"], meta["len"]) - onsets(rec2[:, 1], SR, meta["starts"], meta["len"])
        print("  with a reference: found %.3f (std %.3f)" % (d2.mean(), d2.std()))
        if abs(d2.mean() - delay_ms) > 0.02 or d2.std() > 0.02: print("FAIL"); sys.exit(1)
    print("rtlat selftest: ok")
if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["make"]: make(a[1])
    elif a[:1] == ["analyze"]: analyze(a[1], a[2], "--ref" in a)
    elif a[:1] == ["selftest"]: selftest()
    else: print(__doc__)
