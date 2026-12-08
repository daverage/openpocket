#!/bin/sh
# OpenPocket host tests (Linux / macOS, or in the container: tools/op.mjs test; no pedal, no JieLi toolchain needed):
#   tests/run_tests.sh [PocketX_016.fwsc]
#  - engine: every block x model x extreme knob, signal / silence / overload, with the pedal's own libm (px_math.c):
#    no NaN; long runs (3 s pluck, then silence): check output bounds and decay
#  - pitch quality (PL-1): tools/research/pitch_qa.c drives the pitch types on fixed fixtures; its metrics against the committed baselines
#    tests/engine/pitch_qa_baseline*.json with direction-aware tolerances (tools/research/pitch_qa_compare.py), twice for determinism
#    (tests/pitch_qa.sh REF compares this tree with any commit; docs/research/PITCH-QA.md)
#  - output stage (O2): firmware/px_audio.h's dsp_out() against the function before the steady-block bypass (commit b5706c5), bit for bit, tests/test_dsp_out.c
#  - (not run here, it needs the git history: tests/equiv.sh REF, this tree's engine against commit REF's, bit for bit)
#  - changes without clicks (v38): knob changes glide to exactly where a full set goes, blocks on / off fade, fewer clicks
#  - Synth2: POLY OCTAVE HQ and POLY OCT FUZZ bit for bit against the last v73 source (tests/protected.sh)
#  - wet lanes (v39): the delay through its lane as inline bit for bit, the reverb's tail lag frames later, the pipeline
#  - MIDI: the musical-MIDI code (firmware/px_midi.h) on a PC: decoder, CC map, messages sent, settings byte, clock
#  - preset store: save / reload / power cut at every step of a save (firmware/px_store.h on a simulated flash)
#  - the audio callbacks' order (v42, firmware/px_aorder.h): the I2S driver calls the output's callback before the
#    input's when its interrupt enters late; every output block must still be the sound of that interrupt's guitar block
#  - the audio quantum (WP7, OP_IOQ 64): the callbacks' order, the output stage, USB audio at 64-frame services, the engine's output through dsp_out()
#    at 128 against 64 frames bit for bit, and the service schedule's event model (tests/test_ioq.c, tests/test_ioq_sched.py)
#  - USB audio (v42): the USB device code and the audio glue (bsp/chip/usb.c, firmware/px_uaudio.h) against a model of
#    the controller and a computer: with the setting off the descriptors are the earlier device's byte for byte; with
#    it on, the descriptors, the requests, 10 minutes of each stream with the clocks apart (no gap, no repeat)
#  - LED map + lights driver (led_probe.h, px_leds.h): PC7 enable after the first byte, the 595 timing, the table
#  - button lights (px_lights.h): each block lights its button, FX for its group, HOME blinks in the tuner
#  - packages: tools/pxpkg.py rebuilds the official PocketX_016 app area byte for byte (needs the official file)
#  - installer: docs/pxota.js + docs/pxpkg.js against a simulated pedal running the real update code (ota.c, ldr_core.c)
#  - flasher: tools/flash.mjs (node tools/op.mjs flash) against the same simulated pedal: update, dry run, wrong model, damaged package, rescue of a pedal that restarts in a loop
#  - rescue: tools/uboot_rescue.py (protocol, guards, resume) against a simulated UBOOT pedal, tests/uboot_sim.py
#  - hosted simulator: tools/sim.mjs driven over HTTP (controls, held buttons, screen, flash file, SysEx, the Web MIDI shim)
#  - pedal skin: its input mapping (tools/sim/pedal-input.js)
#  - sound: the WebAssembly engine on known signals, against the native build; the bundled loops against their manifest
#  - Chocolate Plus files: tools/chocolate/fcp.py against a made-up export
#  - editor: docs/pxedit.js against the simulated pedal (tests/edsim.c), PING's figures, and the editor's own logic
#    (docs/pxmidi.js: the Control Change map against docs/MIDI.md, learned controls; docs/pxlib.js: the model library)
#  - pages: docs/index.html, docs/editor.html and the pedal skin in headless Chromium (needs Playwright: npm i playwright
#    && npx playwright install chromium)
set -e
cd "$(dirname "$0")/.."
mkdir -p build
CC="${CC:-cc}"
status=0
# Keep successful output short without losing a test's exit status to tail.
run_summary() {
  lines=$1
  shift
  if "$@" > build/test-summary.log 2>&1; then
    tail -n "$lines" build/test-summary.log
  else
    cat build/test-summary.log
    status=1
  fi
}
echo "== engine"
$CC -O2 -Iengine tests/engine/sweep2.c engine/px_dsp.c firmware/px_math.c -lm -o build/sweep
run_summary 1 build/sweep
$CC -O2 -Iengine tests/engine/long.c engine/px_dsp.c firmware/px_math.c -lm -o build/long
run_summary 1 build/long
$CC -O2 -Iengine -Ifirmware tests/engine/change_test.c firmware/px_math.c -lm -o build/change_test
run_summary 1 build/change_test
$CC -O2 -Iengine tests/engine/modulation_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/modulation_test
run_summary 1 build/modulation_test
for runs in 1 0; do
  $CC -O2 -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -Iengine tests/engine/swell_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/swell_test
  run_summary 1 build/swell_test
  $CC -O2 -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -Iengine tests/engine/dry_endpoint_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/dry_endpoint_test
  run_summary 1 build/dry_endpoint_test
  $CC -O2 -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -Iengine tests/engine/bitcrusher_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/bitcrusher_test
  run_summary 2 build/bitcrusher_test
  $CC -O2 -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -Iengine tests/engine/lofi_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/lofi_test
  run_summary 1 build/lofi_test
  $CC -O2 -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -Iengine tests/engine/envwah_test.c firmware/px_math.c -lm -o build/envwah_test
  run_summary 1 build/envwah_test
  $CC -O2 -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -Iengine tests/engine/eq_edit_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/eq_edit_test
  run_summary 3 build/eq_edit_test
done
# Synth2: the SYNTH block's ids (tombstones bypassed, POLY OCT FUZZ running)
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/syn_ids_test.c firmware/px_math.c -lm -o build/syn_ids && build/syn_ids
# The waveform-following synths (engine/px_banksyn.h, BANK ORGAN): bounds, silence, lead pitch, call-size independence.
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/banksyn_test.c firmware/px_math.c -lm -o build/banksyn_test
run_summary 1 build/banksyn_test
# SFX ENHANCE v3: warmth (even harmonics of the low-mid band) and presence (an exciter-style high band), level independent; unity, bounds, no clicks
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/enhance_test.c firmware/px_math.c -lm -o build/enhance_test
run_summary 1 build/enhance_test
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/pedals_test.c firmware/px_math.c -lm -o build/pedals_test
run_summary 1 build/pedals_test
$CC -O2 -w -fno-builtin -ffp-contract=off -DPXP_OS=2 -Iengine tests/engine/pedals_test.c firmware/px_math.c -lm -o build/pedals_2x_test
run_summary 1 build/pedals_2x_test
$CC -O2 -fno-builtin -ffp-contract=off -Iengine tests/engine/boost_transition_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/boost_transition_test
run_summary 1 build/boost_transition_test
# v75: BST (PRE / BOOST) and its VOX FIXED WAH: the catalogue, the move of the SFX pedals, the V847 tone curve, level, no clicks
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/voxwah_test.c firmware/px_math.c -lm -o build/voxwah_test
run_summary 1 build/voxwah_test
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/fuzzface_test.c firmware/px_math.c -lm -o build/fuzzface_test
run_summary 1 build/fuzzface_test
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/acoustic_test.c firmware/px_math.c -lm -o build/acoustic_test
run_summary 1 build/acoustic_test
# v101 SFX ACOUSTIC SIM (engine/px_acsim.h): blend and body responses, multiband decay and attack, bounded, no click
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/acsim_test.c firmware/px_math.c -lm -o build/acsim_test
run_summary 1 build/acsim_test
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/signature_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/signature_test
build/signature_test
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/hum_test.c firmware/px_math.c -lm -o build/hum_test
run_summary 1 build/hum_test
$CC -O2 -w tests/tunersim.c -lm -o build/tunersim
run_summary 1 build/tunersim
# POLY SHIFTER, the delay-line voice (v104; the bank and v75's phase vocoder retired): chord energy, semitones, bounds
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/pshift_test.c firmware/px_math.c -lm -o build/pshift_test
run_summary 1 build/pshift_test
# POLY OCTAVE 2 (v104): POG's +1 and -1 at CHARACTER 0 with RANGE and OCT -2: bounds, OCT -2 and RANGE act, +1 steady as POG's (both pitch paths)
for runs in 1 0; do
  $CC -O2 -w -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -Iengine tests/engine/poly2_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/poly2_test_$runs
  run_summary 1 build/poly2_test_$runs
done
# POLY SHIFTER at unison is the dry input at every MIX, glides settle both ways, a semitone still shifts, WINDOW turns click-free (both pitch paths: the Bluetooth image is PX_RUNS=0)
for runs in 1 0; do
  $CC -O2 -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -Iengine tests/engine/pshift_unison_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/pshift_unison_$runs
  run_summary 1 build/pshift_unison_$runs
done
for runs in 1 0; do
  $CC -O2 -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -Iengine tests/engine/whammy_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/whammy_test
  run_summary 1 build/whammy_test
done
# WP10 DOWN TUNE (new pitch id, built only with -DPX_DROPTUNE: the default build never contains it): defaults, semitones 0..-12 within 10 cents, chord, attack, bounds (both pitch paths)
for runs in 1 0; do
  $CC -O2 -w -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -DPX_DROPTUNE -Iengine tests/engine/droptune_test.c firmware/px_math.c -lm -o build/droptune_test_$runs
  run_summary 1 build/droptune_test_$runs
done
# WP10 PRO PITCH SHIFT (new pitch id after DOWN TUNE, built only with -DPX_DROPTUNE -DPX_PROPITCH): defaults, semitones -12..+12 within 10 cents, chord, latency, bounds (both pitch paths)
for runs in 1 0; do
  $CC -O2 -w -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -DPX_DROPTUNE -DPX_PROPITCH -Iengine tests/engine/propitch_test.c firmware/px_math.c -lm -o build/propitch_test_$runs
  run_summary 1 build/propitch_test_$runs
  $CC -O2 -w -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -DPX_DROPTUNE -DPX_PROPITCH -Iengine tests/engine/whammy_td_test.c firmware/px_math.c -lm -o build/whammy_td_test_$runs
  run_summary 1 build/whammy_td_test_$runs
done
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/global_test.c firmware/px_math.c -lm -o build/global_test
run_summary 1 build/global_test
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/triode_test.c firmware/px_math.c -lm -o build/triode_test
build/triode_test
for runs in 0 1; do
  $CC -O2 -w -fno-builtin -ffp-contract=off -DPX_RUNS=$runs -Iengine tests/engine/suppressor_test.c firmware/px_math.c -lm -o build/suppressor_test
  build/suppressor_test
done
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/hush_test.c firmware/px_math.c -lm -o build/hush_test
run_summary 1 build/hush_test
$CC -O2 -w -Iengine tests/engine/factory_test.c engine/px_dsp.c firmware/px_math.c -lm -o build/factory_test
run_summary 1 build/factory_test
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/shed_test.c firmware/px_math.c -lm -o build/shed_test
run_summary 1 build/shed_test
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine -Ifirmware tests/shedsim.c firmware/px_math.c -lm -o build/shedsim
run_summary 1 build/shedsim
# Synth2 fix pass 1: LOWEST OCTAVE HQ's own gain (x1.4 (+2.9 dB) against the v73 level), the other pitch types untouched
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine -DPX_LOWEST_HQ_GAIN=1.0f tests/engine/lowest_gain_test.c firmware/px_math.c -lm -o build/lgt_ref && $CC -O2 -w -fno-builtin -ffp-contract=off -Iengine tests/engine/lowest_gain_test.c firmware/px_math.c -lm -o build/lgt \
  && python3 -c "
import subprocess
a=[float(v) for v in subprocess.check_output(['build/lgt_ref']).split()]; b=[float(v) for v in subprocess.check_output(['build/lgt']).split()]
r=[b[i]/a[i] for i in range(3)]
ok=all(1.25<x<1.45 for x in r) and a[3]==b[3] and b[5]<0.5*b[4]
print('lowest octave hq gain: wet x%.2f x%.2f x%.2f, poly octave hq unchanged %s, RANGE cuts a note above it %.3f -> %.3f: %s'%(r[0],r[1],r[2],a[3]==b[3],b[4],b[5],'ok' if ok else 'FAILED'))
raise SystemExit(0 if ok else 1)"
# Synth2: the protected effects against the v73 baseline (needs that commit in the clone's history)
# (the reference is the stored hashes since 2026-11-27: tests/protected.sh --update after a deliberate change)
CC="$CC" tests/protected.sh --golden
# O1: the reference paths (the loop optimisations off) must give the same hashes as the default (on): the host runs the C unroll, the pedal's repeat assembly is target only
CC="$CC -DPX_HB_BR1_UNROLL=0 -DPX_ERB_HB_REP=0" tests/protected.sh --golden
echo "== output stage (O2: dsp_out() with the steady-block bypass against the pre-O2 function, bit for bit)"
tests/dsp_out_extract.sh > build/dsp_out_new.inc
$CC -O2 -w -fno-builtin -ffp-contract=off -Ibuild tests/test_dsp_out.c -o build/test_dsp_out
run_summary 1 build/test_dsp_out
echo "== audio quantum (WP7): dsp_out() on 64-frame blocks, and the engine through it at 128 and at 64 frames, bit for bit"
$CC -O2 -w -fno-builtin -ffp-contract=off -Ibuild -DT_FR=64 tests/test_dsp_out.c -o build/test_dsp_out_64
run_summary 1 build/test_dsp_out_64
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine -Ifirmware -Ibuild -DT_FR=128 tests/test_ioq.c firmware/px_math.c -lm -o build/test_ioq_128
$CC -O2 -w -fno-builtin -ffp-contract=off -Iengine -Ifirmware -Ibuild -DT_FR=64 tests/test_ioq.c firmware/px_math.c -lm -o build/test_ioq_64
build/test_ioq_128 build/ioq_tr_128.bin > build/ioq_128.txt
build/test_ioq_64 build/ioq_tr_64.bin > build/ioq_64.txt
if cmp -s build/ioq_128.txt build/ioq_64.txt; then echo "quantum: 10 presets x 3 s through the engine and dsp_out(): the 64-frame output is the 128-frame output, bit for bit"
else echo "quantum: the 64-frame output differs from the 128-frame output"; diff build/ioq_128.txt build/ioq_64.txt; exit 1; fi
run_summary 1 python3 -I tests/cmp_ioq.py build/ioq_tr_128.bin build/ioq_tr_64.bin
run_summary 1 python3 -I tests/test_ioq_sched.py
run_summary 1 python3 -I tools/research/wp7/rtlat.py selftest
echo "== pitch quality harness (PL-1: metrics against the committed baselines, both PX_RUNS settings)"
run_summary 1 python3 -I tests/test_pitch_qa_compare.py
CC="$CC" run_summary 4 tests/pitch_qa.sh
echo "== preset store"
$CC -O1 -Iengine tests/test_store.c engine/px_dsp.c firmware/px_math.c -lm -o build/test_store
run_summary 2 build/test_store
echo "== audio callbacks' order (the output block is its interrupt's, whichever callback the driver calls first)"
$CC -O1 -Wall -Ifirmware tests/test_aorder.c -o build/test_aorder
run_summary 1 build/test_aorder
$CC -O1 -Wall -Ifirmware -DT_FR=64 tests/test_aorder.c -o build/test_aorder_64      # WP7: the same at 64-frame services
run_summary 1 build/test_aorder_64
echo "== E3 per-service timing record (firmware/px_e3.h)"
$CC -O1 -Wall -Wno-unused-function -DOP_WP4_ERB=0 -Ifirmware tests/test_e3.c -o build/test_e3   # (WP8 freeze: ERB is on by default; this test is the layout without it)
run_summary 1 build/test_e3
$CC -O2 -Wall -Ifirmware tests/test_clksel.c -o build/test_clksel   # WP6: the clock selection log (research flag OP_CLKSEL), power cut at every byte, random histories
run_summary 1 build/test_clksel
echo "== E7 read-only diagnostics record (firmware/px_e7.h)"
$CC -O1 -Wall -Wno-unused-function -Ifirmware tests/test_e7.c -o build/test_e7
run_summary 1 build/test_e7
echo "== WP4 contention probe: the experiment's logic (firmware/px_c2probe.h)"
$CC -O1 -Wall -Wno-unused-function -Ifirmware tests/test_c2probe.c -o build/test_c2probe
C2P_WORDS=build/c2words.txt; export C2P_WORDS
run_summary 1 build/test_c2probe
run_summary 1 node tests/test_c2probe_reader.mjs build/c2words.txt
echo "== WP4 contention probe: the workloads own their state; the engine is bit for bit the same beside them (two threads)"
$CC -O2 -fno-builtin -ffp-contract=off -DOP_C2PROBE=1 -Iengine -pthread tests/engine/c2probe_test.c firmware/px_math.c -lm -o build/c2probe_engine
run_summary 1 build/c2probe_engine
echo "== WP4 design B (flag PX_WP4_ERB): POLY OCTAVES' bank on two cores is bit for bit the single-core bank (every split, two threads, helper death)"
$CC -O2 -fno-builtin -ffp-contract=off -DPX_WP4_ERB=1 -Iengine -pthread tests/engine/wp4_erb_test.c firmware/px_math.c -lm -o build/wp4_erb_test
run_summary 1 build/wp4_erb_test
$CC -O1 -fsanitize=thread -fno-builtin -ffp-contract=off -DPX_WP4_ERB=1 -Iengine -pthread tests/engine/wp4_erb_test.c firmware/px_math.c -lm -o build/wp4_erb_tsan 2>/dev/null \
  && run_summary 1 build/wp4_erb_tsan
echo "== WP4 design B: the on-device parity check's logic (flag PX_WP4_CHECK): matches, and sees a tampered output"
$CC -O2 -fno-builtin -ffp-contract=off -DPX_WP4_ERB=1 -DPX_WP4_CHECK=1 -Iengine -pthread tests/engine/wp4_erb_test.c firmware/px_math.c -lm -o build/wp4_erb_chk
run_summary 2 build/wp4_erb_chk
$CC -O2 -fno-builtin -ffp-contract=off -DPX_WP4_ERB=1 -DPX_WP4_CHECK=1 -DPX_WP4_TEST_TAMPER -Iengine -pthread tests/engine/wp4_erb_test.c firmware/px_math.c -lm -o build/wp4_erb_tamper
run_summary 2 build/wp4_erb_tamper
echo "== K6 watchdog capture read-out (firmware/px_k6.h)"
$CC -O1 -Wall -Wno-unused-function -Ifirmware tests/test_k6.c -o build/test_k6
run_summary 1 build/test_k6
echo "== USB audio (the device code and the audio glue against a model of the controller and a computer)"
UAF="-O1 -Wall -Wno-unused-function -Wno-int-to-pointer-cast -Iengine -Ifirmware -Ifirmware/bsp/chip"
$CC $UAF tests/test_usb_audio.c -lm -o build/test_usb_audio
$CC $UAF -DT_REF tests/test_usb_audio.c -lm -o build/test_usb_audio_ref      # the USB device as it was before v42
build/test_usb_audio desc > build/usb_desc_off.txt
build/test_usb_audio_ref > build/usb_desc_ref.txt
if cmp -s build/usb_desc_off.txt build/usb_desc_ref.txt; then echo "USB AUDIO off: the descriptors are the earlier device's, byte for byte"
else echo "USB AUDIO off: the descriptors differ from the earlier device's"; diff build/usb_desc_ref.txt build/usb_desc_off.txt; exit 1; fi
build/test_usb_audio > build/usb_audio.log || { cat build/usb_audio.log; exit 1; }
tail -1 build/usb_audio.log
$CC $UAF -DT_FR=64 tests/test_usb_audio.c -lm -o build/test_usb_audio_64             # WP7: 64-frame blocks into the same rings and bands
build/test_usb_audio_64 > build/usb_audio_64.log || { cat build/usb_audio_64.log; exit 1; }
echo "USB audio at 64-frame blocks: $(tail -1 build/usb_audio_64.log)"
echo "== screen (every page fully drawn)"
mkdir -p build/ui && $CC -O1 -Wall -Wno-unused-function -Iengine -Ifirmware -o build/uisim tests/uisim.c engine/px_dsp.c firmware/px_math.c -lm
build/uisim build/ui > build/ui/log.txt
if grep -q "never drawn" build/ui/log.txt; then grep "never drawn" build/ui/log.txt; echo "screen: FAIL"; exit 1; else echo "screen: $(wc -l < build/ui/log.txt) pages ok (build/ui/*.ppm)"; fi
echo "== MIDI (firmware/px_midi.h: decoder, Control Change map, what the pedal sends, settings, clock)"
for t in midisim midiio; do
  $CC -O1 -Wall -Wno-unused-function -Iengine -Ifirmware -o build/$t tests/$t.c engine/px_dsp.c firmware/px_math.c -lm
  build/$t > build/$t.log || { grep FAIL build/$t.log; exit 1; }
  tail -1 build/$t.log
done
echo "== LED map and the lights driver (LED_PROBE build, issue #8)"
mkdir -p build/lp && $CC -O1 -Wall -Wno-unused-function -Ifirmware -o build/lpsim tests/lpsim.c && build/lpsim build/lp
echo "== button lights in the normal firmware (px_lights.h, issue #8)"
$CC -O1 -Wall -Wno-unused-function -Iengine -Ifirmware -o build/lightsim tests/lightsim.c
build/lightsim > build/lightsim.log || { cat build/lightsim.log; exit 1; }; tail -1 build/lightsim.log
echo "== simulated pedal"
$CC -O1 -Wall -Wno-unused-function -o build/devsim tests/devsim.c
if [ -n "$1" ]; then echo "== packages"; python3 tests/test_pxpkg.py "$1"; fi
echo "== installer"
node tests/test_installer.mjs "$1"
echo "== flasher (tools/flash.mjs)"
node tests/test_flash.mjs
echo "== build entry point (tools/op.mjs)"
node tests/test_op.mjs
echo "== rescue tool (tools/uboot_rescue.py on a simulated UBOOT pedal)"
python3 tests/test_uboot_rescue.py $1
echo "== hosted simulator (tools/sim.mjs)"
node tests/test_sim.mjs
echo "== Bluetooth test image sources (third_party/jieli-ble)"
node tests/test_ble_sources.mjs
echo "== Bluetooth test image status codes"
$CC -O1 -Wall -Wno-unused-function -o build/ble_status tests/test_ble_status.c && build/ble_status
$CC -O1 -Wall -Wno-unused-function -o build/ble_vm tests/test_ble_vm.c && build/ble_vm
echo "== Chocolate Plus files (tools/chocolate/fcp.py)"
python3 tests/test_fcp.py
echo "== pedal skin input"
node tests/test_pedal_input.mjs
echo "== simulated sound"
node tests/test_audio.mjs
echo "== editor"
$CC -O1 -Wall -Wno-unused-function -o build/edsim tests/edsim.c engine/px_dsp.c firmware/px_math.c -lm
node tests/test_editor.mjs
node tests/test_ping.mjs
node tests/test_editor_logic.mjs
echo "== log channel (tools/op.mjs log)"
$CC -O1 -Wall -Wno-unused-function -DOP_BLE_TEST=1 -o build/edsim_diag tests/edsim.c engine/px_dsp.c firmware/px_math.c -lm
node tests/test_log.mjs
if node -e "require('playwright')" 2>/dev/null; then echo "== page"; node tests/browser/test_page.mjs build/page; echo "== editor page"; node tests/browser/test_editor_page.mjs build/editor; echo "== pedal skin"; node tests/browser/test_pedal_page.mjs build/pedal; echo "== pedal sound"; node tests/browser/test_audio_page.mjs build/audio; else echo "(Playwright not installed: page tests skipped)"; fi
exit "$status"
