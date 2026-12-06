#!/bin/sh
# WP4 acceptance: one physical cold start. Waits for the owner to power-cycle the pedal (the MIDI port vanishes and returns), then runs the
# post-boot checks: second core, state/preset hash, reamp stimulus, preset 18 for a short soak, late/fault counters.
#   sh tools/research/wp4/coldstart.sh OUTDIR LABEL STIM.wav [WAIT_SECONDS_FOR_VANISH]
set -u
OUT=${1:?usage: coldstart.sh OUTDIR LABEL STIM.wav [wait]}; L=${2:?}; STIM=${3:?}; W=${4:-900}
mkdir -p "$OUT"; export E3_LOGDIR="$OUT/e3logs"
node tools/research/wp4/portwatch.mjs "$W" > "$OUT/$L-portwatch.txt" 2>&1; rc=$?
cat "$OUT/$L-portwatch.txt"; [ $rc -eq 0 ] || { echo "COLD START NOT SEEN ($L) rc=$rc"; exit 20; }
sleep 6
node tools/research/c2probe/c2ping.mjs > "$OUT/$L-ping.txt" 2>&1 || { sleep 8; node tools/research/c2probe/c2ping.mjs > "$OUT/$L-ping.txt" 2>&1 || { echo "NO SECOND CORE / NO PEDAL AFTER COLD START $L"; cat "$OUT/$L-ping.txt"; exit 21; }; }
cat "$OUT/$L-ping.txt"
node tools/research/wp4/state.mjs "$OUT/$L-state.json" 2>&1 | tail -1
node tools/research/wp4/reamp.mjs on > "$OUT/$L-reamp.txt" 2>&1 || { echo "REAMP FAILED $L"; exit 22; }
ffmpeg -hide_banner -loglevel error -stream_loop -1 -re -i "$STIM" -t 120 -f audiotoolbox -audio_device_index 3 - > "$OUT/$L-play.log" 2>&1 &
PLAY=$!; sleep 5
node tools/research/e3/e3dump.mjs "$L-p18" --seconds 60 --poll 1 --presets 18 --dwell 60 --settle 3 > "$OUT/$L-p18.txt" 2>&1 || echo "E3 READ FAILED $L"
kill $PLAY 2>/dev/null; wait $PLAY 2>/dev/null
node tools/research/c2probe/c2ping.mjs >> "$OUT/$L-ping.txt" 2>&1
tail -25 "$OUT/$L-p18.txt"; echo "== $L done"
