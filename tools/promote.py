# SPDX-License-Identifier: GPL-3.0-only
"""Promote one wirescape-test module folder into the lab (A124, M3 r2.4).

Copy (run locally, then commit the result):
  python3 tools/promote.py --source <wirescape-test checkout> --commit <sha40> --module <folder>
copies modules/<folder>/** byte-for-byte from that commit, except module.json (A124: the only
exclusion), reruns tools/gen_ui_catalogue.py and prints a PR-body block: the commit, every copied file
with its SHA-256, and the S0 (host/sidecar/testdata/s0_catalogue.ndjson) byte change.

Verify (evidence, on the promotion PR):
  python3 tools/promote.py --verify --commit <sha40> --module <folder>
fetches the public kalharbi11/wirescape-test at that commit (read-only HTTPS) and fails on any byte
difference with the lab's modules/<folder>/. For an override (the folder exists on the PR base) it also
fails when the base folder differs from that folder at the commit's LAB_PIN, and prints the diff: a
promotion must never revert a lab fix; the fix is a rebase in wirescape-test.
"""
import argparse
import difflib
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TEST_REPO = "kalharbi11/wirescape-test"
EXCLUDED = ("module.json",)  # A124: the only exclusion, until wirescape-test drops it
SIDECAR = "apps/studio/public/catalogue-presentation.json"
PINS = "tools/foundation/fixtures/promotion_pins.json"
DESCRIPTIONS = "tools/mb1/manifest_descriptions.json"
S0 = "host/sidecar/testdata/s0_catalogue.ndjson"
GENERATED = ("apps/studio/public/wirescape_modules.json", "tools/foundation/fixtures/known_module_ids.txt",
             "tools/mb1/descriptor_inventory.json", "apps/studio/public/panels/")
FOLDER_RE = re.compile(r"[a-z0-9_]+")
SHA_RE = re.compile(r"[0-9a-f]{40}")


class Refused(Exception):
    pass


def git(cwd, *args, binary=False):
    result = subprocess.run(["git", "-c", "core.autocrlf=false", *args], cwd=cwd, capture_output=True,
                            timeout=600)
    if result.returncode:
        raise Refused(f"git {' '.join(args)} failed: {result.stderr.decode('utf-8', 'replace').strip()}")
    return result.stdout if binary else result.stdout.decode("utf-8")


def check_names(commit, folder):
    if not SHA_RE.fullmatch(commit or ""):
        raise Refused("--commit needs a full 40-hex commit SHA")
    if not FOLDER_RE.fullmatch(folder or ""):
        raise Refused("--module needs a module folder name ([a-z0-9_]+)")


def tree_files(repo, commit, folder, exclude=EXCLUDED):
    """{path relative to modules/<folder>: bytes} at <commit>, without the excluded top-level files."""
    prefix = f"modules/{folder}/"
    files = {}
    for entry in git(repo, "ls-tree", "-r", "-z", "--full-tree", commit, "--", prefix).split("\0"):
        if not entry:
            continue
        meta, path = entry.split("\t", 1)
        mode, kind, blob = meta.split()
        if kind != "blob" or mode not in ("100644", "100755"):
            raise Refused(f"{path}: {kind} {mode} is not a regular file; refusing to promote it")
        relative = path[len(prefix):]
        if relative in exclude:
            continue
        files[relative] = git(repo, "cat-file", "blob", blob, binary=True)
    return files


def worktree_files(root, folder, exclude=EXCLUDED):
    base = Path(root) / "modules" / folder
    if not base.is_dir():
        return {}
    return {p.relative_to(base).as_posix(): p.read_bytes() for p in sorted(base.rglob("*"))
            if p.is_file() and p.relative_to(base).as_posix() not in exclude
            and "__pycache__" not in p.relative_to(base).parts}


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def copy_module(root, source, commit, folder):
    """Make lab modules/<folder>/ equal the commit's folder (module.json excluded). Returns (files, removed)."""
    check_names(commit, folder)
    files = tree_files(source, commit, folder)
    if not files:
        raise Refused(f"modules/{folder}/ has no files at {commit[:7]} in {source}")
    dest = Path(root) / "modules" / folder
    removed = sorted(set(worktree_files(root, folder)) - set(files))
    for relative in removed:
        (dest / relative).unlink()
    for relative, data in files.items():
        path = dest / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    for path in sorted(dest.rglob("*"), reverse=True):
        if path.is_dir() and not any(path.iterdir()):
            path.rmdir()
    return files, removed


def s0_change(root):
    """The S0 byte change against HEAD: S0 has no generator (I7 wire contract), so it is listed, not made."""
    path = Path(root) / S0
    new = path.read_bytes()
    try:
        old = git(root, "show", f"HEAD:{S0}", binary=True)
    except Refused:
        old = b""
    if old == new:
        return (f"S0 `{S0}`: unchanged ({len(new)} bytes, sha256 {sha256(new)}). If the module changes the "
                "catalogue, update it from the sidecar snapshot test and rerun this command.")
    def ids(data):
        try:
            return {m["id"]: m for m in json.loads(data.decode("utf-8") or "{}").get("modules", [])}
        except ValueError:
            return {}
    before, after = ids(old), ids(new)
    added = sorted(set(after) - set(before))
    removed = sorted(set(before) - set(after))
    changed = sorted(i for i in set(before) & set(after) if before[i] != after[i])
    return (f"S0 `{S0}`: {len(old)} -> {len(new)} bytes ({len(new) - len(old):+d}), sha256 {sha256(old)} -> "
            f"{sha256(new)}; modules added {added}, removed {removed}, changed {changed}")


def pr_block(commit, folder, files, removed, generated, s0, migration=()):
    lines = [f"**Promotion:** `modules/{folder}/` from `{TEST_REPO}@{commit}` (byte copy; excluded: "
             + ", ".join(f"`{name}`" for name in EXCLUDED) + ", A124)", "",
             "| File | SHA-256 |", "|---|---|"]
    lines += [f"| `modules/{folder}/{name}` | `{sha256(data)}` |" for name, data in sorted(files.items())]
    if removed:
        lines += ["", "Removed from the lab folder (not in the commit): "
                  + ", ".join(f"`modules/{folder}/{name}`" for name in removed)]
    lines += ["", "Generated files changed: " + (", ".join(f"`{name}`" for name in generated) or "none"),
              "", s0, "",
              "Migration: " + ("; ".join(migration) or "none"), "",
              f"Verify: `python3 tools/promote.py --verify --commit {commit} --module {folder}`",
              "", "### Findings",
              "- SDK: ",
              "- Registration: ",
              "- Tests (lab / wirescape-test): ",
              f"- wirescape-test SHA used: {commit}",
              "- Manual steps: ",
              "- CI: ",
              "### First touch",
              "- Defaults on first drop-in (useful sound or pattern / silence / screech): ",
              "- Names and units read: ",
              "- Presets: "]
    return "\n".join(lines)


def migrate_pins(root, folder):
    """A125 frozen-stock migration, run after the byte copy. Returns the list of edits made (empty: none).

    When modules/<folder>/presentation.json has an id with an entry in the stock sidecar: remove that entry's
    lines (every other byte stays), drop the ID from frozen_stock_ids, add the folder to promoted_presentation.
    A STOCK_PANELS ID is only reported (A125 panel migration is a reviewed hand step)."""
    root = Path(root)
    presentation = root / "modules" / folder / "presentation.json"
    if not presentation.is_file():
        return []
    identity = json.loads(presentation.read_text(encoding="utf-8")).get("id")
    sidecar = root / SIDECAR
    if not identity or not sidecar.is_file():
        return []
    lines = sidecar.read_bytes().decode("utf-8").splitlines(keepends=True)
    start_re = re.compile(r'  \{"id":\s*"')
    starts = [i for i, line in enumerate(lines) if start_re.match(line)]
    mine = [i for i in starts if re.match(r'  \{"id":\s*' + re.escape(json.dumps(identity)), lines[i])]
    if not mine:
        return []
    first = mine[0]
    later = [i for i in starts if i > first]
    end = later[0] if later else next(i for i in range(first + 1, len(lines)) if lines[i].startswith(" ]"))
    block = lines[first:end]
    kept = lines[:first] + lines[end:]
    if not later:  # the removed entry was last: the new last entry loses its comma
        prev = first - 1
        text = kept[prev].rstrip("\r\n")
        if not text.endswith("},"):
            raise Refused(f"cannot find the comma of the entry before {identity} in {SIDECAR}")
        kept[prev] = text[:-1] + kept[prev][len(text):]
    new = "".join(kept)
    json.loads(new)
    sidecar.write_bytes(new.encode("utf-8"))
    edits = [f"removed {len(block)} line(s) of `{identity}` from `{SIDECAR}`"]
    pins_path = root / PINS
    pins = json.loads(pins_path.read_text(encoding="utf-8"))
    if identity in pins["frozen_stock_ids"]:
        pins["frozen_stock_ids"].remove(identity)
        edits.append(f"`{identity}` out of frozen_stock_ids")
    if folder not in pins["promoted_presentation"]:
        pins["promoted_presentation"] = sorted([*pins["promoted_presentation"], folder])
        edits.append(f"`{folder}` into promoted_presentation")
    pins_path.write_text(json.dumps(pins, indent=2) + "\n", encoding="utf-8")
    if identity in stock_panels(root):
        print(f"manual: STOCK_PANELS {identity}")
    return edits


def descriptions_text(data):
    """The bytes of manifest_descriptions.json: round-trips the committed file byte for byte."""
    return json.dumps(data, indent=2, ensure_ascii=False) + "\n"


def migrate_descriptions(root, folder):
    """A97 migration (A260(3)), run after the byte copy. Returns the list of edits made (empty: none).

    When DESCRIPTIONS has the key modules/<folder>, its value becomes the first non-empty line after the first
    '# ' title line of modules/<folder>/README.md (the rule of test_a97_manifest_descriptions_survive). Keys are
    never added or removed; the file is written only when the value changes."""
    root = Path(root)
    path = root / DESCRIPTIONS
    readme = root / "modules" / folder / "README.md"
    key = f"modules/{folder}"
    if not path.is_file() or not readme.is_file():
        return []
    data = json.loads(path.read_text(encoding="utf-8"))
    if key not in data:
        return []
    lines = readme.read_text(encoding="utf-8").splitlines()
    title = next((i for i, line in enumerate(lines) if line.startswith("# ")), None)
    if title is None:
        raise Refused(f"{key}/README.md has no '# ' title line")
    description = next((line for line in lines[title + 1:] if line.strip()), None)
    if description is None:
        raise Refused(f"{key}/README.md has no description line after its title")
    if data[key] == description:
        return []
    data[key] = description
    path.write_bytes(descriptions_text(data).encode("utf-8"))
    return [f"A97 description of `{key}` follows README"]


def stock_panels(root):
    path = Path(root) / "tools/gen_ui_catalogue.py"
    found = re.search(r"STOCK_PANELS = \((.*?)\n\)", path.read_text(encoding="utf-8"), re.S) if path.is_file() else None
    return re.findall(r"'([^']+)'", found[1]) if found else []


def generated_changes(root):
    out = git(root, "status", "--porcelain=v1", "--untracked-files=all", "--", *GENERATED)
    return sorted(line[3:] for line in out.splitlines() if line)


def regenerate(root, describe=None, build_dir=None):
    """Rebuild wire-describe (unless given) and run the generator, so new modules are discovered."""
    if describe is None:
        build_dir = Path(build_dir or Path(root) / "build/native")
        configure = ["cmake", "-S", str(Path(root) / "native"), "-B", str(build_dir)]
        cache = Path(root) / "build/deps-cache/fetchcontent.cmake"  # tools/cloud/git_deps.py, as dev.py uses it
        if cache.is_file():
            configure[1:1] = ["-C", str(cache)]
        subprocess.run(configure, check=True)
        subprocess.run(["cmake", "--build", str(build_dir), "--target", "wire-describe"], check=True)
        describe = build_dir / ("wire-describe.exe" if os.name == "nt" else "wire-describe")
    subprocess.run([sys.executable, str(Path(root) / "tools/gen_ui_catalogue.py"), "--describe", str(describe)],
                   check=True)


def read_pin(data):
    values = {}
    for line in data.decode("utf-8").splitlines():
        line = line.strip()
        if line and not line.startswith("#") and "=" in line:
            key, value = line.split("=", 1)
            values[key.strip()] = value.strip()
    repo, commit = values.get("repo", ""), values.get("commit", "")
    if not re.fullmatch(r"[\w.-]+/[\w.-]+", repo) or not SHA_RE.fullmatch(commit):
        raise Refused("LAB_PIN needs repo=<owner>/<name> and a full 40-hex commit=")
    return repo, commit


def fetch(repo, url, ref, depth=True):
    git(repo, "fetch", "-q", *(["--depth", "1"] if depth else []), url, ref)
    return git(repo, "rev-parse", "FETCH_HEAD").strip()


def describe_diff(label_a, a, label_b, b):
    out = []
    for name in sorted(set(a) | set(b)):
        if a.get(name) == b.get(name):
            continue
        if name not in a or name not in b:
            out.append(f"only in {label_a if name in a else label_b}: {name}")
            continue
        text = []
        try:
            text = list(difflib.unified_diff(a[name].decode("utf-8").splitlines(), b[name].decode("utf-8").splitlines(),
                                             f"{label_a}/{name}", f"{label_b}/{name}", lineterm=""))
        except UnicodeDecodeError:
            pass
        # Bytes decide; a line-ending-only change has no text diff but is still a difference.
        out.append(f"bytes differ: {name} (sha256 {sha256(a[name])[:12]} vs {sha256(b[name])[:12]})")
        out.extend(text)
    return out


def verify(root, commit, folder, test_url=None, lab_url=None, base="main"):
    """Return a list of problems (empty: verified)."""
    check_names(commit, folder)
    test_url = test_url or f"https://github.com/{TEST_REPO}.git"
    problems = []
    with tempfile.TemporaryDirectory(prefix="ws-promote-") as temp:
        repo = Path(temp)
        git(repo, "init", "-q")
        fetched = fetch(repo, test_url, commit)
        if fetched != commit:
            raise Refused(f"fetched {fetched}, not {commit}")
        expected = tree_files(repo, commit, folder)
        if not expected:
            raise Refused(f"modules/{folder}/ has no files at {TEST_REPO}@{commit[:7]}")
        actual = worktree_files(root, folder)
        diff = describe_diff(f"{TEST_REPO}@{commit[:7]}", expected, "lab", actual)
        if diff:
            problems.append(f"modules/{folder}/ differs from {TEST_REPO}@{commit[:7]} (module.json excluded):")
            problems.extend("  " + line for line in diff)
        lab_repo, pin = read_pin(git(repo, "show", f"{commit}:LAB_PIN", binary=True))
        lab_url = lab_url or f"https://github.com/{lab_repo}.git"
        base_sha = fetch(repo, lab_url, base)
        on_base = tree_files(repo, base_sha, folder)
        if on_base:
            fetch(repo, lab_url, pin)
            at_pin = tree_files(repo, pin, folder)
            stale = describe_diff(f"lab@{pin[:7]} (LAB_PIN)", at_pin, f"lab@{base_sha[:7]} ({base})", on_base)
            if stale:
                problems.append(f"override is stale: lab modules/{folder}/ on {base} ({base_sha[:7]}) differs from "
                                f"that folder at the commit's LAB_PIN {pin[:7]}; rebase in wirescape-test "
                                "(a promotion never reverts a lab fix):")
                problems.extend("  " + line for line in stale)
            freshness = f"override, base {base_sha[:7]} equals LAB_PIN {pin[:7]}" if not stale else "override, STALE"
        else:
            freshness = f"new module (not on {base} {base_sha[:7]})"
    print(f"verify modules/{folder}/ against {TEST_REPO}@{commit}: {len(expected)} file(s) compared, "
          f"module.json excluded; {freshness}")
    return problems


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--module", required=True)
    parser.add_argument("--source", type=Path, help="wirescape-test checkout to copy from")
    parser.add_argument("--verify", action="store_true")
    parser.add_argument("--describe", type=Path, help="prebuilt wire-describe that already sees the new folder")
    parser.add_argument("--build-dir", type=Path, help="build directory for wire-describe (default build/native)")
    parser.add_argument("--base", default="main", help="lab ref the PR merges into (default main)")
    parser.add_argument("--test-url", help=argparse.SUPPRESS)
    parser.add_argument("--lab-url", help=argparse.SUPPRESS)
    parser.add_argument("--root", type=Path, default=ROOT, help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    try:
        if args.verify:
            if args.source:
                parser.error("--verify fetches the public repo; do not pass --source")
            problems = verify(args.root, args.commit, args.module, args.test_url, args.lab_url, args.base)
            for line in problems:
                print(line)
            print("FAIL" if problems else "PASS: byte-identical; override fresh or new module")
            return 1 if problems else 0
        if not args.source:
            parser.error("copy mode needs --source <wirescape-test checkout>")
        files, removed = copy_module(args.root, args.source.resolve(), args.commit, args.module)
        migration = migrate_pins(args.root, args.module) + migrate_descriptions(args.root, args.module)
        regenerate(args.root, args.describe, args.build_dir)
        print(pr_block(args.commit, args.module, files, removed, generated_changes(args.root), s0_change(args.root),
                       migration))
        return 0
    except (Refused, subprocess.CalledProcessError, OSError) as error:
        print(f"refused: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
