#!/bin/sh
# WP4 acceptance soak: preset 18 (Poly Octaves, two-core path) with the reamp guitar loop for SECONDS, E3 snapshots every POLL s.
#   sh tools/research/wp4/soak.sh OUTDIR LABEL STIM.wav SECONDS POLL
set -u
OUT=${1:?}; L=${2:?}; STIM=${3:?}; S=${4:?}; P=${5:-2}
mkdir -p "$OUT"; export E3_LOGDIR="$OUT/e3logs"
node tools/research/c2probe/c2ping.mjs > "$OUT/$L-ping-start.txt" 2>&1 || { echo "NO SECOND CORE $L"; exit 21; }
node tools/research/wp4/reamp.mjs on > "$OUT/$L-reamp.txt" 2>&1 || { echo "REAMP FAILED $L"; exit 22; }
ffmpeg -hide_banner -loglevel error -stream_loop -1 -re -i "$STIM" -t $((S + 60)) -f audiotoolbox -audio_device_index 3 - > "$OUT/$L-play.log" 2>&1 &
PLAY=$!; sleep 6
date -u +"start %FT%TZ" > "$OUT/$L-times.txt"
node tools/research/e3/e3dump.mjs "$L" --seconds "$S" --poll "$P" --presets 18 --dwell "$S" --settle 3 > "$OUT/$L.txt" 2>&1; rc=$?
date -u +"end %FT%TZ rc=$rc" >> "$OUT/$L-times.txt"
kill $PLAY 2>/dev/null; wait $PLAY 2>/dev/null
node tools/research/c2probe/c2ping.mjs > "$OUT/$L-ping-end.txt" 2>&1
echo "== $L done rc=$rc"
