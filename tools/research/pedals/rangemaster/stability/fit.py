# SPDX-License-Identifier: GPL-3.0-or-later
"""Re-run the bounded circuit calibration search and print proposed parts."""
import argparse
import json
from pathlib import Path
import tempfile

import numpy as np
from scipy.optimize import differential_evolution, least_squares

from measure import Bench, FULL, GAIN, PEAK, db, nonharmonic, prior, rms

SR = 48000
STAGE = [7, 8, 10, 11, 12]
STAGE_BOUNDS = [(2, 8), (0, 520), (.08, 47), (9000, 24500), (3.9, 7.35)]
EQ_BOUNDS = [(0.8, 7.5), (5, 75), (5000, 12000), (35, 390), (1800, 22000), (180, 1500), (0, .97)]


def linear_eq(parts, frequency, sr):
    L, C, Rs, hp, lp, shelf, mix, _, Re, R3, C3, RV, collector, supply, pre_lp = parts
    w = 2j * sr * np.tan(np.pi * np.asarray(frequency) / sr)
    pole = lambda hz: 2 * sr * np.tan(np.pi * hz / sr)
    rbb = 470000 * 68000 / 538000
    gm = (supply - collector) / (RV * .02585)
    emitter = Re + 1 / (1 / (R3 - Re) + w * C3 * 1e-6)
    base = 100 / gm + 101 * emitter
    zi = 1 / (1 / base + 1 / rbb)
    pickup = Rs + w * L + 1 / (w * C * 1e-9)
    dc_k = 1 - np.exp(-2 * np.pi * 16 / sr)
    dc = 1 - dc_k / (1 - (1 - dc_k) * np.exp(-2j * np.pi * np.asarray(frequency) / sr))
    response = dc * zi / (pickup + zi) / (1 + 1.01 * gm * emitter)
    response *= w / (pole(hp) + w) / (1 + w / pole(lp))
    response *= 1 - mix + mix / (1 + w / pole(shelf))
    if pre_lp:
        response /= 1 + w / pole(pre_lp)
    magnitude = db(response)
    return magnitude - magnitude[7]


def fit_voicing(parts, template):
    parts = parts.copy()
    lo, hi = np.array(EQ_BOUNDS).T

    def residual(knobs):
        parts[:7] = knobs
        err = linear_eq(parts, prior.FREQ, SR) - prior.TARGET_EQ
        return np.r_[err * np.r_[.45, np.ones(11), .4], (knobs[2] - 7400) / 12000,
                     (knobs[0] - 3.4) / 9, knobs[6] * .12]

    result = least_squares(residual, np.clip(template[:7], lo, hi), bounds=(lo, hi), max_nfev=28)
    residual(result.x)
    return parts


class Merit:
    def __init__(self, bench):
        self.bench = bench
        self.amplitudes = PEAK * 10 ** (prior.REL_INPUT / 20)
        self.input = {}
        for f, peak in [(440, p) for p in self.amplitudes] + [(100, PEAK), (1000, PEAK),
                            (1490, PEAK), (5030, FULL), (440, FULL)]:
            self.input[f, peak] = np.ascontiguousarray(prior.sine(SR, f, peak, .2), dtype=np.float32)

    def tone(self, p, f, peak, g, diagnostic=False):
        x = self.input[f, peak]
        y, stats = self.bench.render(2, SR, (50, 0, 0, g), x, parts=p, diag=diagnostic, skip=len(x) // 2)
        y = y[-len(x) // 2:]
        h = 2 * np.abs(np.fft.rfft(y)) / len(y)
        harmonic = (f // 10) * np.arange(1, 6)
        h1 = h[harmonic[0]]
        thd = 100 * np.linalg.norm(h[harmonic[1:][harmonic[1:] < len(h)]]) / h1
        return db(h1), thd, y, stats

    def __call__(self, p):
        measured = prior.TARGET_FUNDAMENTAL
        thd_target = prior.TARGET_THD
        freq_thd = prior.TARGET_LOUD_THD[:, [0, 2]]
        eq = linear_eq(p, prior.FREQ, SR) - prior.TARGET_EQ
        eq_rms = rms(eq[1:-1])
        if eq_rms > 1.6:
            return 8 + eq_rms
        curves = np.array([[self.tone(p, 440, amp, g)[:2] for amp in self.amplitudes] for g in GAIN])
        h1, thd = curves[:, :, 0], curves[:, :, 1]
        h1 = h1 + measured[0, 0] - h1[0, 0]
        low_high = np.array([[self.tone(p, f, PEAK, g)[1] for f in (100, 1000)] for g in GAIN])
        knees = [k if k is not None else 1 for k in prior.knees(h1)]
        knee_error = np.abs(np.asarray(knees) - prior.knees(measured))
        loss = (rms(1.4 * (h1 - measured))**2
                + rms(.6 * (np.log1p(thd / .35) - np.log1p(thd_target / .35)))**2
                + rms(.10 * (thd - thd_target))**2
                + rms(np.array([.16, .205]) * (low_high - freq_thd))**2
                + .22 * rms(knee_error)**2 + 3 * rms(np.maximum(0, knee_error - 1))**2)
        loss += .60 * rms(eq * np.r_[.4, np.ones(11), .4])**2 + 12 * max(0, eq_rms - .4)**2
        loss += .019 * max(0, p[7] - 3.5)**2
        for f, peak, g in [(440, FULL, 100), (1490, PEAK, 50), (5030, FULL, 100)]:
            _, _, y, diagnostic = self.tone(p, f, peak, g, diagnostic=True)
            stats = diagnostic.summary()
            # All tones finish on coherent bins for this 0.1 s measurement.
            off = nonharmonic(y, f // 10)
            if stats["exact_exp_overflow"]:
                return 1000
            loss += (.00035 * max(0, off + 36)**2 + .025 * (stats["mean_updates"] - 1)**2
                     + .025 * max(0, stats["max_updates"] - 3)**2
                     + 5 * max(0, stats["max_residual_v"] - .0005)
                     + 3 * (stats["cap_hits"] + stats["residual_failures"]) / stats["evaluations"])
        return loss


def optimize(bench, iterations, input_lowpass):
    template = bench.parts[2].copy()
    template[14] = input_lowpass
    merit = Merit(bench)

    def stage_one(values):
        parts = template.copy()
        parts[STAGE] = values
        return merit(fit_voicing(parts, template))

    stage1 = differential_evolution(stage_one, STAGE_BOUNDS, maxiter=iterations, popsize=7,
                                     x0=template[STAGE], polish=False, seed=82)
    stage = template.copy()
    stage[STAGE] = stage1.x
    stage = fit_voicing(stage, template)
    if merit(template) < merit(stage):
        stage = template.copy()
    lo, hi = np.array([*EQ_BOUNDS, *STAGE_BOUNDS]).T
    indices = [*range(7), *STAGE]
    start = (stage[indices] - lo) / (hi - lo)
    rng = np.random.default_rng(133)
    population = np.r_[start[None, :], np.clip(start + rng.normal(0, .06, (35, len(start))), 0, 1)]

    def unpack(x):
        p = stage.copy()
        p[indices] = lo + x * (hi - lo)
        return p

    stage2 = differential_evolution(lambda x: merit(unpack(x)), [(0, 1)] * len(start), init=population,
                                     maxiter=iterations, seed=142, polish=False)
    return unpack(stage2.x), stage2.fun


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iterations", type=int, default=24, help="Generations per fitting pass")
    parser.add_argument("--input-lowpass-hz", type=float, default=0, help="Optional fixed input-loading pole")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="rm-fit-") as work:
        candidate, merit = optimize(Bench(Path(work), ["cc"]), args.iterations, args.input_lowpass_hz)
    print(json.dumps(dict(parts=candidate.tolist(), objective=merit), indent=2))


if __name__ == "__main__":
    main()
