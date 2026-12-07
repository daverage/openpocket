#!/bin/sh
# WP9 hardware captures through the USB reamp (RAM-only presets; the image is already flashed). Left = effects, right = dry (aligned in analysis from the dry channel).
#   sh tools/research/wp9/hwcap.sh OUTDIR LABEL STIMDIR [QUICK]
set -u
OUT=${1:?}; L=${2:?}; ST=${3:?}; mkdir -p "$OUT"
REC=${SDREC:-$HOME/.claude/jobs/081cab64/tmp/wp8/sdrec.py}
node tools/research/wp4/reamp.mjs on > "$OUT/$L-reamp.txt" 2>&1 || { echo "REAMP FAILED"; exit 12; }
one() {   # NAME STIM RANGE SECONDS
  node tools/research/wp9/lowset.mjs 2 "$3" solo > "$OUT/$L-$1-set.txt" 2>&1 || { echo "SET FAILED $1"; exit 1; }
  python3 -I "$REC" "$OUT/$L-$1.wav" "$(( $4 + 5 ))" >> "$OUT/$L-rec.txt" 2>&1 &
  R=$!; sleep 2
  ffmpeg -hide_banner -loglevel error -re -i "$2" -f audiotoolbox -audio_device_index 3 - > "$OUT/$L-$1-play.log" 2>&1
  wait $R; echo "captured $L-$1"
}
for R in 0 1 25 50 100; do one notes-r$R "$ST/notes.wav" $R 31; [ "${4:-}" = QUICK ] && [ $R = 1 ] && break; done
one dyads-r0 "$ST/dyads.wav" 0 36
one gs-r0 "$ST/gs.wav" 0 80
node tools/research/wp4/reamp.mjs off >> "$OUT/$L-reamp.txt" 2>&1
node tools/research/c2probe/c2ping.mjs
echo "HWCAP DONE $L"
