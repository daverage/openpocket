# SPDX-License-Identifier: GPL-3.0-or-later
"""Build and measure the stock and proposed Rangemaster at 48 kHz."""
import argparse
import ctypes as ct
import json
import math
import os
from pathlib import Path
import platform
import shlex
import subprocess
import tempfile
import wave

import numpy as np
from scipy import signal

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
RATES = (48000, 44100)
FREQ = np.array([50, 80, 100, 150, 200, 300, 440, 600, 1000, 2000, 4000, 8000, 12000])
RM_FREQ = np.array([80, 100, 200, 440, 1000, 2000, 4000, 8000, 12000])
RM_SETTINGS = (25, 50, 75, 100)
GAIN_SETTINGS = (50, 75, 100)
REL_INPUT = np.arange(-36, 1, 6)
FULL_SCALE = 0.5
MAX_REFERENCE_PEAK = FULL_SCALE * 10 ** (-13.93 / 20)
CLEAN_PEAK = 0.0003
TARGET_EQ = np.array([-30.10, -21.69, -18.12, -12.11, -8.39, -4.06, -1.25,
                      0.00, -0.01, -3.86, -11.16, -21.81, -29.70])
TARGET_ABSOLUTE_GAIN = TARGET_EQ + 22.69
TARGET_RM_LEVEL = np.array([-10.45, 0, 4.89, 6.95])
TARGET_GAIN = np.array([0, 4.36, 5.88])
TARGET_GAIN_POINTS = np.array([[4.62, 21.45, 22.66],
                               [9.03, 25.81, 27.02],
                               [10.58, 27.32, 28.54]])
TARGET_RM_EQ = np.array([
    [-21.87, -18.29, -8.56, -1.38, 0, -3.42, -9.60, -18.48, -25.44],
    [-21.68, -18.11, -8.38, -1.24, 0, -3.85, -11.15, -21.80, -29.69],
    [-21.87, -18.27, -8.54, -1.37, 0, -3.50, -9.93, -19.27, -26.51],
    [-22.00, -18.40, -8.65, -1.45, 0, -3.23, -8.82, -16.03, -21.18],
])
TARGET_FUNDAMENTAL = np.array([
    [-28.44, -22.43, -16.48, -10.48, -5.00, -4.09, -4.00],
    [-24.08, -18.08, -12.13, -6.13, -4.26, -4.12, -4.08],
    [-22.57, -16.61, -10.62, -5.02, -4.03, -3.94, -3.91],
])
TARGET_THD = np.array([
    [.02, .01, .02, .02, 5.79, 17.14, 18.66],
    [.02, .01, .02, .16, 16.04, 18.53, 18.92],
    [.01, .01, .02, 5.00, 17.08, 18.67, 18.94],
])
TARGET_LOUD_THD = np.array([[.21, 18.66, 11.09], [1.15, 18.92, 11.22], [12.06, 18.94, 11.20]])


class Knobs(ct.Structure):
    _fields_ = [(name, ct.c_float) for name in ("volume", "pickup", "body", "gain")]

    def __init__(self, volume=50, pickup=0, body=0, gain=50):
        super().__init__(volume, pickup, body, gain)


class SolverStats(ct.Structure):
    _fields_ = [(name, ct.c_uint64) for name in ("solves", "iterations", "cap_hits", "max_iterations")]

    def summary(self):
        return dict(solves=self.solves, mean_iterations=self.iterations / self.solves,
                    max_iterations=self.max_iterations, cap_hits=self.cap_hits)


def db(amplitude):
    return 20 * np.log10(np.maximum(np.abs(amplitude), 1e-15))


def make_libraries(work, cc):
    # Only the stats build counts Newton iterations. The timing build uses the
    # exact source from engine/px_pedals.h, also used by the stock firmware.
    header_path = ROOT / "engine" / "px_pedals.h"
    start = "    for (int it = 0; it < 30; it++) {"
    step = "        last = dj; if (dj < 1e-3f) break;"
    finish = "    if (last > 1e-3f) pxp_bjt(r, vbe"
    source = header_path.read_text()
    for anchor in (start, step, finish):
        if source.count(anchor) != 1:
            raise RuntimeError(f"Newton instrumentation needs updating at {anchor}")
    source = source.replace(start, "    unsigned count = 0;\n" + start + "\n        ++count;")
    source = source.replace(finish, "    rm_note_iterations(count, count == 30 && !(last < 1e-3f));\n" + finish)
    (work / header_path.name).write_text(source)
    shared = ["-dynamiclib"] if platform.system() == "Darwin" else ["-shared", "-fPIC"]
    flags = ["-std=c11", "-O2", "-fno-builtin", "-ffp-contract=off", "-Wall", "-Wextra", "-Werror"]
    libraries = []
    for instrument in (False, True):
        output = work / ("iterations.so" if instrument else "timing.so")
        include = ["-DRM_COUNT_NEWTON", "-I", str(work)] if instrument else []
        subprocess.run([*cc, *flags, *shared, *include, "-I", str(ROOT / "engine"),
                        str(HERE / "bench.c"), "-o", str(output), "-lm"], check=True)
        lib = ct.CDLL(str(output))
        vector = np.ctypeslib.ndpointer(np.float32, ndim=1, flags="C_CONTIGUOUS")
        lib.rm_render.argtypes = [ct.c_int, ct.c_float, Knobs, vector, vector,
                                  ct.c_int, ct.c_int, ct.POINTER(SolverStats)]
        lib.rm_edit.argtypes = [ct.c_float, vector, vector, ct.c_int, ct.c_int]
        lib.rm_benchmark.argtypes = [ct.c_int, ct.c_float, Knobs, vector, vector, ct.c_int,
                                     ct.c_int, ct.POINTER(ct.c_double), ct.POINTER(ct.c_double)]
        lib.rm_render.restype = lib.rm_edit.restype = lib.rm_benchmark.restype = None
        libraries.append(lib)
    return libraries


def render(lib, model, sr, knobs, x, skip=0):
    x = np.ascontiguousarray(x, dtype=np.float32)
    y = np.empty_like(x)
    stats = SolverStats()
    lib.rm_render(model, sr, knobs, x, y, len(x), skip, ct.byref(stats))
    if not np.isfinite(y).all():
        raise RuntimeError(f"Non-finite output at {sr} Hz in model {model}")
    return y, stats


def sine(sr, f, peak, seconds):
    return peak * np.sin(2 * np.pi * f * np.arange(round(seconds * sr)) / sr)


def measure_tone(lib, model, sr, freq, peak, knobs):
    if freq % 2 or freq <= 0:
        raise ValueError("Use positive even integer tone frequencies for the half-second FFT")
    warm = round(sr * .5)
    x = sine(sr, freq, peak, 1)
    y, _ = render(lib, model, sr, knobs, x, warm)
    spec = 2 * np.abs(np.fft.rfft(y[warm:])) / len(y[warm:])
    bins = np.arange(1, 6) * freq // 2
    h = spec[bins[bins < len(spec)]]
    return dict(gain=float(db(h[0] / peak)), fundamental=float(db(h[0] / FULL_SCALE)),
                thd=100 * np.linalg.norm(h[1:]) / h[0], peak=float(db(np.max(np.abs(y[warm:])) / FULL_SCALE)))


def sweep(lib, model, sr, knobs):
    # Log chirp and inverse-spectrum estimate. Use stepped tones at the exact
    # target points for error calculations so each datum is independently settled.
    t = np.arange(4 * sr) / sr
    x = CLEAN_PEAK * signal.chirp(t, 35, t[-1], 16500, method="logarithmic")
    x *= signal.windows.tukey(len(x), .015)
    x = np.r_[np.zeros(sr // 4), x, np.zeros(sr // 4)]
    y, _ = render(lib, model, sr, knobs, x)
    bins = np.fft.rfftfreq(len(x), 1 / sr)
    active = (bins >= 40) & (bins <= 14000)
    ratio = np.fft.rfft(y)[active] / np.fft.rfft(x)[active]
    sample_f = np.geomspace(50, 12000, 280)
    gain = np.interp(sample_f, bins[active], db(ratio))
    return dict(frequency=sample_f, gain=gain)


def frequency_response(lib, model, sr, knobs, frequencies):
    return np.array([measure_tone(lib, model, sr, f, CLEAN_PEAK, knobs)["gain"] for f in frequencies])


def rms(values):
    return float(np.sqrt(np.mean(np.asarray(values) ** 2)))


def knees(rows):
    # Same sparse-grid interpolation for physical and host curves. The clean
    # intercept is the least-squares unit-slope line over the first three levels.
    out = []
    for row in rows:
        compression = REL_INPUT + np.mean(row[:3] - REL_INPUT[:3]) - row
        above = np.flatnonzero(compression >= 1)
        if len(above) and above[0] > 0:
            i = above[0]
            out.append(float(np.interp(1, compression[i - 1:i + 1], REL_INPUT[i - 1:i + 1])))
        else:
            out.append(None)
    return out


def alias_residual(lib, model, frequency, peak, gain):
    sr = RATES[0]
    x = sine(sr, frequency, peak, 2)
    y, _ = render(lib, model, sr, Knobs(gain=gain), x)
    power = np.abs(np.fft.rfft(y[-sr:])) ** 2
    fundamental = power[frequency]
    power[::frequency] = 0
    return float(10 * np.log10(np.sum(power) / fundamental))


def guitar_loops(lib):
    # The simulator plays these dry files at 0.15 engine units per WAV unit.
    sr = RATES[0]
    result = {}
    for path in sorted((ROOT / "assets/loops").glob("*.wav")):
        with wave.open(str(path)) as wav:
            assert wav.getnchannels() == 1 and wav.getsampwidth() == 2
            source_sr = wav.getframerate()
            x = np.frombuffer(wav.readframes(wav.getnframes()), dtype="<i2") * (.15 / 32768)
        factor = math.gcd(sr, source_sr)
        x = signal.resample_poly(x, sr // factor, source_sr // factor)
        item = {}
        for model, name in enumerate(("stock", "candidate")):
            y, _ = render(lib, model, sr, Knobs(), np.r_[np.zeros(sr // 4), x])
            item[name] = dict(rms_gain=float(db(rms(y[-len(x):]) / rms(x))),
                              peak=float(db(np.max(np.abs(y)) / FULL_SCALE)))
        result[path.stem] = item
    return result


def performance(libs):
    timing, counted = libs
    cases = [
        ("48k clean", 48000, 440, CLEAN_PEAK, Knobs()),
        ("48k strongest capture", 48000, 440, MAX_REFERENCE_PEAK, Knobs()),
        ("48k full scale, GAIN/VOLUME 100", 48000, 440, FULL_SCALE, Knobs(volume=100, gain=100)),
        ("44.1k full scale, GAIN/VOLUME 100", 44100, 440, FULL_SCALE, Knobs(volume=100, gain=100)),
        ("48k full scale, 1.5 kHz, GAIN/VOLUME 100", 48000, 1500, FULL_SCALE, Knobs(volume=100, gain=100)),
        ("48k full scale, 5 kHz, GAIN/VOLUME 100", 48000, 5000, FULL_SCALE, Knobs(volume=100, gain=100)),
    ]
    result = {}
    for label, sr, freq, peak, knobs in cases:
        inp = np.ascontiguousarray(sine(sr, freq, peak, 1), dtype=np.float32)
        item = []
        for model in (0, 1):
            out, stats = render(counted, model, sr, knobs, inp, sr // 2)
            plain, _ = render(timing, model, sr, knobs, inp)
            if not np.array_equal(out, plain):
                raise RuntimeError("Iteration instrumentation changed the circuit output")
            trials = []
            for _ in range(7):
                ns, cycles = ct.c_double(), ct.c_double()
                timing.rm_benchmark(model, sr, knobs, inp, out, len(inp), 16, ct.byref(ns), ct.byref(cycles))
                trials.append((ns.value, cycles.value))
            ns, cycles = np.median(trials, axis=0)
            item.append(dict(ns_per_sample=ns, cycles_per_sample=cycles or None, **stats.summary()))
        result[label] = item
    return result


def stress(libs):
    timing, counted = libs
    chirps, edits = [], []
    worst = [0.0, 0.0]
    for sr in RATES:
        t = np.arange(3 * sr) / sr
        x = FULL_SCALE * signal.chirp(t, 40, t[-1], 19000, method="logarithmic")
        x *= signal.windows.tukey(len(x), .02)
        for pickup in (0, 50, 100):
            for body in (0, 50, 100):
                for model in (0, 1):
                    y, stats = render(counted, model, sr, Knobs(100, pickup, body, 100), x)
                    peak = np.max(np.abs(y))
                    worst[model] = max(worst[model], peak)
                    chirps.append(dict(model=("stock", "candidate")[model], sample_rate=sr,
                                       pickup=pickup, body=body, peak_dbfs=float(db(peak / FULL_SCALE)),
                                       **stats.summary()))
        tone = np.ascontiguousarray(sine(sr, 193, .13, .8), dtype=np.float32)
        y = np.empty_like(tone)
        interval = sr // 80
        timing.rm_edit(sr, tone, y, len(tone), interval)
        if not np.isfinite(y).all():
            raise RuntimeError("Non-finite live edit output")
        steps = np.abs(y[interval::interval] - y[interval - 1:-1:interval])
        edits.append(dict(edit_boundary_step=float(steps.max()), sample_rate=sr))
    return dict(worst_peak_dbfs=db(np.array(worst) / FULL_SCALE), chirps=chirps, rapid_edits=edits)


def evaluate(libs):
    lib, _ = libs
    output = dict(reference=dict(frequency=FREQ, eq=TARGET_EQ, absolute_gain=TARGET_ABSOLUTE_GAIN,
                                rm_frequency=RM_FREQ, rm_eq=TARGET_RM_EQ, rm_level=TARGET_RM_LEVEL,
                                gain=TARGET_GAIN, clean_gain_points=TARGET_GAIN_POINTS,
                                relative_input=REL_INPUT, fundamental=TARGET_FUNDAMENTAL, thd=TARGET_THD,
                                loud_thd=TARGET_LOUD_THD, knees=knees(TARGET_FUNDAMENTAL)))
    for model, name in enumerate(("stock", "candidate")):
        sr = RATES[0]
        eq_raw = frequency_response(lib, model, sr, Knobs(), FREQ)
        eq = eq_raw - eq_raw[7]
        rm = np.array([frequency_response(lib, model, sr, Knobs(volume=v), RM_FREQ) for v in RM_SETTINGS])
        rm_level = rm[:, 4] - rm[1, 4]
        rm_eq = rm - rm[:, [4]]
        gain_abs = np.array([frequency_response(lib, model, sr, Knobs(gain=g), (100, 440, 1000))
                             for g in GAIN_SETTINGS])
        curves = [[measure_tone(lib, model, sr, 440, MAX_REFERENCE_PEAK * 10 ** (level / 20),
                                Knobs(gain=g)) for level in REL_INPUT] for g in GAIN_SETTINGS]
        fundamental = np.array([[point["fundamental"] for point in row] for row in curves])
        offset = TARGET_FUNDAMENTAL[0, 0] - fundamental[0, 0]
        thd = np.array([[point["thd"] for point in row] for row in curves])
        loud_thd = [[measure_tone(lib, model, sr, f, MAX_REFERENCE_PEAK, Knobs(gain=g))["thd"]
                     for f in (100, 440, 1000)] for g in GAIN_SETTINGS]
        gain_rel = gain_abs - gain_abs[[0], :]
        gain_points_rel = TARGET_GAIN_POINTS - TARGET_GAIN_POINTS[[0], :]
        aliases = [[alias_residual(lib, model, f, a, g) for f in (1507, 5039)]
                   for a, g in ((.01, 50), (MAX_REFERENCE_PEAK, 50), (FULL_SCALE, 100))]
        compatibility = frequency_response(lib, model, RATES[1], Knobs(), FREQ)
        response = sweep(lib, model, sr, Knobs())
        response["eq"] = response.pop("gain") - eq_raw[7]
        output[name] = dict(eq=eq, absolute_engine_gain=eq_raw, sweep=response,
                            eq_rms_db=rms((eq - TARGET_EQ)[1:-1]), rm_eq=rm_eq, rm_level=rm_level,
                            rm_eq_rms_db=np.sqrt(np.mean((rm_eq - TARGET_RM_EQ) ** 2, axis=1)),
                            rm_level_max_error_db=float(np.max(np.abs(rm_level - TARGET_RM_LEVEL))),
                            clean_gain_points=gain_abs, gain_rel=gain_rel,
                            gain_max_error_db=float(np.max(np.abs(gain_rel - TARGET_GAIN[:, None]))),
                            gain_points_max_error_db=float(np.max(np.abs(gain_rel - gain_points_rel))),
                            engine_fundamental=fundamental, capture_offset_db=offset,
                            fundamental=fundamental + offset, thd=thd, loud_thd=loud_thd, knees=knees(fundamental),
                            aliases=aliases, eq_44100=compatibility - compatibility[7])
    output["voicing"] = [
        dict(pickup=p, body=b, gain=frequency_response(lib, 1, RATES[0], Knobs(pickup=p, body=b), FREQ))
        for p, b in ((0, 0), (50, 0), (100, 0), (0, 50), (0, 100))
    ]
    output["perf"] = performance(libs)
    output["stress"] = stress(libs)
    output["loops"] = guitar_loops(lib)
    return output


def plot(output, folder):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    ref, stock, candidate = (output[k] for k in ("reference", "stock", "candidate"))
    model_colors = ("#202b3c", "#7d8796", "#1b69b6")
    plt.rcParams.update({"font.size": 9, "axes.spines.top": False, "axes.spines.right": False,
                         "axes.grid": True, "grid.color": "#dce2e8", "axes.axisbelow": True,
                         "axes.labelcolor": "#253143", "text.color": "#253143"})
    gains_db = [f"Gain {gain}" for gain in GAIN_SETTINGS]
    freq_ticks = [50, 100, 200, 440, 1000, 2000, 4000, 8000, 12000]
    freq_labels = ["50", "100", "200", "440", "1k", "2k", "4k", "8k", "12k"]

    fig, ax = plt.subplots(2, 2, figsize=(11, 7.5), layout="constrained")
    ax[0, 0].semilogx(FREQ, ref["eq"], "o", color=model_colors[0], ms=4, label="Physical measurements")
    for data, label, color in [(stock, "Stock", model_colors[1]), (candidate, "Candidate", model_colors[2])]:
        ax[0, 0].semilogx(data["sweep"]["frequency"], data["sweep"]["eq"], color=color, label=label)
    ax[0, 0].set(title="Nominal EQ", ylabel="Relative to 600 Hz (dB)", xlim=(48, 12500),
                 xticks=freq_ticks, xticklabels=freq_labels, xlabel="Frequency (Hz)")
    ax[0, 0].legend(frameon=False)
    rm_colors = ["#1b69b6", "#202b3c", "#007f73", "#bc5c1d"]
    for i, (setting, color) in enumerate(zip(RM_SETTINGS, rm_colors)):
        ax[0, 1].semilogx(RM_FREQ, candidate["rm_eq"][i], "-", color=color, label=f"Volume {setting}")
        ax[0, 1].semilogx(RM_FREQ, ref["rm_eq"][i], "o", color=color, ms=3)
    ax[0, 1].set(title="Volume-dependent EQ · measured points and candidate", xticks=freq_ticks[1:],
                 xticklabels=freq_labels[1:], xlabel="Frequency (Hz)", ylabel="Relative to 1 kHz (dB)")
    ax[0, 1].legend(frameon=False, fontsize=8)
    ax[1, 0].plot(RM_SETTINGS, ref["rm_level"], "o", color=model_colors[0], label="Physical measurements")
    ax[1, 0].plot(RM_SETTINGS, stock["rm_level"], "--", color=model_colors[1], label="Stock")
    ax[1, 0].plot(RM_SETTINGS, candidate["rm_level"], "-", color=model_colors[2], label="Candidate")
    ax[1, 0].set(title="Volume taper at 1 kHz", xticks=RM_SETTINGS, xlabel="Volume", ylabel="Relative to Volume 50 (dB)")
    ax[1, 0].legend(frameon=False)
    ax[1, 1].plot(GAIN_SETTINGS, ref["gain"], "o", color=model_colors[0], label="Physical measurements")
    ax[1, 1].plot(GAIN_SETTINGS, candidate["gain_rel"][:, 2], "-", color=model_colors[2], label="Candidate")
    ax[1, 1].set(title="Independent gain at 1 kHz", xticks=GAIN_SETTINGS, xlabel="Gain",
                 ylabel="Relative to Gain 50 (dB)")
    ax[1, 1].legend(frameon=False)
    fig.savefig(folder / "rangemaster-eq.png", dpi=155)
    plt.close(fig)

    fig, ax = plt.subplots(2, 2, figsize=(11, 7.5), layout="constrained")
    colors = ["#1b69b6", "#007f73", "#bc5c1d"]
    for i, (color, name) in enumerate(zip(colors, gains_db)):
        for panel, key in ((ax[0, 0], "fundamental"), (ax[0, 1], "thd"), (ax[1, 0], "loud_thd")):
            x = [100, 440, 1000] if key == "loud_thd" else REL_INPUT
            panel.plot(x, ref[key][i], "o", color=color, ms=5)
            panel.plot(x, candidate[key][i], "-", color=color, label=name)
    for panel, key in ((ax[0, 0], "fundamental"), (ax[0, 1], "thd"), (ax[1, 0], "loud_thd")):
        x = [100, 440, 1000] if key == "loud_thd" else REL_INPUT
        panel.plot(x, stock[key][0], "--", color=model_colors[1], label="Stock")
        panel.legend(frameon=False, fontsize=8)
    ax[0, 0].set(title="440 Hz compression · points are physical measurements",
                 ylabel="Fundamental, capture-aligned (dBFS)", xlabel="Relative input (dB)", xticks=REL_INPUT)
    ax[0, 1].set(title="440 Hz cleanup and distortion", ylabel="THD, H2–H5 (%)",
                 xlabel="Relative input (dB)", xticks=REL_INPUT, yscale="log")
    ax[1, 0].set(title="Distortion at the strongest reference input", ylabel="THD, H2–H5 (%)",
                 xlabel="Frequency (Hz)", xscale="log", xticks=[100, 440, 1000], xticklabels=["100", "440", "1k"])
    for item, color in zip(output["voicing"], ("#1b69b6", "#7d8796", "#202b3c", "#007f73", "#bc5c1d")):
        ax[1, 1].semilogx(FREQ, item["gain"], color=color,
                         label=f"Pickup {item['pickup']} · Body {item['body']}")
    ax[1, 1].set(title="Candidate pickup and body range", ylabel="Engine gain (dB)",
                 xlabel="Frequency (Hz)", xticks=freq_ticks, xticklabels=freq_labels)
    ax[1, 1].legend(frameon=False, fontsize=8)
    fig.savefig(folder / "rangemaster-nonlinear.png", dpi=155)
    plt.close(fig)


def json_default(obj):
    if isinstance(obj, np.ndarray):
        return obj.tolist()
    if isinstance(obj, np.generic):
        return obj.item()
    raise TypeError(type(obj))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Directory for plots and JSON data")
    options = parser.parse_args()
    options.output.mkdir(parents=True, exist_ok=True)
    compiler = shlex.split(os.environ.get("CC", "cc"))
    with tempfile.TemporaryDirectory(prefix="rangemaster-") as work:
        results = evaluate(make_libraries(Path(work), compiler))
    results["host"] = dict(platform=platform.platform(),
                           compiler=subprocess.check_output([*compiler, "--version"], text=True).splitlines()[0])
    with (options.output / "rangemaster-results.json").open("w") as stream:
        json.dump(results, stream, indent=2, default=json_default, allow_nan=False)
        stream.write("\n")
    plot(results, options.output)
    print(f"Wrote Rangemaster comparison to {options.output}")


if __name__ == "__main__":
    main()
