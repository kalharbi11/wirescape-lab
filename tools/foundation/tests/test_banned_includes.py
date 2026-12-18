# SPDX-License-Identifier: GPL-3.0-only
"""Keep allocation, I/O and scheduler facilities out of portable DSP sources."""
from pathlib import Path
import re
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
BANNED = ('vector', 'string', 'thread', 'mutex', 'iostream', 'filesystem', 'map',
          'unordered_map', 'list', 'deque', 'functional', 'sstream', 'fstream', 'chrono')
PATTERN = re.compile(r'^\s*#\s*include\s*[<"](' + '|'.join(BANNED) + r')[>"]', re.M)


def is_host_only(file):
    # Host-side test and tool sources: tests.cpp, a tests/ folder, and render.cpp listening-pack tools.
    return file.name in ('tests.cpp', 'render.cpp') or 'tests' in file.parent.parts


def violations(root):
    return [(file.relative_to(root).as_posix(), match.group(1))
            for directory in ('modules', 'sdk', 'engine/voice')
            for file in sorted((root / directory).rglob('*'))
            if (directory != 'modules' or not is_host_only(file)) and file.is_file() and file.suffix in ('.h', '.hpp', '.c', '.cpp', '.cc')
            for match in PATTERN.finditer(re.sub(r'/\*.*?\*/|//[^\n]*', '', file.read_text(), flags=re.S))]


class IncludeTests(unittest.TestCase):
    def test_portable_dsp_sources(self):
        self.assertEqual(violations(ROOT), [])

    def test_guard_rejects_every_banned_header_in_each_source_tree(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for tree in ('modules', 'sdk', 'engine/voice'):
                file = root / tree / 'nested/test.cpp'
                file.parent.mkdir(parents=True)
                file.write_text('\n'.join(f'# include <{name}>' for name in BANNED))
            self.assertEqual(len(violations(root)), 3 * len(BANNED))

    def test_module_host_tests_are_exempt_but_dsp_is_strict(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            module = root / 'modules/example'
            module.mkdir(parents=True)
            (module / 'tests.cpp').write_text('#include <vector>')
            self.assertEqual(violations(root), [])
            (module / 'dsp.h').write_text('#include <vector>')
            self.assertEqual(violations(root), [('modules/example/dsp.h', 'vector')])
