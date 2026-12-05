# SPDX-License-Identifier: GPL-3.0-only
"""A124 tools/promote.py: byte copy, module.json exclusion, PR block, --verify and override freshness.
Local git fixtures only; no network (the real --verify run is evidence on the promotion PR)."""
import contextlib
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location('promote', ROOT / 'tools/promote.py')
promote = importlib.util.module_from_spec(spec)
spec.loader.exec_module(promote)


def git(cwd, *args):
    return subprocess.run(['git', '-c', 'user.name=t', '-c', 'user.email=t@example.invalid',
                           '-c', 'init.defaultBranch=main', '-c', 'core.autocrlf=false', *args],
                          cwd=cwd, check=True, capture_output=True, text=True).stdout.strip()


def commit(repo, files, message='c'):
    for name, data in files.items():
        path = Path(repo) / name
        if data is None:
            path.unlink()
            continue
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    git(repo, 'add', '-A')
    git(repo, 'commit', '-q', '--allow-empty', '-m', message)
    return git(repo, 'rev-parse', 'HEAD')


FIXTURE = {
    'modules/fixture/dsp.h': b'// SPDX-License-Identifier: GPL-3.0-only\nws::Info info{"example.fixture","Fixture",1};\n',
    'modules/fixture/module.cpp': b'// SPDX-License-Identifier: GPL-3.0-only\n#include "dsp.h"\r\n',
    'modules/fixture/module.json': b'{"id": "example.fixture"}\n',
    'modules/fixture/presentation.json': b'{\n "SPDX-License-Identifier": "GPL-3.0-only",\n "id": "example.fixture"\n}\n',
    'modules/fixture/demos/a.json': b'{"name": "a"}\n',
    'modules/fixture/blob.bin': bytes(range(256)),
}


class PromoteTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        base = Path(self.temp.name)
        self.lab, self.test = base / 'lab', base / 'test'
        for repo in (self.lab, self.test):
            repo.mkdir()
            git(repo, 'init', '-q')
        git(self.test, 'config', 'uploadpack.allowAnySHA1InWant', 'true')
        git(self.lab, 'config', 'uploadpack.allowAnySHA1InWant', 'true')
        self.pin = commit(self.lab, {promote.S0: b'{"modules":[]}\n', 'modules/vco/dsp.h': b'v1\n'})
        self.sha = commit(self.test, {**FIXTURE, 'LAB_PIN': f'repo=kalharbi11/wirescape-lab\ncommit={self.pin}\n'.encode()})

    def verify(self, **kw):
        with contextlib.redirect_stdout(io.StringIO()):
            return promote.verify(self.lab, kw.pop('sha', self.sha), kw.pop('folder', 'fixture'),
                                  test_url=str(self.test), lab_url=str(self.lab), **kw)

    def test_copy_is_bytewise_and_excludes_only_module_json(self):
        files, removed = promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        self.assertEqual(sorted(files), ['blob.bin', 'demos/a.json', 'dsp.h', 'module.cpp', 'presentation.json'])
        self.assertEqual(removed, [])
        for name in files:
            self.assertEqual((self.lab / 'modules/fixture' / name).read_bytes(), FIXTURE['modules/fixture/' + name])
        self.assertFalse((self.lab / 'modules/fixture/module.json').exists())

    def test_copy_reads_the_commit_not_the_checkout(self):
        (self.test / 'modules/fixture/dsp.h').write_bytes(b'uncommitted\n')
        promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        self.assertEqual((self.lab / 'modules/fixture/dsp.h').read_bytes(), FIXTURE['modules/fixture/dsp.h'])

    def test_copy_removes_lab_files_the_commit_lacks(self):
        stale = self.lab / 'modules/fixture/old/stale.h'
        stale.parent.mkdir(parents=True)
        stale.write_bytes(b'x')
        _, removed = promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        self.assertEqual(removed, ['old/stale.h'])
        self.assertFalse(stale.parent.exists())

    def test_bad_arguments_and_missing_folder_are_refused(self):
        with self.assertRaisesRegex(promote.Refused, '40-hex'):
            promote.copy_module(self.lab, self.test, self.sha[:7], 'fixture')
        with self.assertRaisesRegex(promote.Refused, 'folder name'):
            promote.copy_module(self.lab, self.test, self.sha, '../fixture')
        with self.assertRaisesRegex(promote.Refused, 'no files'):
            promote.copy_module(self.lab, self.test, self.sha, 'absent')

    def test_symlink_is_refused(self):
        link = self.test / 'modules/fixture/link'
        try:
            link.symlink_to('dsp.h')
        except OSError as error:  # Windows without the symlink privilege cannot create the fixture
            self.skipTest(f'cannot create a symlink here: {error}')
        sha = commit(self.test, {})
        with self.assertRaisesRegex(promote.Refused, 'not a regular file'):
            promote.copy_module(self.lab, self.test, sha, 'fixture')

    def test_pr_block_lists_commit_files_sha256_and_s0(self):
        files, removed = promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        s0 = promote.s0_change(self.lab)
        self.assertIn('unchanged', s0)
        (self.lab / promote.S0).write_bytes(b'{"modules":[{"id":"example.fixture"}]}\n')
        s0 = promote.s0_change(self.lab)
        self.assertIn("added ['example.fixture']", s0)
        self.assertIn('(+24)', s0)
        block = promote.pr_block(self.sha, 'fixture', files, removed, [], s0)
        self.assertIn(f'kalharbi11/wirescape-test@{self.sha}', block)
        self.assertIn('`module.json`', block)
        digest = hashlib.sha256(FIXTURE['modules/fixture/blob.bin']).hexdigest()
        self.assertIn(f'| `modules/fixture/blob.bin` | `{digest}` |', block)
        self.assertIn('S0 `host/sidecar/testdata/s0_catalogue.ndjson`', block)

    def test_pr_block_ends_with_findings_and_first_touch_skeleton(self):
        files, removed = promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        s0 = promote.s0_change(self.lab)
        block = promote.pr_block(self.sha, 'fixture', files, removed, [], s0)
        verify_line = f'Verify: `python3 tools/promote.py --verify --commit {self.sha} --module fixture`'
        skeleton = '\n'.join([
            '', '### Findings',
            '- SDK: ',
            '- Registration: ',
            '- Tests (lab / wirescape-test): ',
            f'- wirescape-test SHA used: {self.sha}',
            '- Manual steps: ',
            '- CI: ',
            '### First touch',
            '- Defaults on first drop-in (useful sound or pattern / silence / screech): ',
            '- Names and units read: ',
            '- Presets: ',
        ])
        self.assertIn('### Findings', block)
        self.assertIn('### First touch', block)
        self.assertIn(f'- wirescape-test SHA used: {self.sha}', block.splitlines())
        self.assertTrue(block.endswith(verify_line + '\n' + skeleton), block)
        self.assertEqual(block.count('### Findings'), 1)
        self.assertEqual(block.count('### First touch'), 1)
        # The existing block is unchanged and keeps its order: the skeleton only follows the Verify line.
        old_block = block[:block.index(verify_line) + len(verify_line)]
        self.assertTrue(old_block.startswith(f'**Promotion:** `modules/fixture/` from `kalharbi11/wirescape-test@{self.sha}`'))
        self.assertLess(block.index(s0), block.index(verify_line))
        self.assertLess(block.index(verify_line), block.index('### Findings'))

    def test_verify_passes_for_a_byte_copy_of_a_new_module(self):
        promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        self.assertEqual(self.verify(), [])

    def test_verify_fails_on_any_byte_difference(self):
        promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        (self.lab / 'modules/fixture/module.cpp').write_bytes(b'// SPDX-License-Identifier: GPL-3.0-only\n#include "dsp.h"\n')
        problems = self.verify()
        self.assertTrue(problems and 'differs' in problems[0], problems)
        promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        (self.lab / 'modules/fixture/extra.h').write_bytes(b'')
        self.assertTrue(any('only in lab: extra.h' in p for p in self.verify()))
        (self.lab / 'modules/fixture/extra.h').unlink()
        (self.lab / 'modules/fixture/demos/a.json').unlink()
        self.assertTrue(any('only in kalharbi11/wirescape-test' in p and 'demos/a.json' in p for p in self.verify()))

    def test_verify_ignores_module_json_only(self):
        promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        (self.lab / 'modules/fixture/module.json').write_bytes(b'{}')
        self.assertEqual(self.verify(), [])

    def test_override_matching_the_pin_passes(self):
        sha = commit(self.test, {'modules/vco/dsp.h': b'v2 override\n'})
        (self.lab / 'modules/vco/dsp.h').write_bytes(b'v2 override\n')
        self.assertEqual(self.verify(sha=sha, folder='vco'), [])

    def test_stale_override_is_refused_with_the_diff(self):
        sha = commit(self.test, {'modules/vco/dsp.h': b'v2 override\n'})
        commit(self.lab, {'modules/vco/dsp.h': b'v1 with a lab fix\n'}, 'lab fix after the pin')
        (self.lab / 'modules/vco/dsp.h').write_bytes(b'v2 override\n')
        problems = self.verify(sha=sha, folder='vco')
        self.assertTrue(problems and problems[0].startswith('override is stale'), problems)
        self.assertTrue(any('+v1 with a lab fix' in p for p in problems), problems)
        self.assertTrue(any('-v1' == p.strip() for p in problems), problems)

    def test_freshness_ignores_module_json_like_the_copy(self):
        sha = commit(self.test, {'modules/vco/dsp.h': b'v2 override\n', 'modules/vco/module.json': b'{}'})
        commit(self.lab, {'modules/vco/module.json': b'{"lab": 1}'}, 'lab-only manifest change')
        (self.lab / 'modules/vco/dsp.h').write_bytes(b'v2 override\n')
        self.assertEqual(self.verify(sha=sha, folder='vco'), [])

    def test_cli_exit_codes(self):
        promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        args = ['--verify', '--commit', self.sha, '--module', 'fixture', '--root', str(self.lab),
                '--test-url', str(self.test), '--lab-url', str(self.lab)]
        with contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(promote.main(args), 0)
        self.assertIn('PASS', out.getvalue())
        (self.lab / 'modules/fixture/dsp.h').write_bytes(b'')
        with contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(promote.main(args), 1)
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(promote.main(['--verify', '--commit', 'abc', '--module', 'fixture']), 1)


SIDECAR_TEXT = (b'{\n "SPDX-License-Identifier": "GPL-3.0-only",\n "modules": [\n'
                b'  {"id": "essentials.a", "name": "A",\n   "ports": []},\n'
                b'  {"id":"example.fixture","name":"Fixture","ports":[],"parameters":[]},\n'
                b'  {"id": "essentials.z", "name": "Z",\n   "ports": []}\n ]\n}\n')
PINS_TEXT = (b'{\n  "SPDX-License-Identifier": "GPL-3.0-only",\n  "frozen_stock_ids": [\n    "essentials.a",\n'
             b'    "example.fixture",\n    "essentials.z"\n  ],\n  "promoted_presentation": [\n    "adsr"\n  ]\n}\n')


class MigrationTests(PromoteTests):
    def setUp(self):
        super().setUp()
        self.sidecar = self.lab / promote.SIDECAR
        self.pins = self.lab / promote.PINS
        for path, data in ((self.sidecar, SIDECAR_TEXT), (self.pins, PINS_TEXT)):
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)

    def migrate(self, folder='fixture'):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            edits = promote.migrate_pins(self.lab, folder)
        return edits, out.getvalue()

    def test_override_of_frozen_stock_id_migrates(self):
        promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        edits, _ = self.migrate()
        self.assertEqual(len(edits), 3, edits)
        expected = SIDECAR_TEXT.replace(b'  {"id":"example.fixture","name":"Fixture","ports":[],"parameters":[]},\n', b'')
        self.assertEqual(self.sidecar.read_bytes(), expected)
        self.assertEqual([m['id'] for m in json.loads(expected)['modules']], ['essentials.a', 'essentials.z'])
        pins = json.loads(self.pins.read_text())
        self.assertEqual(pins['frozen_stock_ids'], ['essentials.a', 'essentials.z'])
        self.assertEqual(pins['promoted_presentation'], ['adsr', 'fixture'])
        self.assertEqual(pins['SPDX-License-Identifier'], 'GPL-3.0-only')

    def test_last_entry_removal_keeps_json_valid(self):
        self.sidecar.write_bytes(SIDECAR_TEXT.replace(b'example.fixture', b'essentials.q').replace(b'essentials.z', b'example.fixture'))
        promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        self.migrate()
        data = json.loads(self.sidecar.read_text())
        self.assertEqual([m['id'] for m in data['modules']], ['essentials.a', 'essentials.q'])

    def test_migration_is_idempotent(self):
        promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        self.migrate()
        after = (self.sidecar.read_bytes(), self.pins.read_bytes())
        edits, _ = self.migrate()
        self.assertEqual(edits, [])
        self.assertEqual((self.sidecar.read_bytes(), self.pins.read_bytes()), after)

    def test_folder_without_presentation_changes_no_pins(self):
        sha = commit(self.test, {'modules/fixture/presentation.json': None})
        promote.copy_module(self.lab, self.test, sha, 'fixture')
        self.assertEqual(self.migrate()[0], [])
        self.assertEqual((self.sidecar.read_bytes(), self.pins.read_bytes()), (SIDECAR_TEXT, PINS_TEXT))

    def test_new_module_changes_no_pins(self):
        sha = commit(self.test, {'modules/fresh/dsp.h': b'x\n',
                                 'modules/fresh/presentation.json': b'{"id": "example.fresh"}\n'})
        promote.copy_module(self.lab, self.test, sha, 'fresh')
        self.assertEqual(self.migrate('fresh')[0], [])
        self.assertEqual((self.sidecar.read_bytes(), self.pins.read_bytes()), (SIDECAR_TEXT, PINS_TEXT))

    def test_stock_panel_is_printed_not_edited(self):
        generator = self.lab / 'tools/gen_ui_catalogue.py'
        generator.parent.mkdir(parents=True, exist_ok=True)
        text = b"STOCK_PANELS = (\n    'essentials.a', 'example.fixture',\n)\n"
        generator.write_bytes(text)
        promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        _, out = self.migrate()
        self.assertIn('manual: STOCK_PANELS example.fixture', out.splitlines())
        self.assertEqual(generator.read_bytes(), text)

    def test_pr_block_has_migration_line(self):
        files, removed = promote.copy_module(self.lab, self.test, self.sha, 'fixture')
        s0 = promote.s0_change(self.lab)
        self.assertIn('Migration: none', promote.pr_block(self.sha, 'fixture', files, removed, [], s0).splitlines())
        edits, _ = self.migrate()
        block = promote.pr_block(self.sha, 'fixture', files, removed, [], s0, edits)
        self.assertIn('Migration: ' + '; '.join(edits), block.splitlines())


DESCRIPTIONS_TEXT = ('{\n  "modules/fixture": "Old fixture description.",\n'
                     '  "modules/other": "Other description, untouched.",\n'
                     '  "modules/café": "Café text, written as UTF-8."\n}\n').encode('utf-8')


class DescriptionMigrationTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.path = self.root / promote.DESCRIPTIONS
        self.path.parent.mkdir(parents=True)
        self.path.write_bytes(DESCRIPTIONS_TEXT)
        readme = self.root / 'modules/fixture/README.md'
        readme.parent.mkdir(parents=True)
        readme.write_bytes('<!-- SPDX -->\n# Fixture\n\nNew promoted description.\n\nBody.\n'.encode('utf-8'))

    def migrate(self, folder='fixture'):
        with contextlib.redirect_stdout(io.StringIO()):
            return promote.migrate_descriptions(self.root, folder)

    def test_entry_follows_the_promoted_readme_and_only_that_value_changes(self):
        self.assertEqual(self.migrate(), ['A97 description of `modules/fixture` follows README'])
        self.assertEqual(self.path.read_bytes(), DESCRIPTIONS_TEXT.replace(
            b'"Old fixture description."', b'"New promoted description."'))
        self.assertEqual(len(json.loads(self.path.read_text(encoding='utf-8'))), 3)

    def test_key_order_and_count_are_kept(self):
        self.migrate()
        self.assertEqual(list(json.loads(self.path.read_text(encoding='utf-8'))),
                         ['modules/fixture', 'modules/other', 'modules/café'])

    def test_missing_key_writes_nothing_and_reports_nothing(self):
        self.path.write_bytes(DESCRIPTIONS_TEXT.replace(b'modules/fixture', b'modules/absent'))
        before = self.path.read_bytes()
        self.assertEqual(self.migrate(), [])
        self.assertEqual(self.path.read_bytes(), before)

    def test_value_already_equal_writes_nothing_and_reports_nothing(self):
        self.path.write_bytes(DESCRIPTIONS_TEXT.replace(b'Old fixture description.', b'New promoted description.'))
        before = self.path.read_bytes()
        self.assertEqual(self.migrate(), [])
        self.assertEqual(self.path.read_bytes(), before)

    def test_committed_file_round_trips_byte_identical(self):
        committed = (ROOT / promote.DESCRIPTIONS).read_bytes()
        self.assertEqual(promote.descriptions_text(json.loads(committed.decode('utf-8'))).encode('utf-8'), committed)


if __name__ == '__main__':
    unittest.main()
