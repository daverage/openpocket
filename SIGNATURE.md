# SIGNATURE review (2026-11-30, BlackBox 998)

Recordings in `My Audio/`: `DI-new.mp3` and four reamps of the same take, each with one knob at 100: `body 100`, `focus 100`, `richness 100`, `punch 100` (MP3, about 86 kbit/s).

Method: each take lines up with the DI sample for sample (lag 0, correlation 0.91 to 0.98). I ran the same DI through the engine's `signature_set`/`signature_tick` (current `engine/px_dsp.c`, 44.1 kHz) and compared the results with the recordings. The setting that fits is **the named knob at 100, the other three at 0, LEVEL 0 dB**. With the others at their defaults, the residual is 4 to 9 dB worse.

## What the pedal does, per knob

Band levels relative to the DI, in dB:

| take | 60–150 | 150–300 | 300–500 | 500–1k | 1–2k | 2–4k | 4–8k |
|---|---|---|---|---|---|---|---|
| BODY 100, recorded | +0.9 | +2.8 | +3.4 | +1.4 | +0.1 | −0.2 | −0.3 |
| BODY 100, engine | +1.3 | +3.2 | +3.8 | +1.9 | +0.6 | +0.2 | +0.1 |
| FOCUS 100, recorded | −8.4 | −6.7 | −4.7 | −2.2 | −0.6 | +1.3 | +3.1 |
| FOCUS 100, engine | −8.4 | −6.7 | −4.8 | −1.8 | −0.1 | +2.0 | +4.1 |

(The RICHNESS and PUNCH takes show −3 dB at 300–500 Hz. That is BODY at 0, not the knob under test.)

To measure how strongly each knob acts on the pedal, I fitted each take as *(engine with everything at 0) + s × (what the knob adds in the engine)*. s = 1 means the pedal does what the engine does.

| knob | s | reading |
|---|---|---|
| BODY | 0.95 | as designed |
| FOCUS | (EQ matches the table) | as designed |
| RICHNESS | −0.12 | **not measurable on the recording** |
| PUNCH | 0.20 | **about a fifth of the engine** |

PUNCH, the pick lift over the sustain measured in 5 ms windows (95th / 99th percentile):

- recorded: +1.4 / +3.0 dB
- engine at PUNCH 100: +4.4 / +6.4 dB
- the recording matches engine PUNCH ≈ 25–30

Re-encoding the engine render to MP3 at the same bitrate does not change these numbers (+4.3 / +6.3), so MP3 does not explain the gap.

## Possible cause: input level (not confirmed; see the brief section)

Both detectors have fixed floors in absolute units:

- PUNCH: `attack = rise / (fast + 0.004)`
- RICHNESS: `gn = 0.35 / (env + 0.003)`, capped at 12

Below about −45 dBFS RMS at the engine input, both knobs fade.

| engine input RMS | RICHNESS 100 adds | PUNCH 100 lift (p95) |
|---|---|---|
| −20 dBFS | −18 dB | +4.4 dB |
| −40 dBFS | −19 dB | +3.6 dB |
| −50 dBFS | −28 dB | +2.0 dB |
| −60 dBFS | −38 dB | +1.3 dB |

A pedal input of about −60 dBFS RMS matches the recorded PUNCH (+1.3 dB). At that level RICHNESS is about −38 dB, which is under this recording's MP3 noise floor of about −19 dB. Both observations fit one cause.

The engine input is `L × 0.5 / 2^23` (`firmware/px_audio.h:307`), so a guitar on the pedal is quiet in engine units. I have not measured the real level. The tuner screen's input level, or a log read over USB, would confirm it.

Other causes I ruled out: MP3 (tested above), the output limiters (recorded peaks are −3.8 dBFS, under the 0.8 soft-limit knee), and old firmware (the pre-v98 SIGNATURE predicts a lift of +2.2 dB and stronger RICHNESS, which does not fit either).

## Other notes

- **RICHNESS adds top end in the engine.** At 100 it raises 8–16 kHz by 15 dB, from −48 to −33 dB relative to the whole signal, and it puts −49 dB above 16 kHz. This is the second harmonic of the 4–8 kHz band, and some of it folds back as aliasing. It is not measurable on these MP3s, which roll off above about 12 kHz.
- **Knob defaults.** If the fix makes RICHNESS and PUNCH stronger, the defaults (RICHNESS 25, PUNCH 30) will also get louder. Check them by ear afterwards.

## Against the design brief (owner, 2026-11-30)

The brief for SIGNATURE: one shared, efficient structure that takes four influences. Valve and Fuzz Face are left out, and so are Fixed Wah's narrow resonance and Acoustic PRE's piezo processing.

| influence | brief | current code | gap |
|---|---|---|---|
| EP Boost | warmth, fullness, smooth harmonics | BODY 350 Hz bell; RICHNESS JFET square law | RICHNESS not heard on the pedal; the core is speculative. The brief asks to look at the traced EP Booster V2 circuit as its basis |
| Rangemaster | midrange focus, tighter bass, mix presence | FOCUS: −8 dB low shelf at 230 Hz | no midrange or presence element: FOCUS cuts bass only, and its top lift is the Maximizer-style shelf at the end |
| Maximizer | definition, tonal balance (no band delays) | +4.8 dB high shelf at 2.8 kHz at the end, on FOCUS | fine; it is tied to FOCUS, not separate |
| Enhance | pick attack, harmonic enrichment, dynamics | PUNCH: its own fast/slow envelope lift | Enhance (unchanged since build 930) is a 2:1 compander with no fast/slow detector. PUNCH borrows the idea, not the code. PUNCH is weak on the pedal |
| LEVEL | independent clean gain | ±12 dB | as specified |

Valve stays first and independent of SIGNATURE (`engine/px_dsp.c:2273`), as the brief says. No change to the order.

**The input level is still unknown.** `px_enhance.h` puts guitar peaks at "about 0.14 or 0.07 (unresolved)" in engine units, which is roughly −30 to −36 dBFS RMS. At that level the floors cost only a few dB: PUNCH would lift about +3.5 to +4 dB, not the +1.4 dB recorded. So the floors may not be the whole cause of the weak PUNCH. The diagnostics page 2 shows the input level; a reading while playing normally settles it. The engine sees 6 dB less than that page shows (`a_in = L × 0.5`).

## Cause found, and the fix (v99, not yet on the pedal)

**The cause is level after all.** The PUNCH take has the same EQ as the RICHNESS take, so it works as a control: a band-limited square-law term fitted to both shows ≈ 0 in the PUNCH take and −0.17 in the RICHNESS take, with the same sign in every 4-second section. The engine gives +1.05 to +1.19 at normal levels. So RICHNESS *is* present on the pedal, at about 15 % strength. That fits an engine input of about −55 dBFS RMS on this re-amp, and the PUNCH strength of 0.2 to 0.4 fits the same level. The full engine chain, with or without the gate, does not change these numbers.

The negative sign suggests the analogue path inverts polarity on the way in and inverts it back on the way out. That is harmless: Valve and SIGNATURE both run inside that path, so they keep the same sign relative to each other.

**The fix** (`engine/px_dsp.c`, `signature_tick`):

- RICHNESS floor `0.003` → `0.0006`, and the `gn` cap `12` → `1000`.
- PUNCH floor `0.004` → `0.001`.

I chose these from a sweep of strength against noise:

| | before | after |
|---|---|---|
| RICHNESS added at −60 dBFS RMS | −38 dB | −17 dB (−18 dB at −20 dBFS) |
| PUNCH lift (p95) at −54 / −60 dBFS | +2.0 / +1.3 dB | +3.4 / +2.8 dB |
| flutter on −80 dBFS hiss (p99, both at 100) | +0.1 dB | +0.7 dB |
| added part on −80 dBFS hiss | −56 dB | −35 dB rel. the hiss |

A floor of 0.0003 gave more PUNCH (+3.3 dB at −60) but +2.3 dB of flutter on −70 dBFS hiss.

Checks:

- `tests/engine/signature_test.c` has two new cases: RICHNESS and PUNCH on a quiet sine (0.0015). The fixed engine passes them and the old engine fails them.
- With the old constants put back, every protected hash matched, so the two constants explain all the changed hashes. The stored hashes are refreshed (`tests/protected.sh --update`).
- `make wasm` and `make test` both pass.

Still open:

1. Read the input level on diagnostics page 2 while playing normally. A guitar plugged in directly may be hotter than this re-amp.
2. Re-record the four takes as WAV after flashing, to confirm on the pedal.
3. ~~The Rangemaster-style midrange in FOCUS~~ done (option A): a bell at 650 Hz, Q 0.7, +4 dB × FOCUS, after the low shelf. FOCUS 100 vs 0: −7.7 dB at 80 Hz, +1.8 at 400, +3.9 at 700, +2.9 at 1 kHz, +1.8 at 1.5–2 kHz, +4.8 at 8 kHz. On the DI it is +2.1 dB RMS louder at 100 (it was +1.0) and +0.6 dB at the default 55. New test: FOCUS pushes 700 Hz.
4. ~~The traced EP Booster core for RICHNESS~~ done. The stage, from the Aion FX trace: MMBF5457, VA ≈ 8.4 V, Rd 8k2, Rs 4k7, 10 µF bypass through the 10k GAIN, then 1k + 15k / 3n3 (3 kHz). Solved offline at bias Id 0.23 mA, Vgs −1.08 V, Vd 6.5 V (1.9 V of headroom upward, so it clips on one side). RICHNESS = GAIN 10k → 100 Ω (log); the curve is solved into a 65-point table in `signature_set` when RICHNESS changes; per sample, one interpolation and the 3 kHz RC on the added part. The drive follows the playing level (reference 0.3 V EMF peak).

   | RICHNESS | H2 / H3 re H1 at sine peak 0.002 / 0.02 / 0.15 / 0.5 (engine units) |
   |---|---|
   | 0 | clean |
   | 25 | −38/−63, −35/−57, −34/−56, −18/−27 |
   | 50 | −29/−54, −26/−47, −26/−47, −14/−19 |
   | 100 | −20/−54, −17/−47, −17/−47, −18/−13 (clips) |

   On the DI, RICHNESS 100 adds −15 to −17 dB from −20 to −60 dBFS. On hiss: −35 dB at −80 dBFS, flutter p99 +0.6 dB. Host cost +16 % over the floor-fix version (one more biquad, the interpolation and the RC); pedal load still to measure. Listening renders (DI at −40 dBFS, level-matched): `My Audio/signature v99/`.
5. The DSP load against the 5 % target (`node tools/op.mjs dsp`).

**Order A/B renders** (Valve → SIGNATURE vs SIGNATURE → Valve, scratch build, level-matched): `My Audio/order A-B/`. The two orders differ by −42 dB at −40 dBFS input with DRIVE 25–50 (inaudible), −30 dB at −30 dBFS and DRIVE 50, and −19 dB at −30 dBFS and DRIVE 75: order only matters when the Valve is driven hard.

**Rangemaster reference (our model, low level, re. 1 kHz):**

| Hz | 80 | 150 | 250 | 400 | 700 | 1k | 1.5k | 2k | 3k | 4k | 6k | 8k |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| RANGEMASTER, all 50 | −11.1 | −5.5 | −1.2 | +2.0 | +2.1 | 0 | −3.2 | −5.7 | −9.3 | −11.9 | −15.7 | −18.7 |
| SIGNATURE FOCUS 100 vs 0 | −7.9 | −6.7 | −3.4 | −0.9 | −0.1 | 0 | +0.3 | +0.9 | +2.7 | +3.8 | +4.6 | +4.7 |

The Rangemaster's character is a mid hump at 400–700 Hz with the bass rolled off. FOCUS has the same bass cut, but a treble tilt instead of the hump.

## Pedal check of v99 (2026-12-01, BlackBox 999)

**The owner's four WAV takes** (`My Audio/Body 100.wav` etc., with `Di.wav`): BODY and FOCUS match the engine, and FOCUS now shows the 650 Hz mid push, so the pedal ran v99. RICHNESS and PUNCH did not show: RICHNESS fitted at about 0 and PUNCH at about 0.2 of the engine, the same as on 998. The engine's response no longer depends on level (−20 to −66 dBFS), so level does not explain this. The PUNCH take matches engine PUNCH 25–30 (the default is 30), so the knobs under test may not have been at 100 when these were recorded. That is not confirmed.

**Controlled re-amp**: `Di.wav` played from the NUX NMA-3AAP into the pedal and captured on the NUX input (and on the pedal's USB audio). The settings were set over the editor protocol, not saved: slot 27, only BST on, Valve off, SIGNATURE `50,0,0,0,50` (flat), then RICHNESS 100, then PUNCH 100, then flat again. Captures: `My Audio/signature reamp 2026-12-01/`. Two flat passes agree to −67 dB on the NUX. The USB capture slips samples (−27 dB), so it was used only for spectra and lift.

| | pedal | engine (input −40 dBFS) |
|---|---|---|
| RICHNESS 100 added, re flat | −14.9 dB | −15.3 dB |
| RICHNESS 100, 5–10 k / 10–16 k band | +7.6 / +8.8 dB | +7.3 / +10.0 dB |
| PUNCH 100 lift p95 / p99 | +3.8 / +6.2 dB | +3.8 / +6.0 dB |
| waveform fit (pedal / engine) | RICHNESS 0.93, PUNCH 1.03 | 1 |

Both knobs act on the pedal as designed. The RICHNESS waveform fits only with the engine's input inverted, so the pedal's analogue input inverts polarity, as suspected above. That changes nothing audible.

Note: slot 27 ("Gig", edited, not saved) had the Valve on at DRIVE 71. The owner's takes fit better with the Valve off. The slot was put back as it was found.
