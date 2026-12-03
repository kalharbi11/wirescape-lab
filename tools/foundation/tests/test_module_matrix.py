# SPDX-License-Identifier: GPL-3.0-only
"""A124 demo sweep (tools/module/matrix.py) against a fake renderer; device-free, no network."""
import importlib.util
import json
import os
from pathlib import Path
import stat
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location('module_matrix', ROOT / 'tools/module/matrix.py')
matrix = importlib.util.module_from_spec(spec)
spec.loader.exec_module(matrix)

# The fake renderer takes its behaviour from the patch name. It writes a 32-bit float mono WAV
# in the layout wirescape_render uses (data size at byte 40, samples from byte 44).
FAKE = r'''#!/usr/bin/env python3
import json, math, os, random, struct, sys
args = dict(zip(sys.argv[1::2], sys.argv[2::2]))
mode = json.load(open(args['--patch']))['name']
rate, block = int(args['--rate']), int(args['--block'])
if mode.startswith('refuse') and block == 16:
    sys.stderr.write('prepare\nmax_block 16 is below the feedback block\n'); sys.exit(1)
if mode == 'refuse-other' and block == 17:
    sys.stderr.write('some other failure\n'); sys.exit(1)
count = 64
value = {'loud': 2.0, 'nan': float('nan')}.get(mode, 0.5)
samples = [value] * count
if mode == 'random':
    samples[0] = random.random()
data = struct.pack('<%df' % count, *samples)
header = b'RIFF' + struct.pack('<I', 36 + len(data)) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 3, 1, rate, rate * 4, 4, 32)
open(args['--out'], 'wb').write(header + b'data' + struct.pack('<I', len(data)) + data)
'''


def case(name, seconds=1):
    return {'name': name, 'rate': 48000, 'block': 128, 'seconds': seconds, 'seed': 7, 'peak_limit': 1.0,
            'patch': {'name': name, 'modules': []}, 'events': [], 'windows': [], 'frequencies': []}


class MatrixTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / 'lab'
        self.demos = self.root / 'modules/fixture/demos'
        self.demos.mkdir(parents=True)
        self.render = Path(self.temp.name) / 'fake_render.py'
        self.render.write_text(FAKE, encoding='utf-8')
        self.render.chmod(self.render.stat().st_mode | stat.S_IXUSR)
        self.limit('ok')

    def limit(self, name):
        path = self.root / 'tools/render/cases/adsr-notes.json'
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(case(name)), encoding='utf-8')

    def demo(self, name, **extra):
        (self.demos / f'{name}.json').write_text(json.dumps({**case(name), **extra}), encoding='utf-8')

    def sweep(self):
        return matrix.sweep(self.root, 'fixture', self.render)

    def test_resolver_finds_exe_on_windows_style_paths(self):
        exe = Path(self.temp.name) / 'wirescape_render.exe'
        exe.write_bytes(b'MZ')
        bare = Path(self.temp.name) / 'wirescape_render'
        self.assertEqual(matrix.resolve_renderer(bare, windows=True), exe)
        self.assertEqual(matrix.resolve_renderer(exe, windows=True), exe)
        self.assertEqual(matrix.resolve_renderer(bare, windows=False), bare)
        self.assertEqual(matrix.resolve_renderer(self.render, windows=True), self.render)
        self.assertEqual(matrix.renderer_command(exe), [str(exe)])

    def test_python_stand_in_runs_under_this_interpreter(self):
        self.assertEqual(matrix.renderer_command(self.render), [sys.executable, str(self.render)])

    def test_every_rate_and_block_passes(self):
        self.demo('ok')
        rows = self.sweep()
        self.assertEqual([(r['rate'], r['block']) for r in rows],
                         [(rate, block) for rate in (44100, 48000, 96000) for block in (16, 17, 48, 128, 512)])
        self.assertTrue(all(r['status'] == 'pass' and r['deterministic'] and r['finite'] for r in rows))

    def test_cli_exit_codes_and_no_wav_left_in_the_checkout(self):
        self.demo('ok')
        ok = subprocess.run([sys.executable, str(ROOT / 'tools/module/matrix.py'), '--root', str(self.root),
                             '--module', 'fixture', '--render', str(self.render)], capture_output=True, text=True)
        self.assertEqual(ok.returncode, 0, ok.stdout + ok.stderr)
        self.assertIn('15 pass, 0 fail, 0 skip', ok.stdout)
        self.assertEqual(sorted(p.name for p in self.root.rglob('*.wav')), [])
        self.demo('loud')
        bad = subprocess.run([sys.executable, str(ROOT / 'tools/module/matrix.py'), '--root', str(self.root),
                              '--module', 'fixture', '--render', str(self.render)], capture_output=True, text=True)
        self.assertEqual(bad.returncode, 1)

    def test_peak_over_the_bound_fails(self):
        self.demo('loud')
        self.assertTrue(all(r['status'] == 'fail' for r in self.sweep()))

    def test_non_finite_output_fails(self):
        self.demo('nan')
        rows = self.sweep()
        self.assertTrue(all(r['status'] == 'fail' and not r['finite'] for r in rows))

    def test_two_runs_must_be_byte_identical(self):
        self.demo('random')
        rows = self.sweep()
        self.assertTrue(all(r['status'] == 'fail' and not r['deterministic'] for r in rows))

    def test_refusal_skips_only_when_the_lab_case_refuses_with_the_same_reason(self):
        self.demo('refuse')
        rows = self.sweep()
        self.assertTrue(all(r['status'] == 'fail' for r in rows if r['block'] == 16))
        self.limit('refuse-lab')
        rows = self.sweep()
        self.assertTrue(all(r['status'] == 'skip' for r in rows if r['block'] == 16))
        self.assertTrue(all(r['status'] == 'pass' for r in rows if r['block'] != 16))
        self.demo('refuse-other')
        rows = [r for r in self.sweep() if r['case'] == 'refuse-other.json']
        self.assertTrue(all(r['status'] == 'fail' for r in rows if r['block'] == 17))

    def test_over_the_wav_limit_is_skipped(self):
        self.demo('long', seconds=60)
        rows = self.sweep()
        self.assertEqual({r['status'] for r in rows if r['rate'] == 96000}, {'skip'})

    def test_missing_demos_and_bad_case_fail(self):
        with self.assertRaisesRegex(ValueError, 'demos'):
            self.sweep()
        (self.demos / 'bad.json').write_text('{"name": "x"}', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'missing keys'):
            self.sweep()

    def test_wsmod_test_stage_is_still_reserved(self):
        report = {'results': []}
        messages = {'STAGE': {'what': 'w', 'fix': 'f'}}
        self.assertEqual(matrix.run(self.root, self.root, {}, messages, None, report), 4)


if __name__ == '__main__':
    unittest.main()
