#!/bin/sh
# Records the pedal's USB output (reamp: effects left, dry right) while the reamp loop plays, for the by-ear / null comparison.
#   sh tools/research/wp4/capture.sh OUTDIR LABEL SECONDS SLOT [block what k v]...      (RAM-only settings; reamp must be on)
set -u
OUT=${1:?}; L=${2:?}; S=${3:?}; SLOT=${4:?}; shift 4
STIM=${STIM:?set STIM=stim.wav}
mkdir -p "$OUT"
node tools/research/wp4/setp.mjs "$SLOT" "$@" > "$OUT/$L-set.txt" 2>&1 || { echo "SET FAILED $L"; exit 1; }
ffmpeg -hide_banner -loglevel error -re -i "$STIM" -t $((S + 4)) -f audiotoolbox -audio_device_index 3 - > "$OUT/$L-play.log" 2>&1 &
PLAY=$!; sleep 2
ffmpeg -hide_banner -loglevel error -y -f avfoundation -i ":1" -t "$S" -c:a pcm_s24le "$OUT/$L.wav" > "$OUT/$L-rec.log" 2>&1
kill $PLAY 2>/dev/null; wait $PLAY 2>/dev/null
ls -l "$OUT/$L.wav" | awk '{print $5, $9}'
