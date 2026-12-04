# SPDX-License-Identifier: GPL-3.0-only
"""US-2: usage_fit on synthetic meter intervals (offline, standard library only)."""
import os
import random
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, ROOT)
from tools.report import usage_fit as uf  # noqa: E402
from tools.report import usage_study as us  # noqa: E402

# Known weights: meter points (percent of the five-hour window) per million tokens.
TRUE = {
    "opus:output": 2.0, "opus:cache_write": 0.5, "opus:cache_read": 0.02, "opus:input": 0.4,
    "sonnet:output": 1.0, "sonnet:cache_write": 0.25, "sonnet:cache_read": 0.01, "sonnet:input": 0.2,
}


def _fam(rng, scale):
    return {"input": rng.randint(10, 100) * scale, "output": rng.randint(1_000, 30_000) * scale,
            "cache_write": rng.randint(10_000, 90_000) * scale, "cache_read": rng.randint(100_000, 3_000_000) * scale,
            "cost_usd": 0.1}


def _interval(i, by_family, delta, outside=False, window="five_hour", runs=1):
    return {"window": window, "start": f"2026-12-03T{i // 60:02d}:{i % 60:02d}:00Z",
            "end": f"2026-12-03T{(i + 1) // 60:02d}:{(i + 1) % 60:02d}:00Z", "resetsAt": 1796289600,
            "utilization_start": 0.1, "utilization_end": 0.1 + delta, "delta": delta, "runs": runs,
            "by_family": by_family, "cost_usd": None, "outside": outside}


def synthetic(n=40, seed=7, weights=TRUE):
    rng = random.Random(seed)
    out = []
    for i in range(n):
        bf = {}
        if rng.random() < 0.8:
            bf["opus"] = _fam(rng, 1)
        if rng.random() < 0.8 or not bf:
            bf["sonnet"] = _fam(rng, 1)
        pts = sum(weights.get(f"{f}:{k}", 0.0) * v[k] / 1e6 for f, v in bf.items() for k in us.TOKEN_TYPES)
        out.append(_interval(i, bf, pts / 100.0, runs=len(bf)))
    return out


class NnlsTest(unittest.TestCase):
    def test_exact_system(self):
        a = [[1.0, 0.0], [0.0, 1.0], [1.0, 1.0]]
        x = uf.nnls(a, [2.0, 3.0, 5.0])
        self.assertAlmostEqual(x[0], 2.0, places=9)
        self.assertAlmostEqual(x[1], 3.0, places=9)

    def test_negative_solution_clamped(self):
        # Unconstrained least squares gives x1 < 0; NNLS must return x1 == 0.
        a = [[1.0, 1.0], [1.0, 2.0], [1.0, 3.0]]
        x = uf.nnls(a, [3.0, 2.0, 1.0])
        self.assertEqual(x[1], 0.0)
        self.assertAlmostEqual(x[0], 2.0, places=9)


class FitTest(unittest.TestCase):
    def test_recovers_known_weights_within_one_percent(self):
        res = uf.fit(synthetic())
        self.assertEqual(res["status"], "ok")
        self.assertEqual(res["n_intervals"], 40)
        for col, w in TRUE.items():
            self.assertLess(abs(res["weights"][col] - w) / w, 0.01, col)
        self.assertLess(res["residual"]["rss"], 1e-9)
        for col in TRUE:
            lo, hi = res["loo"][col]["min"], res["loo"][col]["max"]
            self.assertLessEqual(lo, res["weights"][col] + 1e-9)
            self.assertGreaterEqual(hi, res["weights"][col] - 1e-9)

    def test_weights_non_negative(self):
        # A target that would need a negative weight on sonnet output.
        ivs = synthetic(weights={"opus:output": 2.0, "sonnet:output": -1.0, "sonnet:cache_read": 0.01})
        res = uf.fit(ivs)
        self.assertEqual(res["status"], "ok")
        for col, w in res["weights"].items():
            self.assertGreaterEqual(w, 0.0, col)
        for col, s in res["loo"].items():
            self.assertGreaterEqual(s["min"], 0.0, col)

    def test_outside_interval_excluded(self):
        ivs = synthetic()
        big = _interval(99, {}, 0.40, outside=True, runs=0)
        res = uf.fit(ivs + [big])
        self.assertEqual(res["n_intervals"], 40)
        self.assertEqual(res["excluded"]["outside"], 1)
        for col, w in TRUE.items():
            self.assertLess(abs(res["weights"][col] - w) / w, 0.01, col)

    def test_other_window_and_unknown_tokens_excluded(self):
        ivs = synthetic()
        ivs.append(_interval(98, {"opus": {**_fam(random.Random(1), 1)}}, 0.3, window="seven_day"))
        unk = _fam(random.Random(2), 1)
        unk["output"] = None
        ivs.append(_interval(97, {"opus": unk}, 0.2))
        res = uf.fit(ivs)
        self.assertEqual(res["n_intervals"], 40)
        self.assertEqual(res["excluded"]["unknown_tokens"], 1)

    def test_reset_crossing_excluded(self):
        ivs = synthetic()
        cross = _interval(96, {"opus": _fam(random.Random(3), 1)}, -0.5)
        cross["resetsAt"] = 1796289600
        cross["start"], cross["end"] = "2026-12-03T10:00:00Z", "2026-12-03T23:00:00Z"  # end after reset
        res = uf.fit(ivs + [cross])
        self.assertEqual(res["n_intervals"], 40)
        self.assertEqual(res["excluded"]["crosses_reset"], 1)

    def test_insufficient_under_thirty(self):
        res = uf.fit(synthetic(n=29))
        self.assertEqual(res["status"], "insufficient")
        self.assertEqual(res["n_intervals"], 29)
        self.assertIsNone(res["weights"])
        self.assertIsNone(res["loo"])
        self.assertIsNone(res["residual"])

    def test_sparse_column_merged_into_family_total(self):
        ivs = synthetic()
        # Haiku appears (output only) in 3 intervals: below the merge threshold.
        for iv in ivs[:3]:
            iv["by_family"]["haiku"] = {"input": 0, "output": 5000, "cache_write": 0, "cache_read": 0, "cost_usd": 0.0}
        res = uf.fit(ivs)
        self.assertNotIn("haiku:output", res["columns"])
        self.assertIn("haiku:total", res["columns"])
        self.assertEqual(res["merged"]["haiku:total"], ["haiku:output"])

    def test_deterministic(self):
        a, b = uf.fit(synthetic()), uf.fit(synthetic())
        self.assertEqual(a, b)

    def test_ratio_check(self):
        res = uf.fit(synthetic())
        r = uf.ratio(res, "opus:output", "opus:cache_read")
        self.assertAlmostEqual(r["fit"], 100.0, delta=1.0)
        self.assertTrue(uf.ratio(res, "opus:output", "sonnet:output")["min"] <= 2.0 + 1e-6)
        self.assertIsNone(uf.ratio(res, "fable:output", "fable:cache_read")["fit"])
        self.assertIsNone(uf.ratio(uf.fit(synthetic(n=10)), "opus:output", "opus:cache_read")["fit"])


class TaskPointsTest(unittest.TestCase):
    def test_points_split_by_jobs_in_interval(self):
        ivs = [{"window": "five_hour", "start": "2026-12-03T01:00:00Z", "end": "2026-12-03T02:00:00Z",
                "delta": 0.04, "runs": 2, "outside": False},
               {"window": "seven_day", "start": "2026-12-03T01:00:00Z", "end": "2026-12-03T02:00:00Z",
                "delta": 0.5, "runs": 2, "outside": False}]
        starts = ["2026-12-03T01:10:00Z", "2026-12-03T03:00:00Z"]
        pts, unplaced = uf.meter_points(starts, ivs)
        self.assertAlmostEqual(pts, 2.0)
        self.assertEqual(unplaced, 1)
        self.assertEqual(uf.meter_points(["2026-12-03T03:00:00Z"], ivs), (None, 1))


if __name__ == "__main__":
    unittest.main()
