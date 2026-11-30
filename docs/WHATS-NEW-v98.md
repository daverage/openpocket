# OpenPocket v98 (in testing, build 997)

- New pitch type POG OCTAVE HQ: a POG-inspired polyphonic octave with DRY, OCT -1, OCT +1, OCT +2 and CHARACTER. A finer 46-band bank keeps chords from warbling on the +1; CHARACTER adds the POG's organ-like colour. Details in [PEDALS.md](PEDALS.md#pog-octave-hq-pit-v98-a-pog-inspired-polyphonic-octave) and [research/POG-OCTAVE.md](research/POG-OCTAVE.md).
- POLY OCTAVE HQ and POLY OCT FUZZ sound exactly as before.
- Delay and reverb run their filters at half rate by default; delay, reverb and the shimmer use less memory.
- The editor re-reads the pedal's controls when a type gains a parameter, even if the firmware version is unchanged.
- Code-review fixes: a two-core race in delay and reverb, lower load on several blocks.

[Pedal controls](SOUNDS-AND-CONTROLS.md)
