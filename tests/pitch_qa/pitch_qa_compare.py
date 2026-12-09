#!/usr/bin/env python3
"""OpenPocket PL-1: compare two pitch_qa JSON documents (baseline vs candidate), direction-aware.

    pitch_qa_compare.py BASELINE.json CANDIDATE.json [options]

Exit status: 0 = no regression, 1 = at least one regression (or a bit-exact failure), 2 = the two files cannot be compared
(different harness parameters, unreadable file, missing configs).

Each metric has a direction, taken from its name (see RULES): "lower is better" (unwanted octave, warble, onset time, alias...),
"higher is better" (wanted-octave preservation, chord share on the shifted partials), "both" (a level: any move beyond the
tolerance is reported), "upper" (a peak: only an increase is bad) or an absolute figure (pitch error, judged on |value|).
The default tolerance is the PL-1 one: no metric worse than the baseline by more than 0.5 dB / 1 ms / 5 % (1 cent for pitch error).
A candidate that is better, or worse by less than the tolerance, passes.

Loop hashes (loop_*_hash) are an FNV-1a of the output floats. They are compared exactly, but a hash is only comparable between
two builds by the same compiler (the last bits of libm-free float code still differ between compilers): with different
"compiler" fields the hashes are listed as not comparable and never fail, except that --bit-exact then refuses to run (exit 2).
By default a changed hash is reported, not failed: a sound-changing task changes it on purpose. --bit-exact makes every hash and
every metric of the selected configs (--bit-exact GLOB[,GLOB], default all) a hard requirement: that is the PL-2 / PS-3 "non-upshift
bypass" criterion. Configs outside the selection are still judged by the tolerances; add --config to leave them out altogether.

RAM figures (the "ram" object) may not grow: engine_bytes, erb_state_bytes, ps_ring_bytes (data RAM) and erb_tables_bytes (flash)
are failures when larger, unless --allow-ram-growth.

Options:
    --tol GLOB=VALUE[%]   override the tolerance of the metrics whose "config/metric" matches GLOB (fnmatch). VALUE is in the
                          metric's own unit (dB, ms, cents, percentage points); with a trailing % it is relative to the baseline
                          value. Repeatable; the first match wins; e.g.  --tol 'lowest_hq*/dy_E2B2_unw_db=40'
    --ignore GLOB         leave out the metrics (or whole configs: GLOB/*) that match
    --config GLOB         only the configs whose name matches (repeatable)
    --perf-base F --perf-cand F   also compare two perf files (host ns per block; informational, never fails unless --perf-tol)
                          (each may be a comma-separated list of files from repeated runs: the minimum per config and statistic is used)
    --perf-tol PCT        fail when a config's perf mean or p99 is more than PCT % slower than the baseline's. Host time is a proxy:
                          with tests/pitch_qa.sh REF (3 alternating repeats, per-block minima) two builds of identical code
                          differ by <= 1.5 % in mean and <= 6 % in p99 (measured on 19 configs); max is not meaningful
    -v                    list improvements and unchanged-but-noted items too
    --json FILE           write the full result as JSON
"""
import argparse, fnmatch, json, math, re, sys

NEVER = 9000.0          # onset / release metrics report 9999 when the event never happened
FLOOR_DB = -120.0       # levels below this are numerical dust (silence_peak_db sits near -200 dB): compared as -120

# name pattern -> (kind, default tolerance, tolerance is relative?)
#   lower: smaller is better; higher: larger is better; both: any move counts; upper: only an increase counts;
#   abs: judged on |value| (pitch error), smaller is better
RULES = [
    (r"_hash$",                                   ("hash", 0.0, False)),
    (r"(^|_)pitch_err_cents$",                    ("abs", 1.0, False)),
    (r"^loop_.*_peak_db$",                        ("upper", 0.5, False)),
    (r"^(loop_.*_level_db|level_db|hi_level_db|up_level_db|up_chord_level_db|chord_level_db)$", ("both", 0.5, False)),
    (r"(^|_)am_pct$",                             ("lower", 0.05, True)),
    (r"(^|_)(onset|release|on|new|old)_ms$",      ("lower", 1.0, False)),
    (r"^dy_.*_unw_db$",                           ("lower", 0.5, False)),
    (r"^dy_.*_pres_db$",                          ("higher", 0.5, False)),
    (r"^(hum_db|silence_peak_db|hf_db|offcomb_db|alias_db)$", ("lower", 0.5, False)),
    (r"^chord_on_pct$",                           ("higher", 0.05, True)),
    (r"^chord_(orig|spur)_pct$",                  ("lower", 0.05, True)),
]
RULES = [(re.compile(p), v) for p, v in RULES]
RAM_KEYS = ("engine_bytes", "erb_state_bytes", "ps_ring_bytes", "erb_tables_bytes")
HEADER_KEYS = ("sr", "block", "max_block", "px_runs")      # a baseline from a different build parameter is not comparable


def classify(metric):
    for rx, spec in RULES:
        if rx.search(metric):
            return spec
    return None


def load(path):
    with open(path) as f:
        return json.load(f)


def num(v):
    return v if isinstance(v, (int, float)) and not isinstance(v, bool) and v == v else None


def parse_tols(items):
    out = []
    for it in items or []:
        g, _, v = it.rpartition("=")
        if not g or not v:
            raise SystemExit("bad --tol %r (want GLOB=VALUE[%%])" % it)
        rel = v.endswith("%")
        out.append((g, float(v.rstrip("%")) / (100.0 if rel else 1.0), rel))
    return out


def tolerance(cfg, metric, base, spec, tols):
    key = cfg + "/" + metric
    for g, val, rel in tols:
        if fnmatch.fnmatchcase(key, g):
            return val * abs(base) if rel else val
    kind, val, rel = spec
    if rel:
        # a relative tolerance on a small percentage would be noise: never below 0.1 percentage point
        return max(val * abs(base), 0.1)
    return val


def judge(kind, b, c, tol, metric):
    """-> (verdict, delta) with verdict in {'worse','better','same'}; delta = c - b in the metric's unit"""
    if metric.endswith("silence_peak_db") or metric == "hum_db":
        b, c = max(b, FLOOR_DB), max(c, FLOOR_DB)
    if metric.endswith("_ms") and (c >= NEVER) != (b >= NEVER):      # the event stopped / started happening
        return ("worse" if c >= NEVER else "better"), c - b
    d = c - b
    if kind == "abs":
        d = abs(c) - abs(b)
        kind = "lower"
    if kind == "both":
        return ("worse" if abs(d) > tol else "same"), d
    if kind == "upper" or kind == "lower":
        return ("worse" if d > tol else "better" if d < -tol else "same"), d
    if kind == "higher":
        return ("worse" if d < -tol else "better" if d > tol else "same"), d
    return "same", d


def compare(base, cand, args):
    tols = parse_tols(args.tol)
    res = {"regressions": [], "improvements": [], "notes": [], "hash_changed": [], "hash_same": 0, "hash_skipped": 0,
           "unchanged_metrics": 0, "errors": []}
    bb, cb = base.get("build", {}), cand.get("build", {})
    for k in HEADER_KEYS:
        if bb.get(k) != cb.get(k):
            res["errors"].append("harness parameter %s differs: baseline %r, candidate %r" % (k, bb.get(k), cb.get(k)))
    if base.get("version") != cand.get("version"):
        res["errors"].append("harness version differs: %r vs %r" % (base.get("version"), cand.get("version")))
    same_cc = bb.get("compiler") == cb.get("compiler")
    if not same_cc:
        res["notes"].append("compilers differ (%s | %s): hashes are not comparable" % (bb.get("compiler"), cb.get("compiler")))
    if args.bit_exact is not None and not same_cc:
        res["errors"].append("--bit-exact needs the same compiler on both sides")
    bcfg = {c["name"]: c for c in base["configs"]}
    ccfg = {c["name"]: c for c in cand["configs"]}
    sel = lambda n: not args.config or any(fnmatch.fnmatchcase(n, g) for g in args.config)
    ign = lambda key: any(fnmatch.fnmatchcase(key, g) for g in args.ignore or [])
    be = args.bit_exact if args.bit_exact is not None else []
    be_sel = lambda n: args.bit_exact is not None and (not be or any(fnmatch.fnmatchcase(n, g) for g in be))
    if args.config and not any(sel(n) for n in bcfg):
        res["errors"].append("--config %s matches no config in the baseline" % ",".join(args.config))
    for n in bcfg:
        if sel(n) and n not in ccfg and not ign(n + "/*"):
            res["errors"].append("config %s is in the baseline but not in the candidate" % n)
    for n in ccfg:
        if sel(n) and n not in bcfg:
            res["notes"].append("config %s is new (not in the baseline)" % n)
    # RAM
    for k in RAM_KEYS:
        b, c = base.get("ram", {}).get(k), cand.get("ram", {}).get(k)
        if num(b) is None or num(c) is None:
            continue
        if c > b and not args.allow_ram_growth:
            res["regressions"].append(("ram", k, b, c, c - b, "grew"))
        elif c != b:
            res["improvements" if c < b else "notes"].append(("ram", k, b, c, c - b, "smaller" if c < b else "grew (allowed)"))
    for n, bc in bcfg.items():
        if not sel(n) or n not in ccfg or ign(n + "/*"):
            continue
        cm, bm = ccfg[n]["metrics"], bc["metrics"]
        for m, bv in bm.items():
            key = n + "/" + m
            if ign(key):
                continue
            if m not in cm:
                res["errors"].append("metric %s missing from the candidate" % key)
                continue
            cv = cm[m]
            if m.endswith("_hash"):
                if not same_cc:
                    res["hash_skipped"] += 1
                elif bv == cv:
                    res["hash_same"] += 1
                else:
                    res["hash_changed"].append((n, m, bv, cv))
                    if be_sel(n):
                        res["regressions"].append((n, m, bv, cv, None, "hash differs (bit-exact required)"))
                continue
            b, c = num(bv), num(cv)
            if b is None or c is None:
                if (b is None) != (c is None):
                    res["regressions"].append((n, m, bv, cv, None, "became %s" % ("non-finite" if c is None else "finite")))
                continue
            if be_sel(n):
                if b != c:
                    res["regressions"].append((n, m, b, c, c - b, "differs (bit-exact required)"))
                else:
                    res["unchanged_metrics"] += 1
                continue
            spec = classify(m)
            if spec is None:
                res["notes"].append("no rule for metric %s: not judged" % key)
                continue
            kind, _, _ = spec
            tol = tolerance(n, m, b, spec, tols)
            verdict, d = judge(kind, b, c, tol, m)
            if verdict == "worse":
                res["regressions"].append((n, m, b, c, d, "worse by more than %.3g" % tol))
            elif verdict == "better":
                res["improvements"].append((n, m, b, c, d, "better"))
            else:
                res["unchanged_metrics"] += 1
        for m in cm:
            if m not in bm:
                res["notes"].append("metric %s/%s is new" % (n, m))
    return res


def load_perf(spec):
    """one perf file, or several (comma separated): per config and statistic the minimum, so repeated alternating runs cancel host noise"""
    docs = [load(f) for f in spec.split(",") if f]
    out = {"configs": {}}
    for d in docs:
        for n, row in d.get("configs", {}).items():
            cur = out["configs"].setdefault(n, dict(row))
            for k, v in row.items():
                cur[k] = min(cur[k], v)
    return out


def perf_compare(pb, pc, tol_pct):
    out, bad = [], []
    for n, b in pb.get("configs", {}).items():
        c = pc.get("configs", {}).get(n)
        if not c:
            continue
        row = [n]
        for k in ("mean_ns", "p99_ns", "max_ns"):
            r = c[k] / b[k] if b[k] else float("nan")
            row.append("%s %+.1f%%" % (k[:-3], 100 * (r - 1)))
            if tol_pct is not None and k != "max_ns" and r > 1 + tol_pct / 100.0:
                bad.append((n, k, b[k], c[k], 100 * (r - 1)))
        out.append("  %-18s %s" % (row[0], "   ".join(row[1:])))
    return out, bad


def fmt(v):
    return "%s" % (("%.3f" % v).rstrip("0").rstrip(".") if isinstance(v, float) else v)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("baseline"); ap.add_argument("candidate")
    ap.add_argument("--tol", action="append"); ap.add_argument("--ignore", action="append"); ap.add_argument("--config", action="append")
    ap.add_argument("--bit-exact", nargs="?", const=[], default=None, action="store",
                    help="require identical hashes and metrics (optionally only configs matching the glob(s), comma separated)")
    ap.add_argument("--allow-ram-growth", action="store_true")
    ap.add_argument("--perf-base"); ap.add_argument("--perf-cand"); ap.add_argument("--perf-tol", type=float)
    ap.add_argument("-v", "--verbose", action="store_true"); ap.add_argument("--json")
    args = ap.parse_args(argv)
    if isinstance(args.bit_exact, str):
        args.bit_exact = [g for g in args.bit_exact.split(",") if g]
    try:
        base, cand = load(args.baseline), load(args.candidate)
        for d in (base, cand):
            if d.get("harness") != "pitch_qa":
                raise ValueError("not a pitch_qa document")
    except (OSError, ValueError) as e:
        print("pitch_qa_compare: cannot read inputs: %s" % e, file=sys.stderr)
        return 2
    r = compare(base, cand, args)
    print("pitch_qa: %s (%s)  vs  %s (%s)" % (args.baseline, base["build"].get("compiler", "?"), args.candidate, cand["build"].get("compiler", "?")))
    for e in r["errors"]:
        print("  ERROR  " + e)
    for (n, m, b, c, d, why) in r["regressions"]:
        print("  WORSE  %-16s %-26s %10s -> %-10s %s%s" % (n, m, fmt(b), fmt(c), ("(%+.3g) " % d) if d is not None else "", why))
    if args.verbose:
        for (n, m, b, c, d, why) in r["improvements"]:
            print("  better %-16s %-26s %10s -> %-10s (%+.3g)" % (n, m, fmt(b), fmt(c), d))
        for t in r["notes"]:
            print("  note   " + t)
    for (n, m, b, c) in r["hash_changed"]:
        if args.verbose or not r["regressions"]:
            print("  hash changed  %-16s %-26s %s -> %s" % (n, m, b, c))
    if r["hash_skipped"]:
        print("  hashes not comparable (different compiler): %d" % r["hash_skipped"])
    perf_bad = []
    if args.perf_base and args.perf_cand:
        try:
            lines, perf_bad = perf_compare(load_perf(args.perf_base), load_perf(args.perf_cand), args.perf_tol)
            print("  host time per block (candidate vs baseline; a proxy, noisy):")
            print("\n".join(lines))
            for (n, k, b, c, p) in perf_bad:
                print("  SLOWER %s %s %+.1f%% (limit %.1f%%)" % (n, k, p, args.perf_tol))
        except (OSError, ValueError, KeyError) as e:
            print("  perf files unreadable: %s" % e)
    nreg = len(r["regressions"]) + len(perf_bad)
    print("pitch_qa: %d worse, %d better, %d within tolerance, hashes: %d same / %d changed / %d not comparable%s"
          % (nreg, len(r["improvements"]), r["unchanged_metrics"], r["hash_same"], len(r["hash_changed"]), r["hash_skipped"],
             "; %d ERRORS" % len(r["errors"]) if r["errors"] else ""))
    if args.json:
        with open(args.json, "w") as f:
            json.dump(r, f, indent=1, default=list)
    if r["errors"]:
        return 2
    return 1 if nreg else 0


if __name__ == "__main__":
    sys.exit(main())
