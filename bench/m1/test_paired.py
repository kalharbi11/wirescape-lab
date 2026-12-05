# SPDX-License-Identifier: GPL-3.0-only
"""Synthetic failure-closed tests; no devices, Callgrind or network."""
import copy
import json
import os
import tempfile
import unittest
from datetime import datetime, timedelta, timezone
from unittest import mock
from zoneinfo import ZoneInfo, ZoneInfoNotFoundError

from bench.m1 import paired
from bench.m1.paired import CHORD, FIELDS, REASON, compare_pair
from bench.gate.compare import expected_ids

BASE = "a" * 40
HEAD = "b" * 40


def fixture():
    doc = dict(schema=1, commit=BASE, machine="linux-x64", architecture="x86_64",
               valgrind_version="valgrind-3.23", method="callgrind-Ir-two-length-difference-v1",
               configuration="Release plus -g", sample_rate_hz=48000,
               measurement_block_frames=128, lengths_blocks=[12, 24],
               note_source="events")
    rows = []
    for key in sorted(expected_ids()):
        blocks = 20 if key.startswith("fixed/") else 12
        rows.append({"id": key, "status": "measured", "ir_per_block": 100.0,
                     "totals": [1000, 1000 + 100 * blocks]})
    doc["rows"] = rows
    new = copy.deepcopy(doc)
    new["commit"] = HEAD
    return doc, new


class StrictPairedTests(unittest.TestCase):
    def setUp(self):
        # Hermetic: no declarations unless a test writes its own list.
        patch = mock.patch.dict(os.environ, {"WS_M1_CHANGES": "/nonexistent/m1-changes.json"})
        patch.start()
        self.addCleanup(patch.stop)

    def run_pair(self, base, head):
        return compare_pair(base, head, BASE, HEAD, "linux-x64")

    def test_equal_and_exact_boundary(self):
        b, h = fixture()
        h["rows"][0]["ir_per_block"] = 101.0
        blocks = 20 if h["rows"][0]["id"].startswith("fixed/") else 12
        h["rows"][0]["totals"][1] = 1000 + 101 * blocks
        self.assertEqual(self.run_pair(b, h)["status"], "passed")

    def test_above_one_percent_rejected(self):
        b, h = fixture()
        h["rows"][0]["ir_per_block"] = 102.0
        blocks = 20 if h["rows"][0]["id"].startswith("fixed/") else 12
        h["rows"][0]["totals"][1] = 1000 + 102 * blocks
        self.assertEqual(self.run_pair(b, h)["status"], "failed")

    def test_head_only_experimental_is_new_and_existing_rows_still_strict(self):
        b, h = fixture()
        fresh = {"id": "module/essentials.cv_to_notes/voices1", "status": "measured",
                 "ir_per_block": 100.0, "totals": [1000, 2200]}
        h["rows"].append(fresh)
        result = self.run_pair(b, h)
        self.assertEqual(result["status"], "passed", result["failures"])
        self.assertEqual(result["new_count"], 1)
        self.assertEqual(result["new"][0]["status"], "new")
        self.assertEqual(result["measured_count"], 96)
        b["rows"].append(fresh.copy())
        h["rows"][-1] = dict(fresh, ir_per_block=102.0, totals=[1000, 2224])
        self.assertEqual(self.run_pair(b, h)["status"], "failed")
        b["rows"].pop()
        h["rows"][-1]["id"] = "module/unlisted/voices1"
        self.assertEqual(self.run_pair(b, h)["status"], "failed")

    def test_missing_duplicate_and_unexpected_row(self):
        for mutation in ("missing", "duplicate", "extra"):
            b, h = fixture()
            if mutation == "missing":
                h["rows"].pop()
            if mutation == "duplicate":
                h["rows"].append(copy.deepcopy(h["rows"][0]))
            if mutation == "extra":
                h["rows"].append({"id": "unexpected", "status": "measured",
                                  "ir_per_block": 1, "totals": [0, 12]})
            with self.subTest(mutation=mutation):
                self.assertEqual(self.run_pair(b, h)["status"], "failed")

    def test_provenance_and_pins_rejected(self):
        for field in FIELDS:
            b, h = fixture()
            h[field] = "wrong"
            with self.subTest(field=field):
                self.assertEqual(self.run_pair(b, h)["status"], "failed")
        b, h = fixture()
        h["commit"] = BASE
        self.assertEqual(self.run_pair(b, h)["status"], "failed")

    def test_chord_declared_paired_unavailable(self):
        b, h = fixture()
        for doc in (b, h):
            for row in doc["rows"]:
                if row["id"] in CHORD:
                    row.update(status="unavailable", reason=REASON)
                    row.pop("totals")
                    row.pop("ir_per_block")
        result = self.run_pair(b, h)
        self.assertEqual(result["status"], "passed", result["failures"])
        self.assertEqual(result["paired_unavailable_count"], 2)
        self.assertEqual(result["measured_count"], 94)
        self.assertTrue(all("NOT measured" in x["disposition"] for x in result["exceptions"]))

    def test_chord_unilateral_or_changed_reason_rejected(self):
        b, h = fixture()
        for doc in (b, h):
            for row in doc["rows"]:
                if row["id"] in CHORD:
                    row.update(status="unavailable", reason=REASON)
        h["rows"][next(i for i, x in enumerate(h["rows"]) if x["id"] in CHORD)]["reason"] = "different"
        self.assertEqual(self.run_pair(b, h)["status"], "failed")
        b, h = fixture()
        for row in b["rows"]:
            if row["id"] in CHORD:
                row.update(status="unavailable", reason=REASON)
        self.assertEqual(self.run_pair(b, h)["status"], "failed")

    def test_retired_historical_abi1_is_disclosed_not_compared(self):
        b, h = fixture()
        historic = {"id": "fixed/abi1_mono", "status": "measured",
                    "ir_per_block": 100.0, "totals": [1000, 3000]}
        b["rows"].append(copy.deepcopy(historic))
        result = self.run_pair(b, h)
        self.assertEqual(result["status"], "passed", result["failures"])
        self.assertEqual(result["expected_count"], 96)
        self.assertEqual(result["retired_count"], 1)
        self.assertEqual(result["measured_count"], 96)
        self.assertEqual(result["retired"][0]["id"], "fixed/abi1_mono")
        self.assertTrue(all(row["id"] != "fixed/abi1_mono" for row in result["measured"]))
        h["rows"].append(copy.deepcopy(historic))
        self.assertEqual(self.run_pair(b, h)["status"], "failed")
        h["rows"].pop()
        b["rows"][-1]["status"] = "unavailable"
        self.assertEqual(self.run_pair(b, h)["status"], "failed")
        b["rows"][-1] = dict(historic, id="fixed/unrecognized")
        self.assertEqual(self.run_pair(b, h)["status"], "failed")

    def test_other_unavailable_never_waived(self):
        b, h = fixture()
        for doc in (b, h):
            doc["rows"][0].update(status="unavailable", reason=REASON)
        self.assertEqual(self.run_pair(b, h)["status"], "failed")

    def test_invalid_totals_zero_nan(self):
        for bad in (0, float("nan"), float("inf")):
            b, h = fixture()
            h["rows"][0]["ir_per_block"] = bad
            with self.subTest(bad=bad):
                self.assertEqual(self.run_pair(b, h)["status"], "failed")


def day(n):
    today = datetime.strptime(paired._today_new_york(), "%Y-%m-%d")
    return (today + timedelta(days=n)).strftime("%Y-%m-%d")


def entry(id="essentials.adsr", expires=None, max_percent=16):
    return {"id": id, "task": 1040, "expires": expires or day(30),
            "max_percent": max_percent, "why": "override"}


class DeclaredChangeTests(StrictPairedTests):
    """A237: bounded declared module-row changes (inherits setUp; strict tests are not re-run)."""
    ROW = "module/essentials.adsr/voices1"

    def declare(self, changes):
        d = tempfile.TemporaryDirectory()
        self.addCleanup(d.cleanup)
        path = os.path.join(d.name, "list.json")
        with open(path, "w") as f:
            f.write(changes if isinstance(changes, str) else json.dumps({"format": 1, "changes": changes}))
        os.environ["WS_M1_CHANGES"] = path

    def bump(self, key, percent):
        b, h = fixture()
        row = next(r for r in h["rows"] if r["id"] == key)
        row["ir_per_block"] = 100.0 + percent
        blocks = 20 if key.startswith("fixed/") else 12
        row["totals"][1] = 1000 + round((100.0 + percent) * blocks)
        return b, h

    def test_within_ceiling_passes_as_declared(self):
        self.declare([entry()])
        result = self.run_pair(*self.bump(self.ROW, 12))
        self.assertEqual(result["status"], "passed", result["failures"])
        self.assertEqual(result["declared_count"], 1)
        self.assertEqual(result["declared"][0]["key"], self.ROW)
        self.assertEqual(result["declared"][0]["task"], 1040)

    def test_above_ceiling_fails_with_ceiling(self):
        self.declare([entry(max_percent=10)])
        result = self.run_pair(*self.bump(self.ROW, 12))
        self.assertEqual(result["status"], "failed")
        self.assertTrue(any("ceiling +10%" in f for f in result["failures"]))

    def test_undeclared_module_row_fails(self):
        self.declare([entry()])
        self.assertEqual(self.run_pair(*self.bump("module/essentials.chaos_lite/voices1", 5))["status"], "failed")

    def test_graph_row_containing_id_fails(self):
        self.declare([entry("basics-01-first-tone.json")])
        key = "bundled/basics-01-first-tone.json"
        self.assertEqual(self.run_pair(*self.bump(key, 5))["status"], "failed")

    def test_bad_lists_fail(self):
        bad = {"expired": [entry(expires=day(-1))],
               "four": [entry(f"x.{i}") for i in range(4)],
               "ceiling": [entry(max_percent=1)],
               "missing_field": [{"id": "essentials.adsr"}],
               "not_json": "{nope",
               "no_format": json.dumps({"changes": []}),
               "bad_date": [entry(expires="2026-13-45")]}
        for name, changes in bad.items():
            with self.subTest(name=name):
                self.declare(changes)
                b, h = fixture()
                result = self.run_pair(b, h)
                self.assertEqual(result["status"], "failed")
                self.assertTrue(any("declared list" in f for f in result["failures"]))

    def test_no_list_means_strict(self):
        self.assertEqual(self.run_pair(*self.bump(self.ROW, 5))["status"], "failed")
        b, h = fixture()
        self.assertEqual(self.run_pair(b, h)["declared_count"], 0)

    @staticmethod
    def stub(id, expires=None, **extra):
        e = entry(id, expires or day(7))
        e["basis"] = "stub"
        e.update(extra)
        return e

    def load(self, changes):
        self.declare(changes)
        return paired.load_declared()

    def test_stub_entries_load_beside_plain(self):
        changes = [entry(f"p.{i}") for i in range(3)] + [self.stub(f"s.{i}") for i in range(6)]
        entries, failures = self.load(changes)
        self.assertEqual(failures, [])
        self.assertEqual(len(entries), 9)

    def test_four_plain_still_fail_with_stubs_present(self):
        changes = [entry(f"p.{i}") for i in range(4)] + [self.stub("s.0")]
        entries, failures = self.load(changes)
        self.assertEqual(entries, [])
        self.assertTrue(any("too many entries 4 (max 3)" in f for f in failures), failures)

    def test_ten_stub_entries_fail(self):
        changes = [self.stub(f"s.{i}") for i in range(10)]
        entries, failures = self.load(changes)
        self.assertEqual(entries, [])
        self.assertEqual(failures, ["declared list: too many stub entries 10 (max 9)"])

    def test_other_basis_values_fail(self):
        for basis in ("other", "", 1, None, ["stub"]):
            with self.subTest(basis=basis):
                e = entry("p.0")
                e["basis"] = basis
                entries, failures = self.load([e])
                self.assertEqual(entries, [])
                self.assertTrue(any("bad entry" in f for f in failures), failures)

    def test_stub_expiry_limit_is_fourteen_days(self):
        entries, failures = self.load([self.stub("s.0", day(14))])
        self.assertEqual(failures, [])
        self.assertEqual(len(entries), 1)
        entries, failures = self.load([self.stub("s.0", day(15))])
        self.assertEqual(entries, [])
        self.assertEqual(failures, ["declared list: stub entry s.0 expires too far "
                                    f"({day(15)}, max 14 days)"])


for _name in [n for n in dir(StrictPairedTests) if n.startswith("test_")]:
    setattr(DeclaredChangeTests, _name, None)  # do not repeat the strict suite


class TodayNewYorkTests(unittest.TestCase):
    """SR20e: a Windows runner without tzdata falls back to the US DST rule."""
    CASES = [("2026-12-03T04:30", "2026-12-02"), ("2026-03-08T06:59", "2026-03-08"),
             ("2026-03-08T07:00", "2026-03-08"), ("2026-11-01T05:30", "2026-11-01"),
             ("2026-07-01T03:59", "2026-06-30")]

    @staticmethod
    def utc(text):
        return datetime.fromisoformat(text).replace(tzinfo=timezone.utc)

    def test_fallback_without_tzdata(self):
        with mock.patch.object(paired, "ZoneInfo", side_effect=ZoneInfoNotFoundError("no tzdata")):
            for now, want in self.CASES:
                with self.subTest(now=now):
                    self.assertEqual(paired._today_new_york(self.utc(now)), want)

    def test_matches_zoneinfo_when_present(self):
        try:
            zone = ZoneInfo("America/New_York")
        except ZoneInfoNotFoundError:
            self.skipTest("no tzdata on this runner")
        for now, _ in self.CASES:
            with self.subTest(now=now):
                self.assertEqual(paired._today_new_york(self.utc(now)),
                                 self.utc(now).astimezone(zone).strftime("%Y-%m-%d"))


if __name__ == "__main__":
    unittest.main()
