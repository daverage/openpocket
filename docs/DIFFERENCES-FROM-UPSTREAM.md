# OpenPocket and Yet Another FX: a shared foundation, different intentions

Yet Another FX (YAFX) is an independent fork and evolution of [isod89/openpocket](https://github.com/isod89/openpocket), and thanks go to its author and
contributors for the chip research, the installer, the update path and the first editor. The two projects have since
gone in different directions. This page says exactly where, so you can choose which firmware you want.

**What was compared:** `isod89/openpocket` `main` at commit `995c84b` (v42, the latest at the time of writing) against this
repository at v113 (build 1013). Both projects share the original OpenPocket history; the comparison baseline is not necessarily the fork point.
Counts below come from the two source trees; where something is only read from source and not tested on a pedal, it
says so.

## In one paragraph

The original is a **guitar amp-and-effects multi-effects** (amps, cabinets, neural amp models, drives, delay, reverb).
YAFX is **specialist creative guitar effects firmware**: it dropped the amp, cabinet, drive, delay and reverb blocks and
spent the processing time on pitch shifting, octaves, waveform-following synths, boosts, scenes and live footswitch
control. If you want amps, cabs, delay and reverb on the pedal, use the original. If your existing rig already handles those functions, YAFX provides another choice. Neither is intended to replace the other.

## At a glance

| | Original (v42) | YAFX (v113) |
|---|---|---|
| Focus | Amps, cabinets, drives, delay, reverb, modulation, pitch | Pitch, synths, boosts, filters, modulation |
| Effect blocks | 12: gate, comp, pitch, special FX, synth, drive, amp, cab, EQ, mod, delay, reverb | 10 reorderable: gate, boost / preamp, dynamics, pitch, synth, filter, drive / fuzz, special FX, EQ, modulation. A separate Valve input stage sits ahead of them |
| Amps and cabinets | 8 fitted amps, 7 cabinets, user cabinet IRs | Removed |
| Neural amp models (NAM A2) | 12 factory models, 16 user slots, TONE3000 download in the editor | Removed, with the editor's model and IR library |
| Delay and reverb | 8 delays, 8 reverbs | Removed |
| Drive pedals | TS9, Klon, M77, HM-2, Fuzz Face | Fuzz Face, Poly Oct Fuzz and Acoustic Drive only |
| Pitch | Octaver, poly octave, Whammy (±24 st), harmonizer, detune | Poly Octave 2, POG Octave HQ, Lowest Octave HQ, Pitch Shift and Whammy (±12 st) on a low-latency time-domain engine, Octaver, Harmonizer, Detune |
| Synths | Pitch-tracking synths (organ, strings, choir, mono synth with ladder filter, PWM, bass synth, 12-string, sitar, and more) | Rebuilt so none of them guesses which note you play (v96). Organs, strings, choir, brass, pipe organ, square-wave and arcade voices follow picks, bends, slides and mutes |
| Boosts | none as a block | Boost / Preamp block: Range Master, EP Boost, Maximizer, Enhance, Acoustic Pre, Signature, Sixpence |
| Presets | 24 factory, 28 user | 26 factory, 26 user (52 slots in both) |
| Footswitches | Patch mode only | Patch, Stomp and Scene modes, saved per patch, with hold and double-tap actions editable on the pedal |
| Scenes | none | Two or three per patch |
| Global settings | none | Leveller, five-band EQ, input high-pass, limiter |
| Web editor | Presets, NAM and IR library, TONE3000 | Presets, scenes, footswitch actions, global settings, Stage view with a large display and tuner, MIDI learn, JSON backup |
| USB | MIDI, USB audio | MIDI, USB audio, and a reamp mode for testing effects on the pedal itself |
| Overload | Pedal drops to bypass | Pedal sheds blocks and recovers when the load drops. **FX + PUSH** retries paused blocks |
| Simulator | Yes | Inherited from OpenPocket, updated for scenes, gestures and the new chain |

## What was removed

- **AMP, CAB, DELAY and REVERB blocks.** Removed in the v70 and v99 reworks (`548ab03`, "remove amp, cabinet, drive and
  NAM"; the "v99 block layout" commit). The two freed block places became DRIVE / FUZZ and FILTER.
- **The NAM A2 engine, its factory models and the user model and IR slots.** The web editor's Models section and
  TONE3000 link went with them.
- **The fitted drive pedals** TS9, Klon, M77 and HM-2.
- **The pitch-tracking synths.** They were replaced by the filter-bank and waveform-following synths (v96).

[NAM.md](NAM.md) describes the removed work and is kept as history.

## What was added

- **Pitch** (v49 to v106): Poly Octave 2, Lowest Octave HQ, Pitch Shift (-12 to +12 semitones, about 14 ms), Whammy
  with a momentary footswitch mode. Details: [PEDALS.md](PEDALS.md).
- **Synths** (v96 onward): [SOUNDS-AND-CONTROLS.md](SOUNDS-AND-CONTROLS.md#syn--waveform-following-synths).
- **Boost / Preamp block** (v75 onward) with Sixpence, Signature, Range Master, EP Boost, Maximizer and Acoustic Pre.
- **Special FX and drives:** Acoustic Sim (v101), Fuzz Face solved sample by sample, Poly Oct Fuzz, Acoustic Drive,
  wahs, tremolos, rotary.
- **Valve input stage** (v81), independent patch volume (v95), noise suppressor (v95).
- **Scenes** (v97) and **per-patch footswitch modes** (v100). Footswitch gestures can be edited on the pedal (v108).
- **Leveller, global EQ, input high-pass and limiter** (v107), and a review of every effect's level.
- **Stage view and a better tuner** (v75 onward), USB **reamp** (v102).
- **Load handling:** a second core that restarts after an overload, shedding instead of dropping to bypass.

Release notes for every version are in [CHANGELOG.md](CHANGELOG.md).

## What stayed the same

The chip research and hardware handbook, the browser installer and the `.fwsc` update path, the SD-card and Mac
rescue routes, USB MIDI and USB audio, the host-side tests and the build in a pinned container.

## Before you switch from the original

- **Original OpenPocket presets are not compatible with YAFX.** Back up your presets from the original editor and rebuild your sounds in YAFX. The reverse direction is also incompatible.
- **Technical storage note:** upstream v42 stores presets in format 5; YAFX v113 reads formats 10 and 11 only. The current source leaves older stores unread and unwritten (`st_ok = 0`). Direct on-device migration and recovery of the old store have not been verified. This does not change the confirmed preset incompatibility.
- **Keep the official firmware file** for your pedal. The installer takes the pedal back to it. See
  [RESCUE.md](RESCUE.md) if a pedal will not boot.
- **Going back to the original** is also an install from the original's installer page. Your presets from this
  fork will not be read there either.

## Keeping up with the original

The comparison uses upstream v42 as its documented baseline, not a claim about the latest upstream release. Changes made there are not merged
automatically; this fork has diverged too far for that, so anything wanted from upstream is ported by hand.
