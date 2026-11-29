# SPDX-License-Identifier: GPL-3.0-only
"""Exit 1 and list the files that fall outside the task's path globs."""
import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from block import glob_match  # noqa: E402


def normalise(path):
    """A repository-relative path without `./`; None when it is empty, absolute or contains `..`."""
    path = path.strip().replace("\\", "/")
    while path.startswith("./"):
        path = path[2:]
    if not path or path.startswith("/") or ".." in path.split("/"):
        return None
    return path


def check(files, globs):
    """Files outside every glob (invalid paths are always outside), in input order."""
    outside = []
    for f in files:
        norm = normalise(f)
        if norm is None or not any(glob_match(norm, g.strip()) for g in globs if g.strip()):
            outside.append(f)
    return outside


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--paths", required=True, help="comma-separated globs, as in the task block")
    ap.add_argument("--files", nargs="*", default=[], help="changed files; '-' reads one path per line from stdin")
    args = ap.parse_args(argv)
    globs = [g for g in args.paths.split(",") if g.strip()]
    files = []
    for f in args.files:
        files += [ln for ln in sys.stdin.read().splitlines() if ln.strip()] if f == "-" else [f]
    bad = check(files, globs)
    for f in bad:
        print(f)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
