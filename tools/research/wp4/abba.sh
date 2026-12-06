#!/bin/sh
# WP4 hardware comparison (docs/research/WP4-IMPLEMENTATION.md section 7): A-B-B-A, E3 baseline 1007 against E3 + WP4 1018, the same looped guitar stimulus
# (assets/loops, played into the pedal over USB reamp, RAM only), the same presets, a fresh flash (= cold start) per state.
# Per state: Poly Octaves (18) 10 minutes on a fresh boot (the worst-window figures are then its own), then Poly Fuzz (8), Ziggy (28), Studio Clean (2) 2 minutes each.
# Stops at the first failure (a flash that does not come back, a lost pedal): it does not go on flashing. Never restores 1006 by itself.
#   sh tools/research/wp4/abba.sh OUTDIR STIM.wav
set -u
OUT=${1:?usage: abba.sh OUTDIR STIM.wav}; STIM=${2:?}
mkdir -p "$OUT"; export E3_LOGDIR="$OUT/e3logs"
E3=docs/firmware/e3; W4=docs/firmware/wp4
state() {   # LABEL PACKAGE MANIFEST
  L=$1
  echo "== $L: flash $2" ; date -u
  node tools/op.mjs flash --confirm-flash --package "$2" --manifest "$3" > "$OUT/$L-flash.log" 2>&1 || { echo "FLASH FAILED $L"; exit 10; }
  sleep 12
  node tools/research/c2probe/c2ping.mjs > "$OUT/$L-ping.txt" 2>&1 || { sleep 10; node tools/research/c2probe/c2ping.mjs > "$OUT/$L-ping.txt" 2>&1 || { echo "NO SECOND CORE / NO PEDAL $L"; cat "$OUT/$L-ping.txt"; exit 11; }; }
  cat "$OUT/$L-ping.txt"
  node tools/research/wp4/reamp.mjs on > "$OUT/$L-reamp.txt" 2>&1 || { echo "REAMP FAILED $L"; exit 12; }
  ffmpeg -hide_banner -loglevel error -stream_loop -1 -re -i "$STIM" -t 1150 -f audiotoolbox -audio_device_index 3 - > "$OUT/$L-play.log" 2>&1 &
  PLAY=$!
  sleep 6
  node tools/research/e3/e3dump.mjs "$L-p18" --seconds 600 --poll 1 --presets 18 --dwell 600 --settle 3 > "$OUT/$L-p18.txt" 2>&1 || { echo "E3 READ FAILED $L p18"; kill $PLAY; exit 13; }
  node tools/research/e3/e3dump.mjs "$L-reg" --seconds 370 --poll 2 --presets 8,28,2 --dwell 120 --settle 3 > "$OUT/$L-reg.txt" 2>&1 || { echo "E3 READ FAILED $L reg"; kill $PLAY; exit 14; }
  kill $PLAY 2>/dev/null; wait $PLAY 2>/dev/null
  node tools/research/c2probe/c2ping.mjs >> "$OUT/$L-ping.txt" 2>&1
  echo "== $L done"; date -u
}
state A1-1007 $E3/BlackBox_1007.fwsc $E3/manifest.json
state B1-1018 $W4/BlackBox_1018.fwsc $W4/manifest.json
state B2-1018 $W4/BlackBox_1018.fwsc $W4/manifest.json
state A2-1007 $E3/BlackBox_1007.fwsc $E3/manifest.json
echo "ALL STATES DONE"
