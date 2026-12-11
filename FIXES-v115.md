# YAFX v115 (build 1015): DSP fix plan

**Status (2026-12-10):**
- **Done, `make test` passing:** 1, 2, 3, 4, 7, 8, 9, 10. The only failure is ThreadSanitizer's own runtime on this Mac (`unexpected memory mapping`). The same WP4 and bank-split tests pass without TSan.
- **Not done:**
  - **6:** a try clipped loud presets (a LEVEL test lost 0.8 dB) and changed every block's hashes. It was reverted. The firmware's `px_knee.h` already keeps the output under 1.0, so the comment now says so.
  - **5:** needs your decision.
- **Protected hashes:** updated with `tests/protected.sh --update`. Only PITCH SHIFT/WHAMMY (types 1, 6, 10, 11), PHASE 90 (MOD 3), and random chains containing them changed. The protected octave/fuzz P runs are unchanged.

Source: the full DSP review of 2026-12-10 (engine/, engine/wp10/, firmware DSP), run on HEAD `8e6a582`. This is the work list for a gig-ready release. Items are ordered by priority. **P0** blocks the release, **P1** should ship, **P2** is cleanup that is safe to leave for v116.

Every fix below changes the sound. So after each change run `make wasm` (the engine sources change), then `make test`, and use `tests/equiv.sh 8e6a582` to confirm that *only* the intended blocks changed.

---

## P0: must fix before the gig

### 1. PITCH SHIFT / WHAMMY distort after about 6 minutes
- **Where:** `engine/wp10/px_tdshift.h:57` (`td_read`), `:195` and `:292` (`t->w++`), `:88`, `:251`, `:264` (`t->w - ...` arithmetic).
- **Cause:** the write counter `t->w` is an `int` that only ever increases. `td_read` computes `pos = (float)t->w - D`, and above 2^24 samples (6.3 min at 44.1 kHz) a float has no fractional bits left. The read position then moves in steps of 2, 4, 8 samples, and the output becomes harsh, worse every few minutes. The `int` itself overflows after about 13.5 h, which is undefined behaviour. Only `td_init` resets it, and that runs only when switching between PITCH SHIFT and WHAMMY. Bypassing the block does not reset it.
- **Affected:** factory DROP D (20), momentary Whammy, any preset using PITCH SHIFT or WHAMMY.
- **Fix:** keep `w` wrapped, and do the fractional read relative to the buffer:
  - after `t->w++`, apply `t->w &= (TD_N - 1)` (TD_N is a power of two), and
  - in `td_read`, wrap `pos` into `[0, TD_N)` before `floor`, as `rd_fracf` does: `if (pos < 0) pos += (float)TD_N;`.
  - The places that store or compare absolute positions (`jb->R0`, `uj->w0`, `uj->ref0`, `ref0` at :88) must use differences masked with `& (TD_N-1)`. Audit every `t->w` use; `grep -n "w0\|R0\|ref0" engine/wp10/px_tdshift.h`.
  - Alternative with less risk: keep the absolute counter but subtract a multiple of TD_N from `w`, `R0`, `w0` and `ref0` together whenever `w >= 2*TD_N`. This preserves all relative arithmetic. **Recommended for today.**
- **Test:** `/private/tmp/claude-501/s/848424494176/scratchpad/tdw.c` (220 Hz sine, -2 st). The second-difference energy must stay about 0.00125 at 2^24, 2^25 and 2^28 samples, not rise to 4.7 / 17 / 125 as it does now. Add it to `tests/run_tests.sh` as a regression test. Start the counter near 2^24 instead of running 2^28 samples, so the test is fast.

### 2. PHASE 90 does not sound right
- **Where:** `engine/px_dsp.c:1530-1546` (setup), `:2867-2900` (per sample).
- **What the code does:** a 4-stage JFET all-pass (Giampiccolo et al., DAFx 2024). The JFET conductance depends on the overdrive `Vgs - Vp` (the LFO) **and on Vds, the signal across the FET**, taken as `ph_vds[i] = s - low`, with "one engine unit = one volt".
- **Problems found by reading** (not yet confirmed by ear on the pedal):
  1. **The sweep depends on signal level.** Guitar peaks in the engine are around 0.3-1.0, so Vds is hundreds of mV. That is the same size as the whole LFO overdrive range (0.02-0.32 V at DEPTH 50). The notches therefore move with picking dynamics as much as with the LFO, which sounds like warble or distortion rather than a smooth swoosh. In the real pedal the FETs see far smaller drain voltages, and the 470k/150k gate feedback network linearises them.
  2. **The FET is asymmetric.** The triode test `vds <= overdrive` is applied to *signed* Vds. For negative half-cycles the triode branch is always chosen, and `overdrive - 0.5*vds` grows, so conductance is higher on negative swings than on positive ones. A JFET used as a variable resistor is close to symmetric. As written this adds even-order distortion and a pumping notch.
  3. **DEPTH above about 57 shuts the FETs off for part of the cycle.** `mod_base = 0.171` and `mod_sweep = 0.30*DEPTH`, so at DEPTH 100 the overdrive goes to -0.129 V. The conductance then falls back to `ph_lo` alone (24k), the sweep flattens for part of each cycle, and the effect jumps. The real pedal has no depth control and never cuts off.
- **Fix:**
  - Scale and make Vds symmetric: `const float vds = PH_VSCALE * fabsf(e->ph_vds[i]);`, with `PH_VSCALE` about 0.05-0.1. Choose it so a 0.5-peak input moves the notch less than about 5% at the sweep centre. Keep the saturation branch for `vds > overdrive`.
  - Keep the overdrive above zero: `mod_sweep = 0.16f * f01(q[1])`, or clamp `overdrive` to at least 0.01, so the notch range stays continuous across the whole DEPTH knob. The factory default DEPTH 50 should sweep about the same range as now.
  - Check the notch range at the sweep extremes (expected roughly 150 Hz to 2.5-3 kHz for the first notch pair). At `overdrive = 0.321` the stage resistance is about 1.2 kΩ (about 2.8 kHz with 47 nF), and at 0.021 V it is about 18 kΩ in parallel with 24 kΩ (about 330 Hz). Those numbers are fine, so the range does not need to change.
- **Test:**
  - Render a sine sweep at peak 0.05 and at peak 0.8 through PHASE 90 (`make render IN=... PRESET=51`) and compare spectrograms. After the fix the notch tracks should be the same at both levels.
  - Check THD on a 440 Hz sine at 0.5 peak: the 2nd harmonic should drop clearly.
  - **Then listen on the pedal** (`make sim` first, then the unit). Only a person can sign off the sound.

---

## P1: should ship in v115 (small, low risk)

### 3. PITCH SHIFT aliasing burst when changing from up to down
- `engine/px_dsp.c:958-959`: `rc_pitch` clears the anti-alias low-pass immediately, while `ps_r` glides down over about 11 ms.
- **Fix:** do what `td_whammy_run` does and choose the filter from `max(current ratio, target ratio)` each block, so the low-pass is removed only once the glide is finished.

### 4. ACOUSTIC PRE NOTCH clicks on every knob step
- `engine/px_dsp.c:996`: each change zeroes the notch filter state.
- **Fix:** recompute the coefficients with `bq_set` (or `bq_glide` toward the target) and keep `z1/z2`. Reset only when the notch goes from off to on.

### 5. Sixpence at GAIN 0 is completely silent
- `engine/px_sixpence.h:48,70`: `gv[0] = 0` gives drive 0, so the output is 0.
- **Decide:** if the real pedal is not silent at minimum gain, set `gv[0]` to a small value (for example the level-law floor, -24 dB relative to unity, about 0.06 × `gv[1]`) and refit `gm[0]`. If it is silent on the real unit, leave it and document it in `docs/SOUNDS-AND-CONTROLS.md`.

### 6. Final limiter can output ±1.2
- `engine/px_dsp.c:2984`: the knee maps everything above 0.8 into 0.8-1.2.
- **Fix:** change the curve to end at 1.0, for example `0.8 + 0.2*tanh((|x|-0.8)/0.2)`, or confirm and comment that `dsp_out` in `firmware/px_audio.h` (via `px_knee.h`) clamps it. The review found `px_knee` stays below 1.0, so this is a correctness and clarity fix, not a clipping bug on the pedal. Also update the clip meter threshold at `px_audio.h:212` (0.8) if it is meant to show the real full scale.

### 7. Range Master ignores a sample-rate change
- `engine/px_range_master.h:194`: it initialises only `if (!r->sr)`.
- **Fix:** use `if (r->sr != sr)`, as `px6_set` does. This affects only host and simulator runs.

### 8. Range Master curve not clamped
- `pxrm_curve` (`px_range_master.h:127-152`) does not clamp its input to 100 (`px6_curve` does), so a stored value above 100 reads past the table.
- **Fix:** add the clamp, or better, use the shared helper from item 13.

### 9. HUM values above 103 silently turn hum removal off
- `engine/px_dsp.c:780`: `q[2]/26` is not clamped.
- **Fix:** clamp to 3.

### 10. Tuner reads about 0.7 cents flat
- `firmware/px_tuner.h:57,120,151` hard-code 11025 (44100/4). The I2S clock is 44,117.6 Hz (`firmware/px_uaudio.h:11`).
- **Fix:** `#define TN_FS (44117.647f / 4.0f)` and use it. First confirm the clock figure against the `px_uaudio.h` comment and a reference tone.
- **Optional:** pass the same rate to `px_engine_init`. That shifts the pitch of every effect by 0.04%, which nobody can hear. Leave it for now to keep `equiv.sh` clean.

---

## P2: cleanup (no change to the sound; can wait for v116)

### Dead code to remove
11. `engine/wp10/px_spro.h`, `engine/wp10/px_spshift.h` are not included anywhere. Delete them, together with `wp_atan2f`/`wp_atanf` in `px_wp10_math.h`.
12. The old Range Master model in `engine/px_pedals.h` (`px_rm`, `pxp_rm_init/set/tick/core/coeffs`, `pxp_bjt`, `pxp_newton`). Keep `pxp_rm_body_db` and `pxp_exp_table`, which the live model uses. Delete `tests/engine/pedals_core_test.c`, or point it at `pxrm_*`.
- **Other dead code:**
  - `bs_atan2` (`px_banksyn.h:15`).
  - The `PX_PIT_POLY2_HQ` checks in `pitch_run` (`px_dsp.c:2401`, `:2784`).
  - `PX_HALF_HB` (`px_drive_os.h:62-67`).
  - The unreachable clipper types and branches in `px_drive_os.h`: only FUZZ FACE with `pre=2, np=1` is used.
  - `px_engine_prepare`, the `PX_PART_*` enum and the `part` argument.
  - The `a_ld`/`a_ldms`/`a_ldn` NAM load counters in `firmware/px_audio.h:595-597`. Check that PING still has a field for the editor before removing them.

### Sharing
13. Merge `px6_pole/px6_lp/px6_curve/px6_mag` (`px_sixpence.h`) with `pxrm_pole/pxrm_lowpass/pxrm_curve/pxrm_load` (`px_range_master.h`) into one helper header, using the clamped curve.
14. Use one rotor for ROTARY (`rc_mod`) and the HAMMOND Leslie (`organ_run`): same speeds, same 800 Hz crossover.
15. Move the copied `td_opt_t` setup for PITCH SHIFT/WHAMMY (`px_dsp.c:953-955` and `:969-971`) into one function.
16. Make the state-variable filter in `fx_tick` (wahs at :2555, square synth at :2595) one inline helper.
17. Derive the fixed per-sample time constants from `e->sr`, using `onepole_k`: gate 0.9995, suppressor, POG, octaver 0.995, the ORGAN/HAMMOND constants and the 2646-sample hold, the limiter, the DC blockers, the swell step and `ps_glide`. There is no change at 44.1 kHz if each is written as `onepole_k(sr, t)` with the matching time. Verify with `equiv.sh`, which may show last-bit differences.
18. Make `fuzz_setup` read the FUZZ FACE `drv_v` row instead of copying its numbers.

### Documentation and comments
19. **CLAUDE.md** removals and corrections:
    - Remove NAM, `px_nam*.c`, `PXN_*`, `mk_nam_factory.py`, `PX_PART_PRE/NAM/POST`, the DRIVE+AMP section, `pipe_test.c`, `fit_*.py`/`train_a2.py`, `px_models.h`, `pxlib.js`/`pxnam.js`.
    - "12 blocks" becomes 10.
20. **User-facing docs:**
    - `docs/SOUNDS-AND-CONTROLS.md:100,150,155,250,291-295`: "AMP — NAM", "All the factory presets use NAM", the NAM CPU bar.
    - `docs/NAM.md`: remove it or mark it historical.
    - `NOTICE.md:16-20`.
    - `docs/BUILDING.md:48-50`, `docs/AUDIO-SDK.md:268-289`, `docs/HARDWARE-HANDBOOK.md:55,284`, `docs/STOCK-FIRMWARE.md:146,174,179,823`.
21. **Wrong comments:**
    - `px_dsp.h:21` ("only with -DPX_DROPTUNE").
    - `px_erb_par.h:3` ("not compiled into the release").
    - `openpocket.c:548` (tuner in cache RAM; `TN_MEM` is empty).
    - `firmware/px_cacheram.h:6`, `tools/ramcode.py:17`.
    - The bit-identical claim at `px_dsp.c:2305-2311`: `comp_run`'s reciprocal differs by about 1e-7 from the `!PX_RUNS` division.

### Latent px_math.c edge cases (not reached today)
22. Make `reduce()` in `sinf`/`cosf` safe for |x| > 2^31 and NaN. Make `sqrtf(+inf)` return inf, and make `logf` handle subnormals. Add a comment that `powf(x<=0, y)` returns 0.

---

## Release steps for today (v115 / build 1015)

1. Fix **1** and **2**, then as many of **3-10** as time allows. Leave P2 for v116, except the comment-only items if you like.
2. `make wasm` (`px_dsp.c` / headers changed).
3. `make test`. Then `tests/equiv.sh 8e6a582`: only PITCH SHIFT, WHAMMY, PHASE 90 (and the blocks of any P1 items you did) may differ.
4. Version bump, all of it (`node tests/test_version_sync.mjs` checks it):
   - `firmware/openpocket.c` `OP_VERSION_NUM` 115, `OP_BUILD_NUM` "1015".
   - `docs/CHANGELOG.md` `## YAFX v115 · build 1015`.
   - `docs/install.html` card `id="build1015"` and the gate `m.version < 115`.
   - Baseline labels in `docs/compare.html`, `docs/sounds.html`, `docs/DIFFERENCES-FROM-UPSTREAM.md`, `docs/firmware/README.md`.
   - `tests/browser/test_page.mjs` fixture.
5. `make package`, then `make flash -- --dry-run` against the pedal.
6. **On the pedal before the gig:**
   - Run PITCH SHIFT / DROP D for at least 10 minutes and check it is still clean. The old bug shows from 6:20.
   - Listen to PHASE 90 at soft and hard picking, at DEPTH 0, 50 and 100.
   - Use the tuner against a reference.
   - Reamp check: `node tools/reamp/usb_reamp.mjs` + `compare_render.py`.
7. Publish only when you say so.
