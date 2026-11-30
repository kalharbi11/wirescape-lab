# SPDX-License-Identifier: GPL-3.0-only
"""SDK headers must not pass a bare WS2_* macro to (std::min)/(std::max).

On arm-none-eabi uint32_t is unsigned long, while WS2_* macros such as
WS2_MAX_READOUTS expand to unsigned int literals. std::min/std::max then cannot
deduce one type and every Cortex-M7 module fails to compile. Host builds pass
only because uint32_t is unsigned int there. Wrap the macro as uint32_t(...) or
static_cast<T>(...) so both arguments share one type.
"""
import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
SDK = REPO / "sdk"
CALL = re.compile(r"\(\s*std\s*::\s*(?:min|max)\s*\)\s*\(")
MACRO = re.compile(r"\bWS2_[A-Z0-9_]+\b")
WRAPPED = re.compile(r"^(?:uint32_t|static_cast<[^<>]*>)\s*\((.*)\)$", re.S)


def _call_args(text, open_index):
    """Return (args, end_index) for the call whose '(' is at open_index."""
    depth = 0
    args, start = [], open_index + 1
    for i in range(open_index, len(text)):
        c = text[i]
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                args.append(text[start:i])
                return args, i
        elif c == "," and depth == 1:
            args.append(text[start:i])
            start = i + 1
    return None, len(text)


def scan_file(path):
    """Yield (line, arg) for each bare WS2_* argument to (std::min)/(std::max)."""
    text = path.read_text(encoding="utf-8", errors="replace")
    for m in CALL.finditer(text):
        open_index = m.end() - 1
        args, _ = _call_args(text, open_index)
        if not args:
            continue
        line = text.count("\n", 0, m.start()) + 1
        for arg in args:
            a = arg.strip()
            w = WRAPPED.match(a)
            inner = w.group(1) if w else a
            if MACRO.search(inner) and not w:
                yield line, a


def headers():
    for pattern in ("*.h", "*.hpp"):
        yield from sorted(SDK.rglob(pattern))


class SdkMinMaxTypesTest(unittest.TestCase):
    def test_no_bare_ws2_macro_in_std_min_max(self):
        problems = []
        for path in headers():
            rel = path.relative_to(REPO).as_posix()
            for line, arg in scan_file(path):
                problems.append(f"{rel}:{line}: bare macro argument '{arg}' to std::min/std::max; wrap it as uint32_t(...)")
        self.assertEqual([], problems, "\n".join(problems))

    def test_scanner_flags_bare_macro_and_accepts_wrapped(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "bad.h"
            p.write_text("auto a=(std::min)(count,WS2_MAX_READOUTS);\n", encoding="utf-8")
            self.assertEqual(1, len(list(scan_file(p))))
            q = Path(d) / "good.h"
            q.write_text("auto a=(std::min)(count,uint32_t(WS2_MAX_READOUTS));\n"
                         "auto b=(std::max)(x,static_cast<uint32_t>(WS2_MAX_READOUTS));\n", encoding="utf-8")
            self.assertEqual([], list(scan_file(q)))


if __name__ == "__main__":
    unittest.main()
