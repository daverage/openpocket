#!/usr/bin/env python3
"""WP9 LN-1 / LN-2 host sweep: build tools/research/pitch_qa.c with each -D set and print LOWEST OCTAVE HQ's metrics side by side.

  python3 -I tools/research/ln_sweep.py [--config lowest_hq] [--runs 1] NAME='-DA=1 -DB=2' ...
  python3 -I tools/research/ln_sweep.py --file sets.txt          one "NAME flags..." per line; NAME 'base' = no flags

Host only. Each set builds its own harness (build/ln/NAME) and runs `pitch_qa --only lowest` (about 3 s). Output: a table; --json FILE keeps the raw metrics.
"""
import argparse, json, os, shlex, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
KEYS = ["dy_E2B2_unw_db", "dy_E2B2_pres_db", "dy_E2B2w_unw_db", "dy_E2E3_unw_db", "dy_E2E3_pres_db", "dy_D2A2w_unw_db", "dy_A1E2w_unw_db",
        "dy_E2G2_unw_db", "onset_ms", "release_ms", "stag_on_ms", "chg_new_ms", "chg_old_ms", "level_db", "hi_level_db", "am_pct", "chord_am_pct",
        "chord_level_db", "up_chord_am_pct", "hum_db", "silence_peak_db"]

def gs_run(name, flags, runs, takes):
    """GuitarSet isolation of the same flag set (tools/research/ln_render.c + ln_guitarset.py), paired with the build/ln_render_base reference"""
    b = os.path.join(ROOT, "build", "ln"); os.makedirs(b, exist_ok=True)
    exe = os.path.join(b, "render_" + name)
    cc = ["cc", "-O2", "-w", "-fno-builtin", "-ffp-contract=off", f"-DPX_RUNS={runs}", *shlex.split(flags), "-I" + os.path.join(ROOT, "engine"),
          os.path.join(ROOT, "tools/research/ln_render.c"), os.path.join(ROOT, "firmware/px_math.c"), "-lm", "-o", exe]
    subprocess.run(cc, check=True, cwd=ROOT)
    out = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools/research/ln_guitarset.py"), exe, "--vs", os.path.join(ROOT, "build/ln_render_base"),
                          "--takes", str(takes)], check=True, cwd=ROOT, capture_output=True, text=True).stdout
    return json.loads(out.strip().splitlines()[-1])

def run(name, flags, runs, only):
    b = os.path.join(ROOT, "build", "ln"); os.makedirs(b, exist_ok=True)
    exe, out = os.path.join(b, name), os.path.join(b, name + ".json")
    cc = ["cc", "-O2", "-w", "-fno-builtin", "-ffp-contract=off", f"-DPX_RUNS={runs}", *shlex.split(flags), "-I" + os.path.join(ROOT, "engine"),
          os.path.join(ROOT, "tools/research/pitch_qa.c"), os.path.join(ROOT, "firmware/px_math.c"), "-lm", "-o", exe]
    subprocess.run(cc, check=True, cwd=ROOT)
    subprocess.run([exe, "--loops", os.path.join(ROOT, "assets/loops"), "--out", out, "--only", only], check=True, cwd=ROOT, stdout=subprocess.DEVNULL)
    return name, {c["name"]: c["metrics"] for c in json.load(open(out))["configs"]}

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("sets", nargs="*"); ap.add_argument("--file"); ap.add_argument("--config", default="lowest_hq")
    ap.add_argument("--runs", type=int, default=1); ap.add_argument("--json"); ap.add_argument("--only", default="lowest")
    ap.add_argument("--guitarset", type=int, default=0, help="also score N GuitarSet takes (offset 24) for every set")
    a = ap.parse_args()
    sets = []
    for s in a.sets:
        n, _, f = s.partition("="); sets.append((n, f))
    if a.file:
        for line in open(a.file):
            line = line.split("#")[0].strip()
            if line: n, _, f = line.partition(" "); sets.append((n, f.strip()))
    if not sets: sets = [("base", "")]
    with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as ex:
        res = list(ex.map(lambda t: run(t[0], t[1], a.runs, a.only), sets))
    short = {k: k.replace("dy_", "").replace("_db", "").replace("_ms", "").replace("_pct", "%").replace("unw", "u").replace("pres", "p") for k in KEYS}
    print("%-22s" % "set" + "".join("%9s" % short[k][:8] for k in KEYS))
    for n, m in res:
        mm = m[a.config]
        print("%-22s" % n[:22] + "".join("%9.1f" % mm[k] if k in mm else "%9s" % "-" for k in KEYS))
    if a.guitarset:
        with ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as ex:
            gres = list(ex.map(lambda t: gs_run(t[0], t[1], a.runs, a.guitarset), sets))
        print("\nGuitarSet (%d takes, engine output; frames paired with build/ln_render_base)" % a.guitarset)
        print("%-22s%8s%9s%10s%7s%9s%10s%10s" % ("set", "frames", "correct%", "isolated%", "lost%", "R_med", "dWant_med", "dWant_p10"))
        for (n, _), g in zip(sets, gres):
            print("%-22s%8d%9.1f%10.1f%7.1f%9.1f%10.1f%10.1f" % (n[:22], g["frames"], g["correct_pct"], g["isolated_pct"], g["lost_pct"], g["R_median_db"], g["dWanted_median_db"], g["dWanted_p10_db"]))
        res = [(rn, {**rm, "guitarset": g}) for (rn, rm), g in zip(res, gres)]
    if a.json: json.dump({n: m for n, m in res}, open(a.json, "w"), indent=1)

if __name__ == "__main__":
    main()
