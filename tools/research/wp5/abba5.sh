#!/bin/sh
# WP5 hardware comparison (docs/research/WP5-BLOCK-OVERHEAD.md): per-block overhead split + -O3 / fw -O2 / WP4 combination against E3 / WP4 baselines.
# Same looped guitar stimulus (assets/loops, played into the pedal over USB reamp, RAM only), same presets, a fresh flash (= cold start) per state.
# Per state: presets 18 (Poly Octaves), 8 (Poly Fuzz), 28 (Ziggy), 2 (Studio Clean), ~90 s each, one e3dump run, so the worst-window figures are since that boot.
# Stops at the first failure (a flash that does not come back, a lost pedal). Never restores 1006 by itself.
#   sh tools/research/wp5/abba5.sh OUTDIR STIM.wav [BASELINE_DIR_E3] [BASELINE_DIR_WP4]   (baseline dirs hold BlackBox_1007 / _1018 + manifest.json)
set -u
OUT=${1:?usage: abba5.sh OUTDIR STIM.wav [E3DIR] [WP4DIR]}; STIM=${2:?}
E3=${3:-docs/firmware/e3}; W4=${4:-docs/firmware/wp4}
mkdir -p "$OUT"; export E3_LOGDIR="$OUT/e3logs"
state() {   # LABEL PACKAGE MANIFEST
  L=$1
  case ",${SKIP:-}," in *",$L,"*) echo "== $L skipped"; return;; esac
  if [ "${NOFLASH:-}" = "$L" ]; then echo "== $L: already flashed, measuring only"; else   # NOFLASH=LABEL: measure the image the pedal already runs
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
  if [ "${CAP:-0}" = 1 ]; then   # parity capture (Ziggy 28, Studio Clean 2; the two presets that repeat on USB reamp), compared afterwards with ab_audio.py
    for SL in 28 2; do STIM="$STIM" sh tools/research/wp4/capture.sh "$OUT/cap" "$L-p$SL" 20 $SL > "$OUT/$L-cap$SL.txt" 2>&1 || echo "capture $SL failed (not fatal)"; done
  fi
  node tools/research/c2probe/c2ping.mjs >> "$OUT/$L-ping.txt" 2>&1
  echo "== $L done"; date -u
}
W=docs/firmware
CAP=1 state A1-1007    $E3/BlackBox_1007.fwsc $E3/manifest.json
state S-1032     $W/wp5split/BlackBox_1032.fwsc $W/wp5split/manifest.json
CAP=1 state O3a-1030   $W/wp5o3/BlackBox_1030.fwsc $W/wp5o3/manifest.json
CAP=1 state FO2-1031   $W/wp5fo2/BlackBox_1031.fwsc $W/wp5fo2/manifest.json
CAP=1 state A2-1007    $E3/BlackBox_1007.fwsc $E3/manifest.json
state O3b-1030   $W/wp5o3/BlackBox_1030.fwsc $W/wp5o3/manifest.json
state B1-1018    $W4/BlackBox_1018.fwsc $W4/manifest.json
state O3W4-1033  $W/wp5o3wp4/BlackBox_1033.fwsc $W/wp5o3wp4/manifest.json
state B2-1018    $W4/BlackBox_1018.fwsc $W4/manifest.json
echo "ALL STATES DONE"
