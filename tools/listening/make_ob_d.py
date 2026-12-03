#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Build the OB-d / M7 blind listening package from two built checkouts.

Runbook (OB0 release a440d7175659402474290e34a1d63b4404dcaa72; docs/RELEASES.md):
  git worktree add ../ws-before a440d7175659402474290e34a1d63b4404dcaa72
  git worktree add ../ws-after <candidate-sha>
  (cd ../ws-before && python tools/dev.py build --headless)
  (cd ../ws-after  && python tools/dev.py build --headless)
  python tools/listening/make_ob_d.py --before-root ../ws-before --after-root ../ws-after --out ~/ob_d_listen

Renders every bundled patch at both roots with bench/golden/render.py (fixtures from the
after root), maps the WAVs onto tools/listening/manifest_ob_d.json by patch name and calls
package.build. Writes <out>/differences.md (information for the Architect; never fails the
run). Exit 2 on a missing root, renderer or render failure. --out must be outside the repo
and outside both roots.
"""
import argparse
import importlib.util
import json
import platform
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
RENDER_PY = REPO / "bench/golden/render.py"
sys.path.insert(0, str(HERE))
import package  # noqa: E402


class MakeError(Exception):
    pass


def _golden():
    spec = importlib.util.spec_from_file_location("golden_render", RENDER_PY)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def find_renderer(root):
    exe = _golden().binary(root)
    return exe


def machine():
    arch = platform.machine().lower()
    if platform.system() == "Windows":
        return "windows-x64"
    if platform.system() == "Linux":
        return "linux-arm64" if arch in ("aarch64", "arm64") else "linux-x64"
    raise MakeError(f"unsupported platform for render.py --machine: {platform.system()}")


def render_root(root, renderer, coverage_root, work, label):
    wavs, out = work / f"{label}-wavs", work / f"{label}.json"
    cmd = [sys.executable, str(RENDER_PY), "--root", str(root), "--renderer", str(renderer),
           "--keep-wavs", str(wavs), "--coverage-root", str(coverage_root),
           "--out", str(out), "--machine", machine()]
    print(f"rendering {label}: {root}", flush=True)
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise MakeError(f"render failed for {label} root {root} (exit {r.returncode}): "
                        + (r.stderr or r.stdout)[-1500:])
    return wavs, json.loads(out.read_text(encoding="utf-8"))["patches"]


def differences(manifest_items, before_hashes, after_hashes):
    """Return (undeclared differing bundled patches, declared items that do not differ)."""
    declared = {Path(it["patch"]).name for it in manifest_items}
    differing = {k for k in set(before_hashes) | set(after_hashes)
                 if k.startswith("bundled/")
                 and before_hashes.get(k, {}).get("sha256_float32_pcm")
                 != after_hashes.get(k, {}).get("sha256_float32_pcm")}
    undeclared = sorted(k for k in differing if k.split("/", 1)[1] not in declared)
    same = sorted(it["patch"] for it in manifest_items
                  if f"bundled/{Path(it['patch']).name}" not in differing)
    return undeclared, same


def write_differences(out, undeclared, same):
    lines = ["# OB-d differences (information for the Architect; neither list fails the run)", "",
             "## Render hash differs, no manifest item", ""]
    lines += [f"- {k}" for k in undeclared] or ["- none"]
    lines += ["", "## Manifest item whose render does not differ", ""]
    lines += [f"- {k}" for k in same] or ["- none"]
    text = "\n".join(lines) + "\n"
    (out / "differences.md").write_text(text)
    return text


def make(before_root, after_root, out, manifest, seed=None):
    roots = {}
    for label, root in (("before", before_root), ("after", after_root)):
        root = Path(root).resolve()
        if not (root / "apps/studio/patches").is_dir():
            raise MakeError(f"{label} root is not a checkout with bundled patches: {root}")
        exe = find_renderer(root)
        if not exe:
            raise MakeError(f"{label} root has no built wirescape_render (headless build first): {root}")
        roots[label] = (root, exe)
    out = Path(out).resolve()
    for label, tree in (("repo", REPO), ("before root", roots["before"][0]),
                        ("after root", roots["after"][0])):
        if out == tree or tree in out.parents:
            raise MakeError(f"--out must be outside the {label} tree ({tree}): {out}")
    _, items = package.load_manifest(manifest)
    with tempfile.TemporaryDirectory(prefix="ws-ob-d-") as tmp:
        work = Path(tmp)
        rendered = {label: render_root(root, exe, roots["after"][0], work, label)
                    for label, (root, exe) in roots.items()}
        for it in items:
            name = Path(it["patch"]).stem + ".wav"
            for side in ("before", "after"):
                wav = rendered[side][0] / "bundled" / name
                if not wav.is_file():
                    raise MakeError(f"manifest patch {it['patch']} not rendered at {side} root")
                it[side] = str(wav)
        manifest_out = work / "manifest.json"
        manifest_out.write_text(json.dumps({"items": items}))
        key = package.build(manifest_out, out, seed)
        undeclared, same = differences(items, rendered["before"][1], rendered["after"][1])
        print(write_differences(out, undeclared, same))
    return key


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--before-root", required=True, help="built checkout of the before (OB0) release")
    ap.add_argument("--after-root", required=True, help="built checkout of the candidate")
    ap.add_argument("--out", required=True, help="output folder outside the repo and both roots")
    ap.add_argument("--seed", type=int, help="X/Y order seed (default random, recorded in key.json)")
    ap.add_argument("--manifest", default=str(HERE / "manifest_ob_d.json"))
    a = ap.parse_args(argv)
    try:
        key = make(a.before_root, a.after_root, a.out, a.manifest, a.seed)
    except (MakeError, package.PackageError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 2
    print(f"seed {key['seed']}; key in {Path(a.out) / 'key.json'} (keep it unread until done)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
