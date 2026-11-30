#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""S1 (0013 section 8): execution order of the bundled patches, Linux x64 leg.

Builds bench/plan_order/plan_order_probe.cpp against the Release static libs under build/native
(run `python tools/dev.py build --headless` first), runs it on every apps/studio/patches/*.json,
hashes each order (SHA-256 of the module-ID list) and writes facts/code/plan_order/linux-x64.json
and facts/code/plan_order.md. Windows x64 and Linux arm64 rows stay unmeasured: not run here.
"""
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import tempfile
from datetime import datetime
from pathlib import Path
from zoneinfo import ZoneInfo

ROOT = Path(__file__).resolve().parents[2]
PROBE = Path(__file__).with_name("plan_order_probe.cpp")
BUILD = ROOT / "build" / "native"
OUT_JSON = ROOT / "facts/code/plan_order/linux-x64.json"
OUT_MD = ROOT / "facts/code/plan_order.md"


def run(cmd, **kw):
    return subprocess.run(cmd, cwd=ROOT, stdin=subprocess.DEVNULL, capture_output=True,
                          text=True, check=False, **kw)


def build_probe(directory):
    archives = sorted(str(p) for p in BUILD.rglob("*.a")
                      if "nlohmann" not in p.name and "gtest" not in p.name)
    if not archives:
        raise RuntimeError("no Release static libraries under build/native; build first")
    compiler = shutil.which(os.environ.get("CXX", "c++"))
    if not compiler:
        raise RuntimeError("no C++ compiler")
    binary = Path(directory) / "plan_order_probe"
    json_inc = sorted((BUILD / "_deps").glob("nlohmann_json-src/include"))
    cmd = [compiler, "-std=c++17", "-O2", str(PROBE)]
    cmd += ["-Wl,--start-group", *archives, "-Wl,--end-group"]
    for inc in ("sdk/include", "sdk", "engine", "host/document", "engine/control", "host/include"):
        cmd.append("-I" + str(ROOT / inc))
    cmd += ["-I" + str(p) for p in json_inc]
    cmd += ["-pthread", "-ldl", "-o", str(binary)]
    result = run(cmd, timeout=300)
    if result.returncode or not binary.is_file():
        raise RuntimeError("probe compile failed: " + " ".join(result.stderr.split())[-1500:])
    return binary, compiler


def cpu_model():
    try:
        for line in Path("/proc/cpuinfo").read_text().splitlines():
            if line.startswith("model name"):
                return line.split(":", 1)[1].strip()
    except OSError:
        pass
    return platform.processor() or "unknown"


def main():
    commit = run(["git", "rev-parse", "--short", "HEAD"]).stdout.strip()
    rows = []
    with tempfile.TemporaryDirectory(prefix="wirescape-plan-order-") as directory:
        binary, compiler = build_probe(directory)
        version = run([compiler, "--version"]).stdout.splitlines()[0]
        for patch in sorted((ROOT / "apps/studio/patches").glob("*.json")):
            res = run([str(binary), str(patch)], timeout=120)
            row = {"patch": patch.name}
            try:
                if res.returncode:
                    raise ValueError(" ".join(res.stderr.split())[-400:] or "exit %d" % res.returncode)
                rec = json.loads(res.stdout.strip().splitlines()[-1])
            except (ValueError, IndexError) as exc:
                row.update(status="refused", error="probe failed: " + str(exc))
                rows.append(row)
                continue
            if rec["status"] == "ok":
                digest = hashlib.sha256(json.dumps(rec["order"], separators=(",", ":")).encode()).hexdigest()
                row.update(status="ok", order=rec["order"], hash=digest)
            else:
                row.update(status="refused", error=rec["error"])
            rows.append(row)
    record = {
        "SPDX-License-Identifier": "GPL-3.0-only",
        "what": "component execution order the engine settled on, module IDs in order; "
                "hash = SHA-256 of the compact JSON ID list",
        "commit": commit,
        "date_et": datetime.now(ZoneInfo("America/New_York")).strftime("%Y-%m-%d"),
        "machine": {"platform": "linux-x64", "cpu": cpu_model(), "os": platform.platform(),
                    "compiler": version},
        "patches": rows,
    }
    OUT_JSON.parent.mkdir(parents=True, exist_ok=True)
    OUT_JSON.write_text(json.dumps(record, indent=1) + "\n")
    write_md(record)
    print("wrote", OUT_JSON.relative_to(ROOT), "and", OUT_MD.relative_to(ROOT))
    return 0


def write_md(record):
    lines = [
        "<!-- SPDX-License-Identifier: GPL-3.0-only -->",
        "# S1: plan-order hashes of the bundled patches (0013 section 8)",
        "",
        "Component execution order as module IDs; hash = SHA-256 of the compact JSON ID list.",
        "Collector: `python bench/plan_order/plan_order.py`; raw data: `plan_order/linux-x64.json`.",
        "Commit %s, %s, %s, %s." % (record["commit"], record["machine"]["cpu"],
                                    record["machine"]["os"], record["date_et"]),
        "",
        "| Platform | Status | Note |", "|---|---|---|",
        "| linux-x64 | measured | `plan_order/linux-x64.json` |",
        "| windows-x64 | unmeasured | not run by this job; advisory workflow is a separate follow-up |",
        "| linux-arm64 | unmeasured | not run by this job; advisory workflow is a separate follow-up |",
        "", "## linux-x64 per patch", "", "| Patch | Hash or first error |", "|---|---|",
    ]
    for row in record["patches"]:
        lines.append("| %s | %s |" % (row["patch"], "`%s`" % row["hash"] if row["status"] == "ok"
                                      else "refused: " + row["error"].replace("|", "/")))
    OUT_MD.write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    sys.exit(main())
