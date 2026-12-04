#!/usr/bin/env python3
"""Independent host model of a peak-region phase-vocoder pitch shifter (Laroche-Dolson style).

Written from the published method, not from any firmware. Purpose: price framing choices
(rate, frame, hop, region handling, fractional-bin placement) against the OpenPocket v96 chord fixture
metric and an onset test. Host numpy only; nothing is flashed.

Run: python3 -I research-private/tools/pv_host_model.py
"""
import json, sys
import numpy as np
from scipy.signal import resample_poly

FS = 44100
CH = [82.41, 123.47, 164.81, 207.65]
SHIFTS = [-12, -5, 4, 7, 12]


def shifter(x, ratio, fs, n, hop, place="int", accumulate=True, peak_floor_db=-60.0, min_bin=1,
            reset_onsets=False):
    """Phase-locked peak-region shift. place: 'int' rounds the destination bin, 'frac' also applies
    the sub-bin remainder with a linear (2-tap) split between neighbouring bins."""
    win = np.hanning(n + 1)[:-1]
    nb = n // 2 + 1
    pad = np.concatenate([np.zeros(n), x, np.zeros(2 * n)])
    out = np.zeros(len(pad) + n)
    norm = np.zeros(len(pad) + n)
    prev_ph = np.zeros(nb)           # analysis phase of previous frame (per bin)
    prev_syn = np.zeros(nb)          # synthesis phase of previous frame (per bin)
    prev_peaks = np.array([], int)
    prev_energy = 0.0
    omega_hop = 2 * np.pi * hop / n
    for s in range(0, len(pad) - n, hop):
        fr = pad[s:s + n] * win
        X = np.fft.rfft(fr)
        mag = np.abs(X)
        ph = np.angle(X)
        # peaks: dominate two neighbours each side
        pk = []
        thr = max(mag.max() * 10 ** (peak_floor_db / 20), 1e-9)
        for k in range(max(min_bin, 2), nb - 2):
            m = mag[k]
            if m > thr and m >= mag[k - 1] and m >= mag[k + 1] and m > mag[k - 2] and m > mag[k + 2]:
                pk.append(k)
        pk = np.array(pk, int)
        energy = float(np.sum(mag ** 2))
        if reset_onsets and prev_energy > 0 and energy > 4 * prev_energy:
            prev_peaks = np.array([], int)       # drop phase memory on a strong energy jump
        Y = np.zeros(nb, complex)
        syn = np.zeros(nb)
        if len(pk):
            bounds = np.concatenate([[0], (pk[:-1] + pk[1:]) // 2 + 1, [nb]])
            for i, k in enumerate(pk):
                # true frequency (in bins) from the inter-frame phase step at the peak bin
                d = ph[k] - prev_ph[k] - omega_hop * k
                d = (d + np.pi) % (2 * np.pi) - np.pi
                kt = k + d / omega_hop
                kd = kt * ratio
                kdi = int(round(kd))
                # phase of destination peak: continue a matched previous peak's synthesis phase
                if len(prev_peaks) and np.min(np.abs(prev_peaks - k)) <= 2:
                    j = prev_peaks[np.argmin(np.abs(prev_peaks - k))]
                    new_ph = prev_syn[j] + hop * 2 * np.pi * kd / n
                else:
                    new_ph = ph[k]
                rot = np.exp(1j * (new_ph - ph[k]))
                lo, hi = bounds[i], bounds[i + 1]
                shift = kdi - k
                for b in range(lo, hi):
                    t = b + shift
                    if t < 1 or t >= nb - 1:
                        continue
                    v = X[b] * rot
                    if place == "frac":
                        r = kd - kdi
                        # distribute remainder across two bins (cheap fractional placement)
                        if r >= 0:
                            tgts = [(t, 1 - r), (t + 1, r)]
                        else:
                            tgts = [(t - 1, -r), (t, 1 + r)]
                        for tt, g in tgts:
                            if 1 <= tt < nb - 1:
                                if accumulate: Y[tt] += g * v
                                else: Y[tt] = g * v
                    else:
                        if accumulate: Y[t] += v
                        else: Y[t] = v
                syn[kdi if 0 <= kdi < nb else k] = new_ph
        prev_peaks = pk.copy()
        prev_syn = np.zeros(nb)
        for k in pk:
            kdi = int(round(k * ratio))
            if 0 <= kdi < nb:
                prev_syn[k] = syn[kdi]
        prev_ph = ph
        prev_energy = energy
        y = np.fft.irfft(Y, n) * win
        out[s:s + n] += y
        norm[s:s + n] += win * win
    norm[norm < 1e-6] = 1.0
    out = out / norm
    return out[n:n + len(x)]


def run_cfg(x, ratio, cfg):
    """Apply one configuration; returns output aligned to the input (algorithmic delay left in)."""
    rate = cfg["rate"]
    if rate != FS:
        dec = FS // rate
        xd = resample_poly(x, 1, dec)
    else:
        dec, xd = 1, x
    y = shifter(xd, ratio, rate, cfg["n"], cfg["hop"], cfg.get("place", "int"), cfg.get("acc", True),
                reset_onsets=cfg.get("onset", False))
    if dec != 1:
        y = resample_poly(y, dec, 1)
    return y[:len(x)]


def chord_signal(n=FS):
    t = np.arange(n) / FS
    s = np.zeros(n)
    for c, f in enumerate(CH):
        for h in range(1, 7):
            s += 0.05 / h * np.sin(2 * np.pi * f * h * t + h + c)
    return s


def chord_score(y, st, start=13230, ln=16384):
    ratio = 2 ** (st / 12)
    seg = y[start:start + ln] * np.hanning(ln)
    hz = np.arange(30, 5000, 2.0)
    t = np.arange(ln) / FS
    pw = np.array([abs(np.sum(seg * np.exp(-2j * np.pi * h * t))) ** 2 for h in hz])
    tg = np.array([f * h * ratio for f in CH for h in range(1, 7)])
    near = np.any(np.abs(hz[:, None] / tg[None, :] - 1) < 0.015, axis=1)
    return 100 * pw[near].sum() / pw.sum()


def onset_ms(cfg, st=-5):
    """Pick onset: 2 s of silence-then-chord with a 3 ms attack. Time from the input's 50 % point to the
    wet envelope's first 50 % crossing (algorithmic onset delay), plus pre-echo before the input onset."""
    ratio = 2 ** (st / 12)
    n = FS * 2
    x = np.zeros(n)
    t0 = FS // 2
    c = chord_signal(n)
    att = np.minimum(1, np.arange(n - t0) / (0.003 * FS))
    x[t0:] = c[:n - t0] * att
    y = run_cfg(x, ratio, cfg)
    w = int(0.002 * FS)
    env = np.sqrt(np.convolve(y * y, np.ones(w) / w, mode="same"))
    steady = env[int(1.3 * FS):int(1.6 * FS)].mean()
    idx = np.where(env > 0.5 * steady)[0]
    first = idx[0] if len(idx) else n
    pre = env[:t0 - int(0.002 * FS)].max() / steady
    return 1000 * (first - t0) / FS, 20 * np.log10(pre + 1e-12)


CONFIGS = {
    "A 44.1k N1024 H256 int sum   (v75-like)":     dict(rate=44100, n=1024, hop=256),
    "B 44.1k N2048 H512 int sum":                  dict(rate=44100, n=2048, hop=512),
    "C 22.05k N1024 H512 int sum  (half-rate, 2x ovl)": dict(rate=22050, n=1024, hop=512),
    "D 22.05k N1024 H256 int sum  (half-rate, 4x ovl)": dict(rate=22050, n=1024, hop=256),
    "E 22.05k N1024 H512 frac sum":                dict(rate=22050, n=1024, hop=512, place="frac"),
    "F 22.05k N1024 H256 frac sum + onset reset":  dict(rate=22050, n=1024, hop=256, place="frac", onset=True),
    "G 22.05k N512  H128 frac sum (short frame)":  dict(rate=22050, n=512, hop=128, place="frac"),
}

if __name__ == "__main__":
    x = chord_signal()
    res = {}
    print("chord score (% energy on shifted partials, perfect ~84; v96 bank 56-68; v104 delay 26-53)")
    print("%-52s %s   onset-ms  pre-echo-dB  span-ms" % ("config", " ".join("%5s" % s for s in SHIFTS)))
    for name, cfg in CONFIGS.items():
        sc = [chord_score(run_cfg(x, 2 ** (st / 12), cfg), st) for st in SHIFTS]
        om, pre = onset_ms(cfg)
        span = 1000 * cfg["n"] / cfg["rate"]
        res[name] = dict(cfg=cfg, chord=dict(zip(map(str, SHIFTS), sc)), onset_ms=om, pre_echo_db=pre, span_ms=span)
        print("%-52s %s   %7.1f  %9.1f  %6.1f" % (name, " ".join("%5.0f" % v for v in sc), om, pre, span))
    json.dump(res, open(sys.argv[1] if len(sys.argv) > 1 else "research-private/pv-host-model.json", "w"), indent=1)
