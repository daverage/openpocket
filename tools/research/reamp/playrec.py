import argparse
from math import gcd

import numpy as np
import sounddevice as sd
import soundfile as sf


def first_dropout(reference, capture, rate, settle=0):
    """Find 100 ms of quiet return while the reference has sustained activity."""
    width = max(1, rate // 100)
    size = min(len(reference), len(capture)) // width * width
    dry_rms = np.sqrt(np.mean(reference[:size].reshape(-1, width) ** 2, axis=1))
    wet_rms = np.sqrt(np.mean(capture[:size].reshape(-1, width) ** 2, axis=1))
    # Allow for the interface's round-trip offset and transient-only passages.
    active = dry_rms > np.max(dry_rms, initial=0) * 0.003
    sustained = active[:-4] & active[2:-2] & active[4:]
    if settle and np.any(sustained):
        # The analog input may settle after the first attack. Apply this grace
        # to the DI-to-dry check only. Wet takes use the recorded dry reference.
        first = int(np.argmax(sustained))
        sustained[first:first + round(settle * rate / width)] = False
    quiet = wet_rms[2:-2] < max(10 ** (-85 / 20), np.max(wet_rms, initial=0) * 0.0005)
    run = 0
    for block, missing in enumerate(sustained & quiet, start=2):
        run = run + 1 if missing else 0
        if run == 10:
            return (block - 9) * width / rate
    return None


def main():
    parser = argparse.ArgumentParser(description="Play a DI through the NUX and record its first input.")
    parser.add_argument("source")
    parser.add_argument("destination", nargs="?")
    parser.add_argument("--rate", type=int, help="Resample playback to this rate")
    parser.add_argument("--check", action="store_true", help="Check the DI and NUX without playing audio")
    parser.add_argument("--validate-activity", action="store_true", help="Reject sustained dropouts")
    parser.add_argument("--reference", help="Use a dry capture as the activity reference instead of the DI")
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
        parser.exit(3, "The audio stream dropped samples.\n")
    capture = recording[:, 0]
    peak = float(np.max(np.abs(capture)))
    if not np.all(np.isfinite(capture)) or peak < 1e-5:
        parser.exit(3, "The NUX return on input 1 is silent or invalid.\n")
    if args.validate_activity:
        reference = output[:, 0]
        if args.reference:
            reference, ref_rate = sf.read(args.reference, dtype="float32")
            if ref_rate != rate or reference.shape != capture.shape:
                parser.exit(1, "The dry reference must match the capture format and duration.\n")
        dropout = first_dropout(reference, capture, rate, settle=0 if args.reference else 0.35)
        if dropout is not None:
            parser.exit(3, f"The NUX return lost the guitar near {dropout:.2f} s.\n")
    with open(args.destination, "xb") as dest:
        sf.write(dest, capture, rate, format="WAV", subtype="PCM_24")
    print(f"peak {20 * np.log10(peak):.1f} dBFS" + (" (clipped)" if peak >= 0.999 else ""))


if __name__ == "__main__":
    main()
