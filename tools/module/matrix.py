# SPDX-License-Identifier: GPL-3.0-only
"""Demo sweep (A124, M3 r2.4): render every modules/<folder>/demos/*.json at 44.1/48/96 kHz x blocks
16, 17, 48, 128, 512. Each row must be finite, within the case's peak_limit, and byte-identical over two
runs: the checks of wirescape-test T2 part b. Device-free; WAVs go to a temporary directory only.

  python3 tools/module/matrix.py --module <folder> --render build/native/wirescape_render

Exit 0 when no row fails, 1 on any failed row, 2 on a bad folder or case.
`wsmod.py test` still dispatches to run(), MT2's reserved stage, unchanged.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import platform
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
RATES = (44100, 48000, 96000)
BLOCKS = (16, 17, 48, 128, 512)  # 0024 §9.2: 48 is a non-power-of-two the renderer accepts
CASE_KEYS = ("name", "rate", "block", "seconds", "seed", "peak_limit", "patch", "events", "windows",
             "frequencies")
WAV_LIMIT = 20 * 1024 * 1024  # the renderer's WAV size limit, as wirescape-test T2 applies it
# 0024 §9.2 rule 2: a demo row that the renderer refuses is skipped only when the lab's own case
# refuses the same rate/block with the same reason.
LIMIT_CASE = Path("tools/render/cases/adsr-notes.json")


def run(root, folder, layout, messages, args, report):
    """MT2 owns the wsmod `test` matrix; this stub reserves a stable dispatch path."""
    entry = messages["STAGE"]
    report["results"].append({"test": "STAGE", "status": "skip",
                              "what": entry["what"], "where": {"command": "test"},
                              "fix": entry["fix"], "metrics": {}})
    return 4


class Refused(Exception):
    def __init__(self, reason):
        super().__init__(reason)
        self.reason = reason


def load_case(path):
    try:
        case = json.loads(path.read_text(encoding="utf-8"))
    except ValueError as error:
        raise ValueError(f"{path.name}: invalid JSON: {error}")
    missing = [key for key in CASE_KEYS if key not in case]
    if missing:
        raise ValueError(f"{path.name}: missing keys {missing} (lab tools/render/cases format)")
    return case


def resolve_renderer(path, windows=None):
    """The renderer as an executable file. On Windows a path given without `.exe` (as the other tools'
    callers write it) resolves to `<path>.exe`; the path itself wins when it is a file with a suffix."""
    path = Path(path)
    windows = sys.platform == "win32" if windows is None else windows
    if windows and path.suffix.lower() not in (".exe", ".py"):
        exe = path.with_name(path.name + ".exe")
        if exe.is_file():
            return exe
    return path


def renderer_command(path):
    """argv prefix for the renderer: a `.py` stand-in runs under this interpreter (Windows cannot
    execute a script directly: WinError 193); anything else runs as itself."""
    path = Path(path)
    return [sys.executable, str(path)] if path.suffix.lower() == ".py" else [str(path)]


def render(renderer, case, out, rate, block):
    out.mkdir(parents=True, exist_ok=True)
    (out / "patch.json").write_text(json.dumps(case["patch"]), encoding="utf-8")
    (out / "events.json").write_text(json.dumps(case["events"]), encoding="utf-8")
    wav = out / "audio.wav"
    result = subprocess.run([*renderer_command(renderer), "--patch", str(out / "patch.json"),
                             "--script", str(out / "events.json"), "--out", str(wav),
                             "--rate", str(rate), "--block", str(block), "--seconds", str(case["seconds"]),
                             "--seed", str(case["seed"])], capture_output=True, text=True, timeout=600)
    if result.returncode:
        lines = (result.stderr or result.stdout).strip().splitlines()
        raise Refused(lines[-1][-160:] if lines else f"renderer exit {result.returncode}")
    return wav.read_bytes()


def wav_peak(data):
    count = struct.unpack_from("<I", data, 40)[0] // 4
    values = struct.unpack_from(f"<{count}f", data, 44)
    finite = all(math.isfinite(v) for v in values)
    return (max((abs(v) for v in values), default=0.0) if finite else float("nan")), finite


def sweep(root, folder, renderer):
    cases = sorted((Path(root) / "modules" / folder / "demos").glob("*.json"))
    if not cases:
        raise ValueError(f"modules/{folder}/demos has no *.json render case")
    loaded = [(path.name, load_case(path)) for path in cases]
    limit_case = load_case(Path(root) / LIMIT_CASE)
    limits = {}
    rows = []
    with tempfile.TemporaryDirectory(prefix="ws-matrix-") as temp:
        temp = Path(temp)
        for name, case in loaded:
            for rate in RATES:
                for block in BLOCKS:
                    row = {"case": name, "rate": rate, "block": block}
                    work = temp / f"{Path(name).stem}-{rate}-{block}"
                    if case["seconds"] * rate * 8 > WAV_LIMIT:
                        row.update(status="skip", detail="over the renderer's 20 MiB WAV limit")
                        rows.append(row)
                        continue
                    try:
                        a = render(renderer, case, work / "a", rate, block)
                        b = render(renderer, case, work / "b", rate, block)
                    except Refused as error:
                        key = (rate, block)
                        if key not in limits:
                            try:
                                render(renderer, limit_case, temp / f"limit-{rate}-{block}", rate, block)
                                limits[key] = None
                            except Refused as lab:
                                limits[key] = lab.reason
                        same = limits[key] is not None and limits[key] == error.reason
                        row.update(status="skip" if same else "fail", detail=(
                            f"the demo and the lab's {LIMIT_CASE.as_posix()} both refuse ({error.reason})"
                            if same else error.reason))
                        rows.append(row)
                        continue
                    peak, finite = wav_peak(a)
                    row.update(sha256=hashlib.sha256(a).hexdigest(), deterministic=a == b, finite=finite,
                               peak=peak, peak_limit=case["peak_limit"])
                    good = a == b and finite and peak <= case["peak_limit"]
                    row["status"] = "pass" if good else "fail"
                    rows.append(row)
    return rows


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--module", required=True, help="module folder name under modules/")
    parser.add_argument("--render", required=True, type=Path, help="path to the built wirescape_render")
    parser.add_argument("--root", type=Path, default=ROOT, help=argparse.SUPPRESS)
    parser.add_argument("--json", type=Path, help="also write the rows as JSON to this file")
    args = parser.parse_args(argv)
    renderer = resolve_renderer(args.render)
    if not renderer.is_file():
        parser.exit(2, f"renderer not found: {args.render}\n")
    try:
        rows = sweep(args.root, args.module, renderer.resolve())
    except ValueError as error:
        parser.exit(2, f"{error}\n")
    for row in rows:
        extra = (f"peak {row['peak']:.6g} <= {row['peak_limit']} finite={str(row['finite']).lower()} "
                 f"deterministic={str(row['deterministic']).lower()} sha256 {row['sha256'][:12]}"
                 if "sha256" in row else row.get("detail", ""))
        print(f"{row['status'].upper():4} {row['case']} {row['rate']} Hz block {row['block']}: {extra}")
    counts = {status: sum(r["status"] == status for r in rows) for status in ("pass", "fail", "skip")}
    host = f"{platform.system().lower()}-{platform.machine().lower()}"
    print(f"matrix modules/{args.module}: {counts['pass']} pass, {counts['fail']} fail, {counts['skip']} skip "
          f"on {host}; other platforms' sweep rows are unmeasured unless a T2 run exists")
    if args.json:
        args.json.write_text(json.dumps({"module": args.module, "platform": host, "rows": rows},
                                        indent=1, sort_keys=True) + "\n", encoding="utf-8")
    return 1 if counts["fail"] else 0


if __name__ == "__main__":
    sys.exit(main())
