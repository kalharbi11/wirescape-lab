#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Checker for facts/code/plan_order (S1, 0013 section 8). Run: python bench/plan_order/test_plan_order.py"""
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

import plan_order

ROOT = Path(__file__).resolve().parents[2]
HEX64 = re.compile(r"^[0-9a-f]{64}$")


def check_record(record, text):
    """Return a list of problems for one linux-x64.json style record."""
    problems = []
    if "SPDX-License-Identifier" not in record:
        problems.append("missing SPDX-License-Identifier")
    for key in ("commit", "date_et", "machine"):
        if not record.get(key):
            problems.append("missing " + key)
    patches = record.get("patches")
    if not isinstance(patches, list) or not patches:
        return problems + ["missing patches list"]
    for row in patches:
        name = row.get("patch", "?")
        if row.get("status") == "ok":
            if not HEX64.match(str(row.get("hash", ""))):
                problems.append(name + ": hash is not 64 hex")
            if not row.get("order"):
                problems.append(name + ": empty order")
        elif row.get("status") == "refused":
            if not row.get("error"):
                problems.append(name + ": refused without first error")
        else:
            problems.append(name + ": bad status")
    return problems


def md_rows_without_json(md_text, json_dir):
    """A platform row (first cell like linux-x64) that is measured or has a hash needs its JSON."""
    problems = []
    for line in md_text.splitlines():
        if not line.startswith("|"):
            continue
        cells = [c.strip() for c in line.strip("|").split("|")]
        if not re.match(r"^[a-z]+-[a-z0-9]+$", cells[0]):
            continue
        if (len(cells) > 1 and cells[1] == "measured") or re.search(r"[0-9a-f]{64}", line):
            if not (json_dir / (cells[0] + ".json")).is_file():
                problems.append("row for " + cells[0] + " has numbers but no JSON")
    return problems


SAMPLE = {
    "SPDX-License-Identifier": "GPL-3.0-only", "commit": "abc1234", "date_et": "2026-11-30",
    "machine": {"cpu": "x"}, "patches": [
        {"patch": "a.json", "status": "ok", "order": [1, 2], "hash": "0" * 64},
        {"patch": "b.json", "status": "refused", "error": "bad"}]}


def rec(plat, hashes):
    rows = [{"patch": n, "status": "ok", "order": [1], "hash": h} for n, h in hashes.items()]
    return {"commit": "abc1234", "date_et": "2026-12-01", "patches": rows,
            "machine": {"platform": plat, "cpu": "cpu-" + plat, "os": "os-" + plat}}


class ProbeAccess(unittest.TestCase):
    """#1122: Engine::p_ is private by class default; the probe reads it through a bench-local
    explicit-instantiation accessor with a hidden friend, never an access macro."""
    SRC = plan_order.PROBE.read_text()
    CODE = re.sub(r"//[^\n]*", "", SRC)

    def test_no_access_macros(self):
        self.assertIsNone(re.search(r"#\s*define\s+(private|protected|class|struct)\b", self.CODE))
        self.assertIsNone(re.search(r"#\s*undef\s+(private|protected|class)\b", self.CODE))

    def test_explicit_instantiation_of_member_pointer(self):
        self.assertRegex(self.CODE, r"template\s+struct\s+\w+\s*<\s*&\s*wirescape::engine2::Engine::p_\s*>\s*;")

    def test_hidden_friend_accessor(self):
        self.assertRegex(self.CODE, r"template\s*<\s*auto\s+\w+\s*>\s*struct")
        self.assertRegex(self.CODE, r"friend\s+auto\s+engine_impl_member\s*\(")
        self.assertRegex(self.CODE, r"\.\*\s*engine_impl_member\s*\(")
        self.assertNotRegex(self.CODE, r"\.\s*p_\b|->\s*p_\b")


class PlanOrder(unittest.TestCase):
    def test_detect_platform(self):
        d = plan_order.detect_platform
        self.assertEqual(d("Linux", "x86_64"), "linux-x64")
        self.assertEqual(d("Linux", "aarch64"), "linux-arm64")
        self.assertEqual(d("Windows", "AMD64"), "windows-x64")
        with self.assertRaises(ValueError):
            d("Darwin", "arm64")

    def test_unknown_platform_refused(self):
        with self.assertRaises(SystemExit):
            plan_order.main(["--platform", "macos-arm64"])

    def test_md_one_platform(self):
        md = plan_order.render_md({"linux-x64": rec("linux-x64", {"a.json": "1" * 64})})
        self.assertRegex(md, r"linux-x64 \| measured")
        self.assertRegex(md, r"windows-x64 \| unmeasured")
        self.assertRegex(md, r"a\.json \|[^\n]*one platform \|")

    def test_md_two_and_three_platforms(self):
        h = {"a.json": "1" * 64, "b.json": "2" * 64}
        two = {"linux-x64": rec("linux-x64", h), "windows-x64": rec("windows-x64", h)}
        md = plan_order.render_md(two)
        self.assertRegex(md, r"\| Patch \| linux-x64 \| windows-x64 \| equal \|")
        self.assertRegex(md, r"linux-arm64 \| unmeasured")
        self.assertEqual(md.count("| yes |"), 2)
        diff = dict(h, **{"b.json": "3" * 64})
        three = dict(two, **{"linux-arm64": rec("linux-arm64", diff)})
        md = plan_order.render_md(three)
        self.assertRegex(md, r"a\.json \|[^\n]*\| yes \|")
        self.assertRegex(md, r"b\.json \|[^\n]*\| no \|")
        self.assertNotIn("unmeasured", md)

    def test_load_records_only_present(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / "linux-arm64.json").write_text(json.dumps(rec("linux-arm64", {"a.json": "1" * 64})))
            self.assertEqual(list(plan_order.load_records(d)), ["linux-arm64"])

    def test_sample_ok(self):
        self.assertEqual(check_record(SAMPLE, ""), [])

    def test_sample_bad(self):
        bad = json.loads(json.dumps(SAMPLE))
        bad["patches"][0]["hash"] = "xyz"
        del bad["commit"]
        del bad["SPDX-License-Identifier"]
        self.assertEqual(len(check_record(bad, "")), 3)

    def test_md_row_without_json(self):
        md = "| platform | n |\n|---|---|\n| nowhere-x | " + "a" * 64 + " |\n"
        self.assertTrue(md_rows_without_json(md, ROOT / "facts/code/plan_order"))

    def test_real_file(self):
        path = ROOT / "facts/code/plan_order/linux-x64.json"
        self.assertTrue(path.is_file(), "facts/code/plan_order/linux-x64.json missing")
        text = path.read_text()
        self.assertEqual(check_record(json.loads(text), text), [])
        md = (ROOT / "facts/code/plan_order.md").read_text()
        self.assertIn("SPDX-License-Identifier", md)
        self.assertEqual(md_rows_without_json(md, ROOT / "facts/code/plan_order"), [])
        for platform in ("windows-x64", "linux-arm64"):
            self.assertRegex(md, platform + r"[^\n]*unmeasured")


if __name__ == "__main__":
    sys.exit(0 if unittest.main(exit=False).result.wasSuccessful() else 1)
