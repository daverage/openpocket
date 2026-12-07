#!/bin/sh
# WP9 production-flag stage (needs the owner's flash approval): flash a production image, then a stability soak with LOWEST OCTAVE HQ in the full slot 18 chain and one notes capture.
#   sh tools/research/wp9/soak.sh OUT LABEL DIRNAME NUM STIMDIR SOAKSECONDS RANGESECONDS
set -u
OUT=${1:?}; L=${2:?}; D=${3:?}; N=${4:?}; ST=${5:?}; SK=${6:-600}; RS=${7:-120}
REC=${SDREC:-$HOME/.claude/jobs/081cab64/tmp/wp8/sdrec.py}
mkdir -p "$OUT"
node tools/op.mjs flash --confirm-flash --package docs/firmware/$D/BlackBox_$N.fwsc --manifest docs/firmware/$D/manifest.json > "$OUT/$L-flash.log" 2>&1 || { echo "FLASH FAILED $L"; exit 10; }
sleep 25
node tools/research/c2probe/c2ping.mjs > "$OUT/$L-ping-start.txt" 2>&1 || { sleep 10; node tools/research/c2probe/c2ping.mjs > "$OUT/$L-ping-start.txt" 2>&1 || { echo "NO SECOND CORE $L"; exit 11; }; }
cat "$OUT/$L-ping-start.txt"
node tools/research/wp4/state.mjs "$OUT/$L-state.json" 2>&1 | cut -c1-200
node tools/research/wp4/reamp.mjs on > "$OUT/$L-reamp.txt" 2>&1 || { echo "REAMP FAILED"; exit 12; }
ffmpeg -hide_banner -loglevel error -stream_loop -1 -re -i assets/loops/chords.wav -t $(( SK + 3 * RS + 60 )) -f audiotoolbox -audio_device_index 3 - > "$OUT/$L-play.log" 2>&1 &
P=$!; sleep 4
node tools/research/wp9/lowset.mjs 18 0 > "$OUT/$L-soak-set.txt" 2>&1 || { echo "SET FAILED"; kill $P; exit 1; }
sleep 2
node tools/research/wp8/shedwatch.mjs --seconds $SK > "$OUT/$L-soak-r0.txt" 2>&1; tail -3 "$OUT/$L-soak-r0.txt" | cut -c1-220
for R in 1 50 100; do
  node tools/research/wp9/lowset.mjs 18 $R > "$OUT/$L-soak-r$R-set.txt" 2>&1; sleep 2
  node tools/research/wp8/shedwatch.mjs --seconds $RS > "$OUT/$L-soak-r$R.txt" 2>&1; echo "== range $R"; tail -2 "$OUT/$L-soak-r$R.txt" | cut -c1-220
done
kill $P 2>/dev/null; wait $P 2>/dev/null
# one notes capture at RANGE 0 on the production image
node tools/research/wp9/lowset.mjs 2 0 solo > "$OUT/$L-notes-r0-set.txt" 2>&1
python3 -I "$REC" "$OUT/$L-notes-r0.wav" 36 >> "$OUT/$L-rec.txt" 2>&1 &
R=$!; sleep 2
ffmpeg -hide_banner -loglevel error -re -i "$ST/notes.wav" -f audiotoolbox -audio_device_index 3 - > "$OUT/$L-notes-r0-play.log" 2>&1
wait $R
node tools/research/wp4/reamp.mjs off >> "$OUT/$L-reamp.txt" 2>&1
node tools/research/c2probe/c2ping.mjs
node tools/research/wp4/state.mjs "$OUT/$L-state-end.json" 2>&1 | cut -c1-200
echo "SOAK DONE $L"
