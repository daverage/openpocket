#!/usr/bin/env python3
"""tools/research/pitch_qa_compare.py: direction, tolerance, hash, RAM and exit-status behaviour on synthetic documents."""
import copy, io, json, os, subprocess, sys, tempfile, unittest, contextlib

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "research"))
import pitch_qa_compare as Q

BASE = {"harness": "pitch_qa", "version": 1,
        "build": {"px_runs": 1, "sr": 44100, "block": 64, "max_block": 64, "compiler": "cc A"},
        "ram": {"engine_bytes": 39396, "erb_state_bytes": 2168, "erb_tables_bytes": 3276, "ps_ring_bytes": 8192},
        "configs": [{"name": "lowest_hq", "metrics": {
            "pitch_err_cents": -1.2, "level_db": 3.0, "am_pct": 8.0, "onset_ms": 14.8, "stag_on_ms": 50.0,
            "dy_E2B2_unw_db": -19.3, "dy_E2B2_pres_db": -9.9, "hum_db": 5.0, "silence_peak_db": -200.0,
            "loop_chords_peak_db": -4.0, "loop_chords_level_db": 0.0, "loop_chords_hash": "aaaaaaaa", "alias_db": -40.0,
            "chord_on_pct": 80.0}}]}


def dump(doc, path):
    with open(path, "w") as f:
        json.dump(doc, f)


def run(cand_edit=None, argv=(), base=None, ram=None, build=None):
    base = copy.deepcopy(base or BASE)
    cand = copy.deepcopy(base)
    if cand_edit:
        cand["configs"][0]["metrics"].update(cand_edit)
    if ram:
        cand["ram"].update(ram)
    if build:
        cand["build"].update(build)
    with tempfile.TemporaryDirectory() as d:
        a, b = os.path.join(d, "a.json"), os.path.join(d, "b.json")
        dump(base, a); dump(cand, b)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = Q.main([a, b, *argv])
    return rc, out.getvalue()


class Direction(unittest.TestCase):
    def test_identical_passes(self):
        self.assertEqual(run()[0], 0)

    def test_lower_is_better_unwanted_octave(self):
        self.assertEqual(run({"dy_E2B2_unw_db": -30.0})[0], 0)           # improvement
        self.assertEqual(run({"dy_E2B2_unw_db": -18.9})[0], 0)           # +0.4 dB: inside 0.5
        rc, out = run({"dy_E2B2_unw_db": -18.5})                         # +0.8 dB: worse
        self.assertEqual(rc, 1); self.assertIn("WORSE", out)

    def test_higher_is_better_preservation(self):
        self.assertEqual(run({"dy_E2B2_pres_db": -3.0})[0], 0)           # the wanted octave kept: better
        self.assertEqual(run({"dy_E2B2_pres_db": -11.0})[0], 1)          # lost more

    def test_level_is_two_sided(self):
        self.assertEqual(run({"level_db": 3.4})[0], 0)
        self.assertEqual(run({"level_db": 4.0})[0], 1)
        self.assertEqual(run({"level_db": 2.0})[0], 1)

    def test_peak_only_increase_counts(self):
        self.assertEqual(run({"loop_chords_peak_db": -9.0})[0], 0)
        self.assertEqual(run({"loop_chords_peak_db": -3.0})[0], 1)

    def test_pitch_error_is_absolute(self):
        self.assertEqual(run({"pitch_err_cents": 0.5})[0], 0)            # closer to zero from the other side
        self.assertEqual(run({"pitch_err_cents": 2.5})[0], 1)
        self.assertEqual(run({"pitch_err_cents": -0.4})[0], 0)

    def test_ms_and_never(self):
        self.assertEqual(run({"onset_ms": 15.5})[0], 0)
        self.assertEqual(run({"onset_ms": 16.0})[0], 1)
        self.assertEqual(run({"onset_ms": 9999.0})[0], 1)                # the event never happened
        self.assertEqual(run({"stag_on_ms": 20.0})[0], 0)

    def test_relative_pct_with_floor(self):
        self.assertEqual(run({"am_pct": 8.3})[0], 0)                     # +3.75 %
        self.assertEqual(run({"am_pct": 8.5})[0], 1)                     # +6.25 %
        self.assertEqual(run({"chord_on_pct": 77.0})[0], 0)              # higher is better: 5 % of 80 = 4 points of room
        self.assertEqual(run({"chord_on_pct": 75.0})[0], 1)
        self.assertEqual(run({"chord_on_pct": 90.0})[0], 0)

    def test_silence_floor(self):
        self.assertEqual(run({"silence_peak_db": -212.0})[0], 0)
        self.assertEqual(run({"silence_peak_db": -120.0})[0], 0)
        self.assertEqual(run({"silence_peak_db": -60.0})[0], 1)

    def test_non_finite(self):
        self.assertEqual(run({"hum_db": None})[0], 1)


class Overrides(unittest.TestCase):
    def test_tol_override(self):
        self.assertEqual(run({"dy_E2B2_unw_db": -5.0}, ["--tol", "lowest_hq/dy_E2B2_unw_db=20"])[0], 0)
        self.assertEqual(run({"level_db": 4.0}, ["--tol", "*/level_db=40%"])[0], 0)       # relative: 40 % of 3.0 = 1.2
        self.assertEqual(run({"level_db": 4.0}, ["--tol", "*/other=99"])[0], 1)

    def test_ignore_and_config(self):
        self.assertEqual(run({"level_db": 9.0}, ["--ignore", "*/level_db"])[0], 0)
        self.assertEqual(run({"level_db": 9.0}, ["--config", "nomatch*"])[0], 2)         # a glob that selects nothing must not pass silently
        self.assertEqual(run({"level_db": 9.0}, ["--config", "lowest*"])[0], 1)


class Hashes(unittest.TestCase):
    def test_changed_hash_reports_but_passes(self):
        rc, out = run({"loop_chords_hash": "bbbbbbbb"})
        self.assertEqual(rc, 0); self.assertIn("hash changed", out)

    def test_bit_exact_fails_on_hash(self):
        rc, out = run({"loop_chords_hash": "bbbbbbbb"}, ["--bit-exact"])
        self.assertEqual(rc, 1); self.assertIn("bit-exact", out)

    def test_bit_exact_fails_on_any_metric_move(self):
        self.assertEqual(run({"level_db": 3.001}, ["--bit-exact"])[0], 1)
        self.assertEqual(run(None, ["--bit-exact"])[0], 0)

    def test_bit_exact_config_scope(self):
        self.assertEqual(run({"level_db": 3.001}, ["--bit-exact", "other*"])[0], 0)     # that config is not under the bit-exact rule

    def test_compiler_mismatch(self):
        rc, out = run({"loop_chords_hash": "bbbbbbbb"}, build={"compiler": "cc B"})
        self.assertEqual(rc, 0); self.assertIn("not comparable", out)
        self.assertEqual(run(None, ["--bit-exact"], build={"compiler": "cc B"})[0], 2)


class Compatibility(unittest.TestCase):
    def test_parameter_mismatch(self):
        self.assertEqual(run(build={"px_runs": 0})[0], 2)
        self.assertEqual(run(build={"block": 128})[0], 2)

    def test_missing_metric_and_config(self):
        base = copy.deepcopy(BASE); cand = copy.deepcopy(BASE)
        del cand["configs"][0]["metrics"]["level_db"]
        with tempfile.TemporaryDirectory() as d:
            a, b = os.path.join(d, "a"), os.path.join(d, "b")
            dump(base, a); dump(cand, b)
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(Q.main([a, b]), 2)
            cand["configs"] = []
            dump(cand, b)
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(Q.main([a, b]), 2)

    def test_unreadable(self):
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(Q.main(["/nonexistent/a.json", "/nonexistent/b.json"]), 2)


class Ram(unittest.TestCase):
    def test_growth_fails(self):
        self.assertEqual(run(ram={"engine_bytes": 39397})[0], 1)
        self.assertEqual(run(ram={"erb_tables_bytes": 3277})[0], 1)
        self.assertEqual(run(ram={"engine_bytes": 39397}, argv=["--allow-ram-growth"])[0], 0)
        self.assertEqual(run(ram={"engine_bytes": 39000})[0], 0)


if __name__ == "__main__":
    unittest.main(verbosity=1)
