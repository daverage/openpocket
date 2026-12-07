#!/bin/sh
# WP7 hardware comparison (docs/research/WP7-AUDIO-SCHEDULING.md section 8): the 128-frame release quantum (the qualified E3 image 1007) against the 64-frame candidate (1034, OP_IOQ=64),
# A B A B, same clock (360, the boot loader's), same voltage, same stimulus, a fresh flash (= a cold start of the image) per state. NEVER RUN WITHOUT THE OWNER'S APPROVAL OF THE FLASH.
# Per state: c2ping (second core must be up), USB reamp on, the looped guitar stimulus, e3dump over presets 18 (Poly Octaves), 8 (Poly Fuzz), 28 (Ziggy), 2 (Studio Clean), 90 s each; then
# the reamp's parity capture of presets 28 and 2 (CAP=1); then reamp off and the analogue round trip (rt7.mjs; needs the rig cabled, RT=1). Stops at the first failure; never restores 1006 by itself.
#   sh tools/research/wp7/abba7.sh OUTDIR STIM.wav [E3DIR] [IOQDIR]      (E3DIR holds BlackBox_1007 + manifest.json, IOQDIR BlackBox_1034 + manifest.json; built by node tools/op.mjs package-e3 / package-ioq)
#   SKIP=label,..  NOFLASH=label (measure the image already running)  CAP=0  RT=0
set -u
OUT=${1:?usage: abba7.sh OUTDIR STIM.wav [E3DIR] [IOQDIR]}; STIM=${2:?}
E3=${3:-docs/firmware/e3}; IQ=${4:-docs/firmware/ioq}
mkdir -p "$OUT"; export E3_LOGDIR="$OUT/e3logs"
state() {   # LABEL PACKAGE MANIFEST
  L=$1
  case ",${SKIP:-}," in *",$L,"*) echo "== $L skipped"; return;; esac
  if [ "${NOFLASH:-}" = "$L" ]; then echo "== $L: already flashed, measuring only"; else
  echo "== $L: flash $2" ; date -u
  node tools/op.mjs flash --confirm-flash --package "$2" --manifest "$3" > "$OUT/$L-flash.log" 2>&1 || { echo "FLASH FAILED $L"; exit 10; }
  sleep 12; fi
  node tools/research/c2probe/c2ping.mjs > "$OUT/$L-ping.txt" 2>&1 || { sleep 10; node tools/research/c2probe/c2ping.mjs > "$OUT/$L-ping.txt" 2>&1 || { echo "NO SECOND CORE / NO PEDAL $L"; cat "$OUT/$L-ping.txt"; exit 11; }; }
  cat "$OUT/$L-ping.txt"
  node tools/research/wp4/reamp.mjs on > "$OUT/$L-reamp.txt" 2>&1 || { echo "REAMP FAILED $L"; exit 12; }
  ffmpeg -hide_banner -loglevel error -stream_loop -1 -re -i "$STIM" -t 600 -f audiotoolbox -audio_device_index 3 - > "$OUT/$L-play.log" 2>&1 &
  PLAY=$!
  sleep 6
  node tools/research/e3/e3dump.mjs "$L" --seconds 370 --poll 2 --presets 18,8,28,2 --dwell 90 --settle 3 > "$OUT/$L-e3.txt" 2>&1 || { echo "E3 READ FAILED $L"; kill $PLAY; exit 13; }
  kill $PLAY 2>/dev/null; wait $PLAY 2>/dev/null
  if [ "${CAP:-1}" = 1 ]; then
    for SL in 28 2; do STIM="$STIM" sh tools/research/wp4/capture.sh "$OUT/cap" "$L-p$SL" 20 $SL > "$OUT/$L-cap$SL.txt" 2>&1 || echo "capture $SL failed (not fatal)"; done
  fi
  node tools/research/wp4/reamp.mjs off >> "$OUT/$L-reamp.txt" 2>&1
  if [ "${RT:-1}" = 1 ]; then node tools/research/wp7/rt7.mjs "$OUT/rt" "$L" > "$OUT/$L-rt.log" 2>&1 || echo "round trip failed $L (see $OUT/$L-rt.log)"; cat "$OUT/$L-rt.log"; fi
  node tools/research/c2probe/c2ping.mjs >> "$OUT/$L-ping.txt" 2>&1
  echo "== $L done"; date -u
}
state A1-1007 $E3/BlackBox_1007.fwsc $E3/manifest.json
state B1-1034 $IQ/BlackBox_1034.fwsc $IQ/manifest.json
state A2-1007 $E3/BlackBox_1007.fwsc $E3/manifest.json
state B2-1034 $IQ/BlackBox_1034.fwsc $IQ/manifest.json
echo "ALL STATES DONE"
