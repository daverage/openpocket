#!/bin/sh
# WP9 hardware stage (needs the owner's flash approval): flash an image, check the second core, then timing (twin images) and/or captures.
#   sh tools/research/wp9/stage.sh OUT LABEL DIRNAME NUM STIMDIR TIME(0/1) CAP(0/1)
set -u
OUT=${1:?}; L=${2:?}; D=${3:?}; N=${4:?}; ST=${5:?}; TM=${6:-0}; CP=${7:-0}
mkdir -p "$OUT"
node tools/op.mjs flash --confirm-flash --package docs/firmware/$D/BlackBox_$N.fwsc --manifest docs/firmware/$D/manifest.json > "$OUT/$L-flash.log" 2>&1 || { echo "FLASH FAILED $L"; exit 10; }
sleep 25
node tools/research/c2probe/c2ping.mjs > "$OUT/$L-ping-start.txt" 2>&1 || { sleep 10; node tools/research/c2probe/c2ping.mjs > "$OUT/$L-ping-start.txt" 2>&1 || { echo "NO SECOND CORE / NO PEDAL $L"; exit 11; }; }
cat "$OUT/$L-ping-start.txt"
node tools/research/wp4/state.mjs "$OUT/$L-state.json" 2>&1 | cut -c1-200
[ "$TM" = 1 ] && sh tools/research/wp9/hwtime.sh "$OUT" "$L" 60 > "$OUT/$L-time.txt" 2>&1; tail -2 "$OUT/$L-time.txt" 2>/dev/null | cut -c1-200
[ "$CP" = 1 ] && sh tools/research/wp9/hwcap.sh "$OUT" "$L" "$ST" > "$OUT/$L-cap.txt" 2>&1; tail -2 "$OUT/$L-cap.txt" 2>/dev/null | cut -c1-200
node tools/research/wp4/state.mjs "$OUT/$L-state-end.json" 2>&1 | cut -c1-200
echo "STAGE DONE $L"
