#!/bin/sh
# NOTE the E3 maxima are cumulative since boot: the order is light to heavy and the per-config figures are taken from the log's per-window values.
# WP9 service timing on an -DOP_E3 image (already flashed): LOWEST OCTAVE HQ in the RAM copy of slot 18 (all its other blocks on = the heavy case), at several RANGEs; slot 18 as stored for reference
#   sh tools/research/wp9/hwtime.sh OUTDIR LABEL [SECONDS]
set -u
OUT=${1:?}; L=${2:?}; S=${3:-60}; mkdir -p "$OUT"; export E3_LOGDIR="$OUT/e3logs"
node tools/research/wp4/reamp.mjs on > "$OUT/$L-reamp.txt" 2>&1 || { echo "REAMP FAILED"; exit 12; }
ffmpeg -hide_banner -loglevel error -stream_loop -1 -re -i assets/loops/chords.wav -t 900 -f audiotoolbox -audio_device_index 3 - > "$OUT/$L-play.log" 2>&1 &
P=$!; sleep 4
run() {   # NAME slot-setup-args...
  N=$1; shift
  if [ "$1" = ref ]; then node tools/research/wp4/setp.mjs 18 > "$OUT/$L-$N-set.txt" 2>&1; else node tools/research/wp9/lowset.mjs "$@" > "$OUT/$L-$N-set.txt" 2>&1; fi || { echo "SET FAILED $N"; kill $P; exit 1; }
  sleep 3
  node tools/research/e3/e3dump.mjs "$L-$N" --seconds "$S" --poll 2 > "$OUT/$L-$N-e3.txt" 2>&1 || { echo "E3 FAILED $N"; kill $P; exit 13; }
  echo "== $L $N"; grep -E "^blocks|C1_RUN|C0_ENC|C0_GAP" "$OUT/$L-$N-e3.txt" | tail -4 | cut -c1-200
}
run lowsolo-r0 2 0 solo
run low18-r0 18 0
run low18-r1 18 1
run low18-r25 18 25
run low18-r50 18 50
run low18-r100 18 100
run ref18 ref
kill $P 2>/dev/null; wait $P 2>/dev/null
node tools/research/wp4/reamp.mjs off >> "$OUT/$L-reamp.txt" 2>&1
node tools/research/c2probe/c2ping.mjs
echo "HWTIME DONE $L"
