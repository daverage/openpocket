# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare the Rangemaster calibration variants against a converged circuit."""
import argparse
import ctypes as ct
import json
import os
from pathlib import Path
import platform
import shlex
import subprocess
import sys
import tempfile
import wave

import numpy as np
from scipy import signal

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import compare as prior

ROOT = prior.ROOT
MODELS = ("stock", "eq_only", "constrained", "reduced", "experimental")
RATES = (44100, 48000)
SCALES = (.163, .0207, .0126, .0126, .0116)
PEAK = prior.MAX_REFERENCE_PEAK
FULL = prior.FULL_SCALE
NOMINAL = (50, 0, 0, 50)
VOLUME = prior.RM_SETTINGS
GAIN = prior.GAIN_SETTINGS


class Diagnostics(ct.Structure):
    _fields_ = [("counts", ct.c_uint64 * 55), ("caps", ct.c_uint64), ("failures", ct.c_uint64),
                ("reverse_too_far", ct.c_uint64), ("residual_max", ct.c_double),
                ("residual_squared", ct.c_double), ("emf_peak", ct.c_double),
                ("vbe_seed_error", ct.c_double), ("vbc_seed_error", ct.c_double)]

    def summary(self):
        counts = np.ctypeslib.as_array(self.counts).copy()
        n = int(counts.sum())
        finite = np.isfinite(self.residual_max)
        return dict(evaluations=n, histogram={int(i): int(counts[i]) for i in np.flatnonzero(counts)},
                    mean_updates=np.dot(counts, np.arange(len(counts))) / n if n else 0,
                    max_updates=int(np.flatnonzero(counts)[-1]) if n else 0,
                    cap_hits=int(self.caps), residual_failures=int(self.failures),
                    max_residual_v=self.residual_max if finite else None,
                    rms_residual_v=np.sqrt(self.residual_squared / n) if n and np.isfinite(self.residual_squared) else None,
                    exact_exp_overflow=not finite, virtual_emf_peak_v=self.emf_peak,
                    reverse_seed_error_over_3v=int(self.reverse_too_far),
                    max_vbe_seed_error_v=self.vbe_seed_error, max_vbc_seed_error_v=self.vbc_seed_error)


class Bench:
    def __init__(self, work, cc):
        source = (ROOT / "engine/px_pedals.h").read_text()
        loop = "    for (int it = 0; it < 30; it++) {"
        end = "    *pvbe = vbe; *pvbc = vbc; *pib = ib; *pic = ic;"
        if source.count(loop) != 1 or source.count(end) != 1:
            raise RuntimeError("Stock Newton source changed. Update the diagnostic hooks.")
        source = source.replace(loop, "    unsigned count = 0;\n" + loop + "\n        ++count;")
        source = source.replace(end, "    rm_note_legacy(ab, rbb, rbc, ac, rcb, rcc, vbe, vbc, "
                                "*pvbe, *pvbc, count, count == 30 && !(last < 1e-3f));\n" + end)
        (work / "px_pedals.h").write_text(source)
        flags = ["-std=c11", "-O2", "-fno-builtin", "-ffp-contract=off", "-Wall", "-Wextra", "-Werror"]
        dynamic = ["-dynamiclib"] if platform.system() == "Darwin" else ["-shared", "-fPIC"]
        vec32 = np.ctypeslib.ndpointer(np.float32, ndim=1, flags="C_CONTIGUOUS")
        vec64 = np.ctypeslib.ndpointer(np.float64, ndim=1, flags="C_CONTIGUOUS")
        base = [vec64, ct.c_int, ct.c_double, ct.c_double, vec64, vec32, vec32, ct.c_int]
        self.libs = []
        for diag in (False, True):
            output = work / ("diagnostics.so" if diag else "runtime.so")
            include = ["-DRM_STUDY_DIAGNOSTICS", "-I", str(work)] if diag else []
            subprocess.run([*cc, *flags, *include, *dynamic, "-I", str(ROOT / "engine"),
                            "-I", str(HERE.parent), str(HERE / "stability_bench.c"), "-o", str(output), "-lm"],
                           check=True)
            lib = ct.CDLL(str(output))
            lib.rm_study_run.argtypes = lib.rm_ref_run.argtypes = [*base, ct.c_int, ct.POINTER(Diagnostics)]
            lib.rm_study_benchmark.argtypes = [*base, ct.c_int, vec64]
            lib.rm_default_parts.argtypes = [ct.c_int, vec64]
            lib.rm_study_run.restype = lib.rm_ref_run.restype = None
            lib.rm_study_benchmark.restype = lib.rm_default_parts.restype = None
            self.libs.append(lib)
        self.parts = []
        for m in range(len(MODELS)):
            parts = np.empty(15, dtype=np.float64)
            self.libs[0].rm_default_parts(m, parts)
            self.parts.append(parts)

    def render(self, model, sr, knobs, x, *, offline=False, diag=False, skip=0, parts=None, scale=None):
        x = np.ascontiguousarray(x, dtype=np.float32)
        y = np.empty_like(x)
        p = self.parts[model] if parts is None else parts
        scale = SCALES[model] if scale is None else scale
        lib = self.libs[1 if diag else 0]
        run = lib.rm_ref_run if offline else lib.rm_study_run
        stats = Diagnostics()
        run(p, model, scale, sr, np.array(knobs, dtype=np.float64), x, y, len(x), skip, ct.byref(stats))
        if not np.isfinite(y).all():
            raise RuntimeError(f"Nonfinite output in {MODELS[model]} at {sr} Hz")
        if offline and stats.failures:
            raise RuntimeError(f"Unresolved offline reference at {sr} Hz, residual {stats.residual_max:g} V")
        return y, stats

    def timing(self, model, sr, knobs, x):
        x = np.ascontiguousarray(x, dtype=np.float32)
        y = np.empty_like(x)
        args = (self.parts[model], model, SCALES[model], sr, np.array(knobs, dtype=np.float64), x, y, len(x))
        trials = np.zeros((5, 2))
        for row in trials:
            self.libs[0].rm_study_benchmark(*args, max(4, sr * 12 // len(x)), row)
        return dict(median_ns_per_sample=float(np.median(trials[:, 0])),
                    median_cycles_per_sample=float(np.median(trials[:, 1])) or None,
                    max_trial_cycles_per_sample=float(trials[:, 1].max()) or None)


def db(value):
    return prior.db(value)


def rms(x):
    return np.sqrt(np.mean(np.square(np.asarray(x, dtype=np.float64))))


def dbfs(x):
    return float(db(np.max(np.abs(x)) / FULL))


def amplitude_spectrum(x):
    return 2 * np.abs(np.fft.rfft(x)) / len(x)


def test_tone(bench, model, sr, f, peak, knobs=NOMINAL, offline=False):
    x = prior.sine(sr, f, peak, 1.25)
    y, _ = bench.render(model, sr, knobs, x, offline=offline, skip=int(sr * .75))
    spec = amplitude_spectrum(y[-sr // 2:])
    bins = (f // 2) * np.arange(1, 6)
    h = spec[bins[bins < len(spec)]]
    return dict(h1_dbfs=float(db(h[0] / FULL)), gain_db=float(db(h[0] / peak)),
                harmonic_dbc=db(h[1:] / h[0]), thd_pct=float(100 * np.linalg.norm(h[1:]) / h[0]))


def tonal(bench, model, sr):
    collect = lambda frequencies, knobs: np.array([
        test_tone(bench, model, sr, int(f), prior.CLEAN_PEAK, knobs)["gain_db"] for f in frequencies
    ])
    nominal = collect(prior.FREQ, NOMINAL)
    eq = nominal - nominal[7]
    rm = np.array([collect(prior.RM_FREQ, (v, 0, 0, 50)) for v in VOLUME])
    rm_eq = rm - rm[:, [4]]
    volume_db = rm[:, 4] - rm[1, 4]
    gains = np.array([collect([100, 440, 1000], (50, 0, 0, g)) for g in GAIN])
    drive = gains - gains[[0], :]
    return dict(freq_hz=prior.FREQ, absolute_gain_db=nominal, relative_eq_db=eq,
                eq_rms_db=float(rms((eq - prior.TARGET_EQ)[1:-1])),
                rm_eq_db=rm_eq, rm_eq_rms_db=np.sqrt(np.mean((rm_eq - prior.TARGET_RM_EQ)**2, axis=1)),
                volume_relative_db=volume_db,
                volume_max_error_db=float(np.max(np.abs(volume_db - prior.TARGET_RM_LEVEL))),
                gain_relative_db=drive, gain_max_error_db=float(np.max(np.abs(drive - prior.TARGET_GAIN[:, None]))),
                measured_gain_points_max_error_db=float(np.max(np.abs(drive - (
                    prior.TARGET_GAIN_POINTS - prior.TARGET_GAIN_POINTS[[0], :])))))


def amplitude_curves(bench, model, sr, offline=False):
    curves = [[test_tone(bench, model, sr, 440, PEAK * 10**(lev / 20), (50, 0, 0, g), offline)
               for lev in prior.REL_INPUT] for g in GAIN]
    loud = [[test_tone(bench, model, sr, f, PEAK, (50, 0, 0, g), offline)
             for f in (100, 440, 1000)] for g in GAIN]
    fundamental = np.array([[v["h1_dbfs"] for v in row] for row in curves])
    offset = prior.TARGET_FUNDAMENTAL[0, 0] - fundamental[0, 0]
    return dict(tones_440=curves, loud_tones=loud, offset_to_capture_db=float(offset),
                aligned_h1_dbfs=fundamental + offset, knee_db=prior.knees(fundamental))


def nonharmonic(x, frequency):
    power = np.abs(np.fft.rfft(x)) ** 2
    fundamental = power[frequency]
    power[::frequency] = 0
    return float(10 * np.log10(max(1e-30, power.sum() / max(fundamental, 1e-30))))


def render_comparison(bench, model, sr, x, knobs=NOMINAL, skip=0):
    y, stats = bench.render(model, sr, knobs, x, diag=True, skip=skip)
    plain, _ = bench.render(model, sr, knobs, x)
    if not np.array_equal(plain, y):
        raise RuntimeError("Instrumentation changed the output")
    reference, offline = bench.render(model, sr, knobs, x, offline=True, skip=skip)
    delta = y[skip:] - reference[skip:]
    return y, reference, dict(solver=stats.summary(), reference_solver=offline.summary(),
                              difference_db=float(db(rms(delta) / max(rms(reference[skip:]), 1e-15))),
                              peak_dbfs=dbfs(y))


def aliasing(bench, sr, model, high_rate):
    rows = []
    for f in (1507, 5039):
        for name, peak, gain in (("quiet", .01, 50), ("reference", PEAK, 50), ("full_scale", FULL, 100)):
            controls = (50, 0, 0, gain)
            x = prior.sine(sr, f, peak, 2)
            y, ref, diagnostics = render_comparison(bench, model, sr, x, controls, sr)
            cache_key = (2 if model == 3 else model, f, name)
            if cache_key not in high_rate:
                factor = 8
                hi_sr = sr * factor
                x_hi = prior.sine(hi_sr, f, peak, 2.125)
                hi, d = bench.render(model, hi_sr, controls, x_hi, offline=True, skip=hi_sr)
                down = signal.resample_poly(hi, 1, factor, window=("kaiser", 12))
                high_rate[cache_key] = (nonharmonic(down[sr:2 * sr], f), d.residual_max)
            high, high_residual = high_rate[cache_key]
            rows.append(dict(tone_hz=f, input=name, runtime_off_harmonic_db=nonharmonic(y[sr:], f),
                             converged_same_rate_db=nonharmonic(ref[sr:], f),
                             converged_8x_db=high, worst_8x_residual_v=high_residual, **diagnostics))
    return rows


def stress(bench, sr, model):
    t = np.arange(sr * 2) / sr
    chirp = FULL * signal.chirp(t, 35, t[-1], .44 * sr, method="logarithmic")
    chirp *= signal.windows.tukey(len(t), .04)
    rng = np.random.default_rng(654)
    white = rng.uniform(-FULL, FULL, sr)
    square = FULL * np.where(np.sin(2 * np.pi * 463 * t[:sr]) >= 0, 1, -1)
    xp = np.zeros(sr)
    xp[np.arange(sr // 8, sr, sr // 12)] = np.resize([FULL, -FULL], len(np.arange(sr // 8, sr, sr // 12)))
    rows = []
    for p in (0, 25, 50, 75, 100):
        for b in (0, 25, 50, 75, 100):
            for gain in (50, 100) if p in (0, 50, 100) and b in (0, 50, 100) else (100,):
                for name, x in (("chirp", chirp), ("white", white), ("square", square), ("impulse", xp)):
                    if name != "chirp" and (p not in (0, 50, 100) or b not in (0, 50, 100)):
                        continue
                    y, stat = bench.render(model, sr, (100, p, b, gain), x, diag=True)
                    rows.append(dict(signal=name, pickup=p, body=b, gain=gain, peak_dbfs=dbfs(y),
                                     **stat.summary()))
    totals = dict(evaluations=sum(r["evaluations"] for r in rows), cap_hits=sum(r["cap_hits"] for r in rows),
                  residual_failures=sum(r["residual_failures"] for r in rows),
                  max_updates=max(r["max_updates"] for r in rows),
                  exact_exp_overflow=any(r["exact_exp_overflow"] for r in rows),
                  worst_peak_dbfs=max(r["peak_dbfs"] for r in rows))
    totals["worst_residual_v"] = None if totals["exact_exp_overflow"] else max(r["max_residual_v"] for r in rows)
    return dict(summary=totals, cases=rows)


def speed(bench, sr, model):
    specs = [(440, prior.CLEAN_PEAK, 50, "clean"), (440, PEAK, 50, "reference"),
             (440, FULL, 100, "full_scale"), (1507, FULL, 100, "full_scale"),
             (5039, FULL, 100, "full_scale"), (10000, FULL, 100, "full_scale")]
    results = []
    for f, peak, gain, label in specs:
        knobs = ((100 if label == "full_scale" else 50), 0, 0, gain)
        x = prior.sine(sr, f, peak, .5)
        _, stat = bench.render(model, sr, knobs, x, diag=True, skip=sr // 4)
        results.append(dict(name=label, frequency_hz=f, solver=stat.summary(),
                            **bench.timing(model, sr, knobs, x)))
    x = np.resize(np.array([FULL, -FULL]), sr // 2)
    _, stat = bench.render(model, sr, (100, 100, 100, 100), x, diag=True, skip=sr // 4)
    results.append(dict(name="alternating_full_scale", frequency_hz=sr / 2, solver=stat.summary(),
                        **bench.timing(model, sr, (100, 100, 100, 100), x)))
    return results


def read_loop(path, sr):
    with wave.open(str(path)) as wav:
        frames = wav.readframes(wav.getnframes())
        assert wav.getnchannels() == 1 and wav.getsampwidth() == 2
        wav_rate = wav.getframerate()
    x = np.frombuffer(frames, dtype="<i2") * (.15 / 32768)
    gcd = np.gcd(sr, wav_rate)
    return signal.resample_poly(x, sr // gcd, wav_rate // gcd)


def loops(bench, sr, model):
    out = {}
    for path in sorted((ROOT / "assets/loops").glob("*.wav")):
        x = read_loop(path, sr)
        warm = sr // 4
        y, ref, diag = render_comparison(bench, model, sr, np.r_[np.zeros(warm), x], skip=warm)
        out[path.stem] = dict(rms_change_db=float(db(rms(y[-len(x):]) / rms(x))), **diag)
    return out


def factors(bench, sr):
    original = bench.parts[4]
    variations = {"original": original}
    for name, changes in {
        "stock_sensitivity": [(7, 2)],
        "stock_emitter_cap": [(10, 47)],
        "stock_collector_load": [(11, 10000)],
        "stock_collector_dc": [(12, 7.1)],
        "all_four_stock": [(7, 2), (10, 47), (11, 10000), (12, 0)],
    }.items():
        p = original.copy()
        for i, v in changes:
            p[i] = v
        variations[name] = p
    rows = {}
    for f, peak, gain in [(440, PEAK, 50), (440, FULL, 100), (1507, FULL, 100)]:
        x = prior.sine(sr, f, peak, 1)
        rows[f"{f} Hz at peak {peak:.4f}, GAIN {gain}"] = {
            label: bench.render(5, sr, (50, 0, 0, gain), x, diag=True,
                                parts=p, scale=SCALES[4], skip=sr // 2)[1].summary()
            for label, p in variations.items()
        }
    return rows


def alias_tradeoff(bench, sr):
    parts = bench.parts[2].copy()
    # Tight nominal linear-EQ fits with extra input attenuation and a gentler
    # output load. They hold the transistor and sensitivity fixed at C.
    trials = {
        "400 Hz pre-pole": [.8, 38.387, 12700, 400, 21000, 151.84, .39475, 400],
        "650 Hz pre-pole": [.8, 59.778, 12700, 286.02, 21000, 286.08, .35690, 650],
        "1000 Hz pre-pole": [.8, 74.212, 12700, 321.65, 21000, 321.62, .60130, 1000],
    }
    result = {}
    for label, values in trials.items():
        parts[:7] = values[:7]
        parts[14] = values[7]
        input_curves = []
        for gain in GAIN:
            row = []
            for level in prior.REL_INPUT:
                source = prior.sine(sr, 440, PEAK * 10**(level / 20), 1)
                y, _ = bench.render(2, sr, (50, 0, 0, gain), source, parts=parts)
                row.append(db(amplitude_spectrum(y[-sr // 2:])[220] / FULL))
            input_curves.append(row)
        alias = []
        for hz in (1507, 5039):
            source = prior.sine(sr, hz, PEAK, 2)
            y, _ = bench.render(2, sr, NOMINAL, source, parts=parts)
            alias.append(nonharmonic(y[-sr:], hz))
        result[label] = dict(parts=parts.copy(), knee_db=prior.knees(np.array(input_curves)),
                             reference_off_harmonic_db=alias)
    # Offline only. This establishes what changing the numerical sample rate
    # buys before considering runtime interpolation and decimation costs.
    oversampling = {}
    hz = 5039
    for factor in (1, 2, 4, 8, 16):
        probe_sr = sr * factor
        x = prior.sine(probe_sr, hz, PEAK, 2.125)
        y, stats = bench.render(2, probe_sr, NOMINAL, x, offline=True)
        window = signal.resample_poly(y, 1, factor, window=("kaiser", 12))[sr:2 * sr] if factor > 1 else y[sr:2 * sr]
        oversampling[factor] = dict(off_harmonic_db=nonharmonic(window, hz), max_residual_v=stats.residual_max)
    return dict(input_pole_trials=result, converged_offline_oversampling=oversampling)


def evaluate(bench):
    rates = {}
    for sr in RATES:
        high_rate = {}
        rows = {}
        for m, model in enumerate(MODELS):
            print(f"{sr} Hz: {model}", flush=True)
            rows[model] = dict(tonal=tonal(bench, m, sr), nonlinear=amplitude_curves(bench, m, sr),
                               aliasing=aliasing(bench, sr, m, high_rate), stress=stress(bench, sr, m),
                               performance=speed(bench, sr, m), guitar_loops=loops(bench, sr, m))
        rates[str(sr)] = dict(models=rows, failure_attribution=factors(bench, sr), alias_tradeoff=alias_tradeoff(bench, sr),
                              experimental_converged_nonlinear=amplitude_curves(bench, 4, sr, offline=True))
    return dict(rates=rates, parts={name: p for name, p in zip(MODELS, bench.parts)}, scales=SCALES,
                targets=dict(freq_hz=prior.FREQ, nominal_eq_db=prior.TARGET_EQ, volume_eq=prior.TARGET_RM_EQ,
                             volumes=VOLUME, volume_db=prior.TARGET_RM_LEVEL, gain=GAIN, gain_db=prior.TARGET_GAIN,
                             relative_input_db=prior.REL_INPUT, fundamental_dbfs=prior.TARGET_FUNDAMENTAL,
                             thd_pct=prior.TARGET_THD, loud_thd_pct=prior.TARGET_LOUD_THD,
                             knee_db=prior.knees(prior.TARGET_FUNDAMENTAL)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Directory for the figures and JSON results")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    cc = shlex.split(os.environ.get("CC", "cc"))
    with tempfile.TemporaryDirectory(prefix="rm-stability-") as tmp:
        results = evaluate(Bench(Path(tmp), cc))
    results["host"] = dict(platform=platform.platform(),
                           compiler=subprocess.check_output([*cc, "--version"], text=True).splitlines()[0])
    with (args.output / "results.json").open("w") as handle:
        json.dump(results, handle, indent=2, default=prior.json_default, allow_nan=False)
        handle.write("\n")
    from plots import plot
    plot(results, args.output)


if __name__ == "__main__":
    main()
