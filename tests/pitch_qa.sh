#!/bin/sh
# OpenPocket PL-1: the pitch-quality regression harness (tests/pitch_qa/pitch_qa.c) against a baseline. Host only, about 10 s.
#   tests/pitch_qa.sh                  this tree against the committed baselines tests/engine/pitch_qa_baseline*.json, at both
#                                      PX_RUNS settings (the pedal's, and the Bluetooth image's PX_RUNS=0); two runs must be byte-identical
#   tests/pitch_qa.sh REF              this tree against commit REF's engine (REF = any git revision: a hash, a branch, HEAD~3),
#                                      same harness source on both sides, so a firmware revision that predates the harness can be judged too
#   tests/pitch_qa.sh --update         rewrite the committed baselines from this tree (only after a change that was meant)
# Extra arguments after "--" go to tests/pitch_qa/pitch_qa_compare.py, e.g.
#   tests/pitch_qa.sh HEAD -- --bit-exact                       (PL-2 / PS-3: the output must not change at all)
#   tests/pitch_qa.sh HEAD -- --tol 'lowest_hq*/dy_E2B2_unw_db=40' --config 'lowest*'
#   tests/pitch_qa.sh HEAD -- --perf-tol 10                     (fail if the host time per block is >10 % worse; a proxy only)
# Environment: RUNS="1 0" (the PX_RUNS values), CC, QA_LOOPS (the loops directory), PERF_REPEATS (host-time repeats, default 3).
# Built as the pedal builds the engine (-fno-builtin -ffp-contract=off, firmware/px_math.c). Writes to build/pitch_qa.d. Exit 0: no regression.
# Hashes are only comparable between builds by the same compiler; the committed baselines record theirs (see the compare tool).
set -e
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
RUNS="${RUNS:-1 0}"
LOOPS="${QA_LOOPS:-assets/loops}"
PERF_REPEATS="${PERF_REPEATS:-3}"
B=build/pitch_qa.d
mkdir -p "$B" build
MODE=check; REF=
case "${1:-}" in
  ""|--) MODE=check ;;
  --update) MODE=update; shift ;;
  --baseline) MODE=check; shift ;;
  -h|--help) sed -n 2,14p "$0"; exit 0 ;;
  *) MODE=ref; REF="$1"; shift ;;
esac
[ "${1:-}" = "--" ] && shift
CMP_ARGS="$*"
baseline() { if [ "$1" = 1 ]; then echo tests/engine/pitch_qa_baseline.json; else echo "tests/engine/pitch_qa_baseline_runs$1.json"; fi; }
# build_run ENGINE_DIR MATH_C RUNS TAG [perf]: build the harness against that engine and run it twice (determinism), results $B/TAG.json
build_run() {
  eng=$1; mth=$2; runs=$3; tag=$4; perf=$5
  $CC -O2 -w -fno-builtin -ffp-contract=off -DPX_RUNS="$runs" -I"$eng" tests/pitch_qa/pitch_qa.c "$mth" -lm -o "$B/$tag" || { echo "pitch_qa: the harness does not build against $eng (a revision without the engine symbols it uses?)"; return 2; }
  "$B/$tag" --loops "$LOOPS" --out "$B/$tag.json" ${perf:+--perf "$B/$tag.perf.json"}
  "$B/$tag" --loops "$LOOPS" --out "$B/$tag.2.json"
  if ! cmp -s "$B/$tag.json" "$B/$tag.2.json"; then echo "pitch_qa: NOT DETERMINISTIC ($tag): two runs differ"; diff "$B/$tag.json" "$B/$tag.2.json" | head -6; return 1; fi
}
rc=0
if [ "$MODE" = update ]; then
  for r in $RUNS; do
    build_run engine firmware/px_math.c "$r" "new$r" || exit 1
    cp "$B/new$r.json" "$(baseline "$r")"; echo "pitch_qa: $(baseline "$r") rewritten from this tree (PX_RUNS=$r, $(wc -c < "$B/new$r.json") bytes)"
  done
  exit 0
fi
if [ "$MODE" = ref ]; then
  git rev-parse --verify -q "$REF^{commit}" > /dev/null || { echo "pitch_qa: $REF is not a commit"; exit 2; }
  rm -rf "$B/ref"; mkdir -p "$B/ref"
  git archive "$REF" engine firmware/px_math.c | tar -x -C "$B/ref"
fi
for r in $RUNS; do
  echo "== pitch_qa PX_RUNS=$r"
  if [ "$MODE" = ref ]; then perf=perf; else perf=; fi      # host time only where there is a same-machine reference to compare with
  build_run engine firmware/px_math.c "$r" "new$r" $perf || { rc=1; continue; }
  if [ "$MODE" = ref ]; then
    build_run "$B/ref/engine" "$B/ref/firmware/px_math.c" "$r" "ref$r" perf || { rc=1; continue; }
    base="$B/ref$r.json"; pbl="$B/ref$r.perf.json"; pcl="$B/new$r.perf.json"
    # host time is noisy: alternate extra perf-only runs of both sides and let the compare tool take the minimum per config
    i=1; while [ "$i" -lt "$PERF_REPEATS" ]; do
      "$B/ref$r" --loops "$LOOPS" --perf-only --perf "$B/ref$r.perf$i.json"; "$B/new$r" --loops "$LOOPS" --perf-only --perf "$B/new$r.perf$i.json"
      pbl="$pbl,$B/ref$r.perf$i.json"; pcl="$pcl,$B/new$r.perf$i.json"; i=$((i + 1))
    done
    pb="--perf-base $pbl --perf-cand $pcl"
  else
    base=$(baseline "$r"); pb=""
    [ -f "$base" ] || { echo "pitch_qa: no baseline $base (tests/pitch_qa.sh --update)"; rc=1; continue; }
  fi
  # shellcheck disable=SC2086
  python3 -I tests/pitch_qa/pitch_qa_compare.py "$base" "$B/new$r.json" $pb $CMP_ARGS || { c=$?; [ "$c" -gt "$rc" ] && rc=$c; }
done
exit $rc
