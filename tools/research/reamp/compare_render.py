#!/usr/bin/env python3
"""Does the pedal sound like the engine? Renders a usb_reamp capture's dry channel through the host engine with the pedal's
preset and compares it with the wet channel, frame for frame (usb_reamp.mjs --> <prefix>_raw.wav and <prefix>_preset.txt).
   python3 tools/research/reamp/compare_render.py PREFIX
Reports the error against the wet signal, in dB, by band. Measured on a BlackBox (v101 + reamp): -66 dB, 0.0005 at most, which is
the 16-bit record stream's own quantisation."""
import subprocess, sys
from pathlib import Path

import numpy as np
import soundfile as sf

root = Path(__file__).resolve().parents[3]
prefix = sys.argv[1]
exe = root / "build" / "render_preset"
exe.parent.mkdir(exist_ok=True)
if not exe.exists() or exe.stat().st_mtime < (root / "engine" / "px_dsp.c").stat().st_mtime:
    subprocess.run(["cc", "-O2", f"-I{root/'engine'}", str(root / "tools/research/reamp/render_preset.c"), str(root / "engine/px_dsp.c"),
                    str(root / "firmware/px_math.c"), "-lm", "-fno-builtin", "-ffp-contract=off", "-DPX_SR=44100.0f", "-DPX_OVERSAMPLE=4",
                    "-o", str(exe)], check=True)
r, _ = sf.read(f"{prefix}_raw.wav", dtype="float32")
wet, dry = r[:, 0].astype(np.float64), r[:, 1]
dry.tofile(f"{prefix}_dry.f32")
subprocess.run([str(exe), f"{prefix}_preset.txt", f"{prefix}_dry.f32", f"{prefix}_ren.f32", "44100", "0.5"], check=True)
q = np.fromfile(f"{prefix}_ren.f32", dtype=np.float32).astype(np.float64)
m = np.abs(q); t = (m - 0.8) * 5
q = np.sign(q) * np.where(m > 0.8, 0.8 + 0.2 * t / (1 + t), m)          # the record stream's output soft knee
n = min(len(q), len(wet)); w, q = wet[:n], q[:n]
a = int(np.nonzero(np.abs(dry[:n]) > 1e-3)[0][0]); w, q = w[a:], q[a:]
e = w - q
print(f"error {np.sqrt(np.mean(e ** 2)):.6f} rms = {20 * np.log10(np.sqrt(np.mean(e ** 2)) / np.sqrt(np.mean(w ** 2))):.1f} dB re the wet signal; max {np.max(np.abs(e)):.5f}")
f = np.fft.rfftfreq(len(w), 1 / 44100)
W, E = np.abs(np.fft.rfft(w * np.hanning(len(w)))) ** 2, np.abs(np.fft.rfft(e * np.hanning(len(e)))) ** 2
for lo, hi in [(20, 200), (200, 1000), (1000, 4000), (4000, 10000), (10000, 22050)]:
    k = (f >= lo) & (f < hi)
    print(f"  {lo:5d}-{hi:5d} Hz: error {10 * np.log10(E[k].sum() / W[k].sum()):6.1f} dB re wet")
