# SPDX-License-Identifier: GPL-3.0-only
"""SDK headers never use a bare std::min( / std::max( or std::min< / std::max<.

windows.h defines min/max macros, so a module that includes it before an SDK
header fails to build under MSVC unless the call is written (std::min)(...).
"""
import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
SDK = REPO / "sdk"

# std::min or std::max immediately followed by "(" or "<"; a parenthesised
# form "(std::min)" has ")" right after the name, so it does not match.
BARE = re.compile(r"std::(?:min|max)(?=[(<])")


def _strip_line_comment(line: str) -> str:
    idx = line.find("//")
    return line if idx < 0 else line[:idx]


def find_bare_uses(root: Path):
    hits = []
    for path in sorted(root.rglob("*")):
        if path.suffix not in (".h", ".hpp") or not path.is_file():
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for lineno, line in enumerate(text.splitlines(), start=1):
            code = _strip_line_comment(line)
            for m in BARE.finditer(code):
                hits.append((path.relative_to(REPO).as_posix(), lineno, line.strip()))
    return hits


class SdkMinMaxTest(unittest.TestCase):
    def test_no_bare_std_min_max_in_sdk_headers(self):
        hits = find_bare_uses(SDK)
        msg = "\n".join(f"{f}:{n}: {src}" for f, n, src in hits)
        self.assertEqual(
            hits, [],
            "bare std::min/std::max in SDK headers (write (std::min)(...)):\n" + msg,
        )

    def test_scan_detects_bare_use(self):
        # The rule must fire on a bare call and on the template form.
        self.assertTrue(BARE.search("x = std::min(a, b);"))
        self.assertTrue(BARE.search("x = std::max<int>(a, b);"))

    def test_scan_ignores_parenthesised_and_comments(self):
        self.assertIsNone(BARE.search("x = (std::min)(a, b);"))
        self.assertIsNone(BARE.search("x = (std::max)(a, b);"))
        self.assertEqual(_strip_line_comment("// std::min(a,b)"), "")


if __name__ == "__main__":
    unittest.main()
