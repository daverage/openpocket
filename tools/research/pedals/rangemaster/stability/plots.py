# SPDX-License-Identifier: GPL-3.0-or-later
"""Plot numerical calibration outputs for review."""
import numpy as np
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

NAMES = {
    "stock": "A · Stock", "eq_only": "B · EQ only", "constrained": "C · Constrained",
    "reduced": "D · Reduced", "experimental": "First fit",
}
COLOR = {"stock": "#687887", "eq_only": "#6e50a2", "constrained": "#1769af",
         "reduced": "#008271", "experimental": "#b34a24"}
STYLE = {"stock": "--", "eq_only": ":", "constrained": "-", "reduced": "-.", "experimental": "--"}


def line(ax, x, y, name, label=True):
    ax.plot(x, y, color=COLOR[name], linestyle=STYLE[name], linewidth=1.6, label=NAMES[name] if label else None)


def plot(data, output):
    plt.rcParams.update({"font.size": 9, "axes.spines.right": False, "axes.spines.top": False,
                         "axes.grid": True, "axes.axisbelow": True, "grid.color": "#d8dfe5",
                         "axes.labelcolor": "#263748", "text.color": "#263748"})
    target = data["targets"]
    f, relative = target["freq_hz"], target["relative_input_db"]
    fig, axes = plt.subplots(3, 2, figsize=(11.5, 10.5), layout="constrained")
    for col, (sr, rate) in enumerate(data["rates"].items()):
        eq, comp, thd = axes[:, col]
        eq.plot(f, target["nominal_eq_db"], "o", ms=4, color="#17242c", label="Physical")
        comp.plot(relative, target["fundamental_dbfs"][0], "o", ms=4, color="#17242c")
        thd.plot(relative, target["thd_pct"][0], "o", ms=4, color="#17242c")
        for name, row in rate["models"].items():
            nonlinear = rate["experimental_converged_nonlinear"] if name == "experimental" else row["nonlinear"]
            line(eq, f, row["tonal"]["relative_eq_db"], name)
            line(comp, relative, nonlinear["aligned_h1_dbfs"][0], name, False)
            line(thd, relative, [t["thd_pct"] for t in nonlinear["tones_440"][0]], name, False)
        eq.set(xscale="log", title=f"{int(sr) / 1000:g} kHz · Nominal EQ", xlabel="Frequency (Hz)",
               ylabel="Relative to 600 Hz (dB)", xticks=[50, 100, 200, 440, 1000, 2000, 4000, 8000, 12000],
               xticklabels=["50", "100", "200", "440", "1k", "2k", "4k", "8k", "12k"])
        comp.set(title="440 Hz compression · Gain 50", xlabel="Relative input (dB)",
                 ylabel="Capture-aligned fundamental (dBFS)", xticks=relative)
        thd.set(title="440 Hz cleanup · Gain 50", xlabel="Relative input (dB)",
                ylabel="THD H2–H5 (%)", yscale="log", xticks=relative)
    axes[0, 0].legend(frameon=False, ncol=2)
    fig.savefig(output / "voicing-and-distortion.png", dpi=145)
    plt.close(fig)

    fig, axes = plt.subplots(2, 2, figsize=(11.5, 7.8), layout="constrained")
    for col, (sr, rate) in enumerate(data["rates"].items()):
        speed, residual = axes[:, col]
        names = ["Clean", "Reference", "440 Hz", "1.5 kHz", "5 kHz", "10 kHz", "Nyquist"]
        indices = np.arange(len(names))
        for i, (model, row) in enumerate(rate["models"].items()):
            points = row["performance"]
            x = indices + (i - 2) * .145
            cycles = [p["median_cycles_per_sample"] for p in points]
            cpu = cycles if cycles[0] else [p["median_ns_per_sample"] for p in points]
            speed.bar(x, cpu, width=.135, color=COLOR[model], label=NAMES[model])
            error = [p["solver"]["max_residual_v"] for p in points]
            residual.semilogy(indices, [v if v is not None else np.nan for v in error], "o",
                              linestyle=STYLE[model], color=COLOR[model], ms=4)
            overflow = [j for j, p in enumerate(points) if p["solver"]["exact_exp_overflow"]]
            if overflow:
                residual.semilogy(overflow, np.repeat(1000, len(overflow)), "^", color=COLOR[model])
        speed.set(title=f"{int(sr) / 1000:g} kHz · Host cost", xticks=indices, xticklabels=names,
                  ylabel="CPU cycles per sample" if cycles[0] else "Thread ns per sample")
        residual.axhline(.001, color="#8b8b8b", linewidth=1, alpha=.8)
        residual.set(title="Maximum junction-equation residual", xticks=indices, xticklabels=names,
                     ylabel="Residual (V)", ylim=(1e-8, 2400))
    axes[0, 0].legend(frameon=False, ncol=2, fontsize=8)
    fig.savefig(output / "cost-and-residual.png", dpi=145)
    plt.close(fig)

    fig, axes = plt.subplots(2, 2, figsize=(11.5, 7.8), layout="constrained")
    for col, (sr, rate) in enumerate(data["rates"].items()):
        ax, residual = axes[:, col]
        xs = [100, 440, 1000]
        ax.plot(xs, target["loud_thd_pct"][2], "o", color="#17242c", label="Physical")
        for name, row in rate["models"].items():
            nonlinear = rate["experimental_converged_nonlinear"] if name == "experimental" else row["nonlinear"]
            line(ax, xs, [t["thd_pct"] for t in nonlinear["loud_tones"][2]], name)
        ax.set(title=f"{int(sr) / 1000:g} kHz · Loudest reference tone · Gain 100", xscale="log",
               xticks=xs, xticklabels=["100", "440", "1k"], xlabel="Frequency (Hz)", ylabel="THD H2–H5 (%)")
        labels = ["1.5k quiet", "1.5k ref.", "1.5k full", "5k quiet", "5k ref.", "5k full"]
        for name, row in rate["models"].items():
            a = row["aliasing"]
            line(residual, np.arange(6), [r["runtime_off_harmonic_db"] for r in a], name, False)
        candidate = rate["models"]["constrained"]["aliasing"]
        residual.plot(np.arange(6), [r["converged_same_rate_db"] for r in candidate],
                      "o", color=COLOR["constrained"], mfc="none", label="C converged at same rate")
        residual.plot(np.arange(6), [r["converged_8x_db"] for r in candidate],
                      "^", color=COLOR["constrained"], mfc="none", label="C converged at 8×")
        residual.set(title="Off-harmonic residual", xticks=np.arange(6), xticklabels=labels,
                     ylabel="Relative to fundamental (dB)")
        residual.legend(frameon=False, fontsize=8)
    axes[0, 0].legend(frameon=False, fontsize=8)
    fig.savefig(output / "frequency-distortion-and-aliasing.png", dpi=145)
    plt.close(fig)
