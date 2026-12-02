#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""S1 (0013 section 8): execution order of the bundled patches, one platform per run.

Builds bench/plan_order/plan_order_probe.cpp against the Release static libs under build/native
(run `python tools/dev.py build --headless` first), runs it on every apps/studio/patches/*.json,
hashes each order (SHA-256 of the module-ID list) and writes facts/code/plan_order/<platform>.json
(--platform, default detected; MSVC cl.exe + *.lib on Windows) and regenerates facts/code/plan_order.md
from every platform file present. A platform not run stays unmeasured.
"""
import argparse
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
OUT_MD = ROOT / "facts/code/plan_order.md"


def run(cmd, **kw):
    return subprocess.run(cmd, cwd=ROOT, stdin=subprocess.DEVNULL, capture_output=True,
                          text=True, check=False, **kw)


PLATFORMS = ("linux-x64", "linux-arm64", "windows-x64")
INCLUDES = ("sdk/include", "sdk", "engine", "host/document", "engine/control", "host/include")


def detect_platform(system=None, machine=None):
    """Map platform.system()/machine() to one of PLATFORMS; raise ValueError when none fits."""
    system = (system or platform.system()).lower()
    machine = (machine or platform.machine()).lower()
    arch = {"x86_64": "x64", "amd64": "x64", "x64": "x64", "aarch64": "arm64", "arm64": "arm64"}.get(machine)
    name = {"linux": "linux", "windows": "windows"}.get(system)
    found = "%s-%s" % (name, arch)
    if found not in PLATFORMS:
        raise ValueError("unsupported platform %s/%s" % (system, machine))
    return found


def out_json(plat):
    return ROOT / "facts/code/plan_order" / (plat + ".json")


def build_probe(directory, plat=None):
    plat = plat or detect_platform()
    json_inc = sorted((BUILD / "_deps").glob("nlohmann_json-src/include"))
    if plat.startswith("windows"):
        libs = sorted(str(p) for p in BUILD.rglob("*.lib")
                      if "nlohmann" not in p.name and "gtest" not in p.name)
        if not libs:
            raise RuntimeError("no Release static libraries under build/native; build first")
        compiler = shutil.which("cl")
        if not compiler:
            raise RuntimeError("cl.exe not found; run from a Visual Studio developer prompt")
        binary = Path(directory) / "plan_order_probe.exe"
        cmd = [compiler, "/nologo", "/std:c++17", "/EHsc", "/O2", "/MD", str(PROBE)]
        cmd += ["/I" + str(ROOT / inc) for inc in INCLUDES] + ["/I" + str(p) for p in json_inc]
        cmd += ["/Fo" + str(Path(directory)) + os.sep, "/Fe" + str(binary), "/link", *libs]
    else:
        archives = sorted(str(p) for p in BUILD.rglob("*.a")
                          if "nlohmann" not in p.name and "gtest" not in p.name)
        if not archives:
            raise RuntimeError("no Release static libraries under build/native; build first")
        compiler = shutil.which(os.environ.get("CXX", "c++"))
        if not compiler:
            raise RuntimeError("no C++ compiler")
        binary = Path(directory) / "plan_order_probe"
        cmd = [compiler, "-std=c++17", "-O2", str(PROBE)]
        cmd += ["-Wl,--start-group", *archives, "-Wl,--end-group"]
        cmd += ["-I" + str(ROOT / inc) for inc in INCLUDES]
        cmd += ["-I" + str(p) for p in json_inc]
        cmd += ["-pthread", "-ldl", "-o", str(binary)]
    result = run(cmd, timeout=300)
    if result.returncode or not binary.is_file():
        err = result.stderr or result.stdout
        raise RuntimeError("probe compile failed: " + " ".join(err.split())[-1500:])
    return binary, compiler


def compiler_version(compiler, plat):
    if plat.startswith("windows"):
        res = run([compiler])  # cl prints its banner to stderr
        return (res.stderr.splitlines() or ["cl"])[0].strip()
    return (run([compiler, "--version"]).stdout.splitlines() or [compiler])[0]


def cpu_model():
    try:
        for line in Path("/proc/cpuinfo").read_text().splitlines():
            if line.startswith("model name"):
                return line.split(":", 1)[1].strip()
    except OSError:
        pass
    return platform.processor() or "unknown"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--platform", choices=PLATFORMS, default=None,
                    help="platform name to record (default: detected)")
    args = ap.parse_args(argv)
    try:
        plat = args.platform or detect_platform()
    except ValueError as exc:
        ap.error(str(exc))
    commit = run(["git", "rev-parse", "--short", "HEAD"]).stdout.strip()
    rows = []
    with tempfile.TemporaryDirectory(prefix="wirescape-plan-order-") as directory:
        binary, compiler = build_probe(directory, plat)
        version = compiler_version(compiler, plat)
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
        "machine": {"platform": plat, "cpu": cpu_model(), "os": platform.platform(),
                    "compiler": version},
        "patches": rows,
    }
    target = out_json(plat)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(json.dumps(record, indent=1) + "\n")
    OUT_MD.write_text(render_md(load_records(target.parent)))
    print("wrote", target.relative_to(ROOT), "and", OUT_MD.relative_to(ROOT))
    return 0


def load_records(directory):
    """{platform: record} for every <platform>.json present in directory."""
    out = {}
    for plat in PLATFORMS:
        path = Path(directory) / (plat + ".json")
        if path.is_file():
            out[plat] = json.loads(path.read_text())
    return out


def render_md(records):
    lines = [
        "<!-- SPDX-License-Identifier: GPL-3.0-only -->",
        "# S1: plan-order hashes of the bundled patches (0013 section 8)",
        "",
        "Component execution order as module IDs; hash = SHA-256 of the compact JSON ID list.",
        "Collector: `python bench/plan_order/plan_order.py` (one platform per run, raw data in",
        "`plan_order/<platform>.json`). This file is regenerated from every platform file present.",
        "",
        "| Platform | Status | Note |", "|---|---|---|",
    ]
    for plat in PLATFORMS:
        rec = records.get(plat)
        if rec:
            m = rec["machine"]
            lines.append("| %s | measured | `plan_order/%s.json`; commit %s, %s, %s, %s |" % (
                plat, plat, rec["commit"], m.get("cpu", "unknown"), m.get("os", "unknown"), rec["date_et"]))
        else:
            lines.append("| %s | unmeasured | not run; no `plan_order/%s.json` |" % (plat, plat))
    measured = [p for p in PLATFORMS if p in records]
    lines += ["", "## Per patch", ""]
    if not measured:
        lines.append("No platform measured.")
        return "\n".join(lines) + "\n"
    lines += ["| Patch | " + " | ".join(measured) + " | equal |",
              "|---|" + "---|" * (len(measured) + 1)]
    names = sorted({r["patch"] for rec in records.values() for r in rec["patches"]})
    for name in names:
        cells, values = [], []
        for plat in measured:
            row = next((r for r in records[plat]["patches"] if r["patch"] == name), None)
            if row is None:
                cells.append("missing")
                values.append(None)
            elif row["status"] == "ok":
                cells.append("`%s`" % row["hash"])
                values.append(row["hash"])
            else:
                cells.append("refused: " + row["error"].replace("|", "/"))
                values.append(None)
        if len(measured) == 1:
            equal = "one platform"
        elif None in values:
            equal = "no"
        else:
            equal = "yes" if len(set(values)) == 1 else "no"
        lines.append("| %s | %s | %s |" % (name, " | ".join(cells), equal))
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    sys.exit(main())
