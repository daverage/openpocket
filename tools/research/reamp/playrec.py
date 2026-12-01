import argparse
from math import gcd

import numpy as np
import sounddevice as sd
import soundfile as sf


def main():
    parser = argparse.ArgumentParser(description="Play a DI through the NUX and record its first input.")
    parser.add_argument("source")
    parser.add_argument("destination", nargs="?")
    parser.add_argument("--rate", type=int, help="Resample playback to this rate")
    parser.add_argument("--check", action="store_true", help="Check the DI and NUX without playing audio")
    args = parser.parse_args()
    if not args.check and not args.destination:
        parser.error("a destination WAV is required for recording")

    audio, source_rate = sf.read(args.source, dtype="float32", always_2d=True)
    rate = args.rate or source_rate
    device = next((
        i for i, info in enumerate(sd.query_devices())
        if "NUX" in info["name"].upper()
        and info["max_input_channels"] >= 2
        and info["max_output_channels"] >= 2
    ), None)
    if device is None:
        parser.exit(1, "The NUX interface is not available to CoreAudio/PortAudio.\n")
    sd.check_input_settings(device=device, channels=2, dtype="float32", samplerate=rate)
    sd.check_output_settings(device=device, channels=2, dtype="float32", samplerate=rate)

    signal = audio[:, 0]
    if not len(signal) or not np.any(signal) or not np.all(np.isfinite(signal)):
        parser.exit(1, "The DI's first channel is empty, silent, or invalid.\n")
    if rate != source_rate:
        from scipy.signal import resample_poly

        divisor = gcd(rate, source_rate)
        signal = resample_poly(signal, rate // divisor, source_rate // divisor)
    if args.check:
        return

    lead = int(0.3 * rate)
    output = np.zeros((lead + len(signal) + int(1.5 * rate), 2), np.float32)
    output[lead:lead + len(signal), 0] = signal
    recording = sd.playrec(output, rate, device=(device, device), channels=2, dtype="float32")
    if sd.wait():
        parser.exit(1, "The audio stream dropped samples.\n")
    capture = recording[:, 0]
    peak = float(np.max(np.abs(capture)))
    if not np.all(np.isfinite(capture)) or peak < 1e-5:
        parser.exit(1, "The NUX return on input 1 is silent or invalid.\n")
    with open(args.destination, "xb") as dest:
        sf.write(dest, capture, rate, format="WAV", subtype="PCM_24")
    print(f"peak {20 * np.log10(peak):.1f} dBFS" + (" (clipped)" if peak >= 0.999 else ""))


if __name__ == "__main__":
    main()
