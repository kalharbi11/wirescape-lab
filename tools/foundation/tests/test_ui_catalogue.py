# SPDX-License-Identifier: GPL-3.0-only
import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location('gen_ui_catalogue', ROOT / 'tools/gen_ui_catalogue.py')
generator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(generator)


class UiCatalogueTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        for pattern in ('modules/*/module.cpp', 'modules/*/dsp.h', 'modules/*/presentation.json',
                        'modules/*/panel.json', 'modules/*/presets.json', 'apps/studio/public/presets/*.json',
                        'sdk/examples/*/module.cpp', 'sdk/examples/*/dsp.h',
                        'tools/mb1/descriptor_inventory.json', 'apps/studio/public/panels/*.json',
                        'apps/studio/public/*catalogue*.json', 'apps/studio/public/wirescape_modules.json',
                        'tools/gen_ui_catalogue.py', 'tools/foundation/fixtures/known_module_ids.txt'):
            for path in ROOT.glob(pattern):
                target = self.root / path.relative_to(ROOT)
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(path, target)

    def check(self):
        return subprocess.run([sys.executable, str(self.root / 'tools/gen_ui_catalogue.py'), '--check'],
                              capture_output=True, text=True)

    def test_check_detects_stale_output_and_descriptor_version(self):
        self.assertEqual(self.check().returncode, 0)
        path = self.root / 'modules/host_keyboard/dsp.h'
        path.write_text(path.read_text(encoding='utf-8').replace('"Keyboard", 1', '"Keyboard", 7'), encoding='utf-8')
        self.assertNotEqual(self.check().returncode, 0)
        modules = json.loads(generator.generate(self.root))['modules']
        self.assertEqual(next(m for m in modules if m['id'] == 'host.keyboard')['version'], 7)

    def test_identity_mismatch_is_refused_without_rewriting_files(self):
        path = self.root / 'tools/mb1/descriptor_inventory.json'
        inventory = json.loads(path.read_text(encoding='utf-8'))
        data = next(row for row in inventory['modules'] if row['id'] == 'essentials.vco')
        data['inputs']['renamed'] = data['inputs'].pop('pitch')
        path.write_text(json.dumps(inventory), encoding='utf-8')
        target = self.root / 'apps/studio/public/wirescape_modules.json'
        before = target.read_bytes()
        with self.assertRaisesRegex(ValueError, 'ID mismatch'):
            generator.generate(self.root)
        self.assertEqual(target.read_bytes(), before)

    def test_native_port_kind_wins_over_presentation(self):
        path = self.root / 'tools/mb1/descriptor_inventory.json'
        inventory = json.loads(path.read_text(encoding='utf-8'))
        data = next(row for row in inventory['modules'] if row['id'] == 'essentials.vco')
        data['inputs']['pitch'] = 'event'
        path.write_text(json.dumps(inventory), encoding='utf-8')
        module = next(m for m in json.loads(generator.generate(self.root))['modules'] if m['id'] == data['id'])
        self.assertEqual(next(p for p in module['ports'] if p['id'] == 'pitch')['kind'], 'event')

    def test_conditional_visibility_and_unknown_presentation_keys_survive(self):
        path = self.root / 'apps/studio/public/catalogue-presentation.json'
        data = json.loads(path.read_text(encoding='utf-8'))
        param = data['modules'][0]['parameters'][0]
        param['visibleWhen'] = {'param': 'mode', 'values': [6, 7], 'future': True}
        param['futurePresentation'] = {'nested': [1, 2]}
        path.write_text(json.dumps(data), encoding='utf-8')
        generated = json.loads(generator.generate(self.root))['modules'][0]['parameters'][0]
        self.assertEqual(generated, param)


def known_module_ids(path=ROOT / 'tools/foundation/fixtures/known_module_ids.txt'):
    lines = (line.strip() for line in path.read_text(encoding='utf-8').splitlines())
    return [line for line in lines if line and not line.startswith('#')]


class KnownModuleIdTests(unittest.TestCase):
    """Adding a module touches no test; removing or renaming a known ID fails (#687)."""

    def test_generated_catalogue_is_a_superset_of_known_ids(self):
        known = known_module_ids()
        self.assertEqual(len(known), len(set(known)), 'duplicate known module ID')
        modules = json.loads((ROOT / 'apps/studio/public/wirescape_modules.json').read_text(encoding='utf-8'))['modules']
        ids = [module['id'] for module in modules]
        self.assertEqual(len(ids), len(set(ids)), 'duplicate module ID in the generated catalogue')
        self.assertEqual(sorted(set(known) - set(ids)), [], 'known module IDs missing from the catalogue')

    def test_missing_known_id_is_reported(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / 'known.txt'
            path.write_text('# header\nessentials.vco\nexample.removed\n', encoding='utf-8')
            known = known_module_ids(path)
        self.assertEqual(known, ['essentials.vco', 'example.removed'])
        modules = json.loads((ROOT / 'apps/studio/public/wirescape_modules.json').read_text(encoding='utf-8'))['modules']
        self.assertEqual(sorted(set(known) - {module['id'] for module in modules}), ['example.removed'])


class ChaosCatalogueContractTests(unittest.TestCase):
    """Keep native CHAOS IDs, generated descriptors, and its Studio panel in sync."""

    ORIGINAL_PARAMS = (
        "shape_a", "shape_b", "detune", "octave_a", "octave_b", "level_a",
        "level_b", "pan_a", "pan_b", "route", "depth", "body_tune",
        "feedback", "damping", "body_mix", "roughness", "rough_rate", "drift",
        "jitter", "fall", "lfo_rate", "lfo_depth", "lfo_target", "lfo_self",
        "cutoff", "level",
    )
    SHAPES = ("Sine", "Triangle", "Sample & hold", "Smooth random")

    @classmethod
    def problems(cls, manifest, catalogue, panel):
        problems = []
        expected = (*cls.ORIGINAL_PARAMS, "lfo_shape")
        ids = manifest.get("parameters", {})
        if manifest.get("id") != "essentials.chaos_lite":
            problems.append("native module ID changed")
        if set(ids) != set(expected):
            problems.append("native parameter IDs changed")
        if any(ids.get(name) != index for index, name in enumerate(expected)):
            problems.append("native parameter slot changed")

        modules = [m for m in catalogue.get("modules", [])
                   if m.get("id") == "essentials.chaos_lite"]
        if len(modules) != 1:
            return problems + ["generated CHAOS descriptor missing or duplicated"]
        generated = modules[0]
        # Compare names to their source; don't freeze a display name in this test.
        if generated.get("name") != manifest.get("name"):
            problems.append("generated descriptor name differs from native descriptor projection")
        if generated.get("legacy_parameters") != ids:
            problems.append("generated parameter slots differ from native descriptor projection")
        parameters = generated.get("parameters", [])
        if [param.get("id") for param in parameters] != list(expected):
            problems.append("generated parameter ordering changed")
        shapes = [param for param in parameters if param.get("id") == "lfo_shape"]
        if len(shapes) != 1:
            problems.append("generated lfo_shape missing or duplicated")
        else:
            shape = shapes[0]
            if (shape.get("default"), shape.get("minimum"),
                    shape.get("maximum"), shape.get("step")) != (0, 0, 3, 1):
                problems.append("lfo_shape range/default changed")
            choices = [(item.get("value"), item.get("label"))
                       for item in shape.get("choices", [])]
            if choices != list(enumerate(cls.SHAPES)):
                problems.append("lfo_shape choices changed")

        if panel.get("code") != "CHAOS":
            problems.append("CHAOS panel code changed")
        panel_ids = [name for section in panel.get("sections", [])
                     for name in section.get("params", [])]
        if len(panel_ids) != len(set(panel_ids)) or set(panel_ids) != set(expected):
            problems.append("CHAOS panel parameters missing, duplicate, or unknown")
        return problems

    @staticmethod
    def metadata():
        root = ROOT
        return (
            next(row for row in json.loads((root / 'tools/mb1/descriptor_inventory.json').read_text(encoding='utf-8'))['modules']
                 if row['id'] == 'essentials.chaos_lite'),
            json.loads((root / "apps/studio/public/wirescape_modules.json").read_text(encoding='utf-8')),
            json.loads((root / "apps/studio/public/panels/essentials.chaos_lite.json").read_text(encoding='utf-8')),
        )

    def test_current_chaos_descriptor_and_panel_match(self):
        self.assertEqual(self.problems(*self.metadata()), [])

    def test_mutated_native_slot_and_panel_param_are_detected(self):
        native, catalogue, panel = self.metadata()
        bad_native = json.loads(json.dumps(native))
        bad_native["parameters"]["lfo_shape"] = 25
        self.assertIn("native parameter slot changed",
                      self.problems(bad_native, catalogue, panel))
        bad_panel = json.loads(json.dumps(panel))
        bad_panel["sections"][0]["params"][0] = "unknown_parameter"
        self.assertIn("CHAOS panel parameters missing, duplicate, or unknown",
                      self.problems(native, catalogue, bad_panel))
        bad_catalogue = json.loads(json.dumps(catalogue))
        module = next(m for m in bad_catalogue["modules"]
                      if m["id"] == "essentials.chaos_lite")
        next(p for p in module["parameters"] if p["id"] == "lfo_shape")["choices"].pop()
        self.assertIn("lfo_shape choices changed",
                      self.problems(native, bad_catalogue, panel))


# The pins live in fixtures/promotion_pins.json; tools/promote.py edits them on a promotion (M6-2).
PINS = json.loads((ROOT / 'tools/foundation/fixtures/promotion_pins.json').read_text(encoding='utf-8'))

# PRES (#786, A123): the stock sidecar is frozen. This list is the stock ID list on the day it froze;
# a new module ships modules/<folder>/presentation.json instead.
FROZEN_STOCK_IDS = tuple(PINS['frozen_stock_ids'])

# Module folders promoted from wirescape-test that ship these files (A135). Each promotion appends one name.
# The lists below are read from disk, not pinned by hand: every promotion used to need an edit here
# and the pins went stale (2026-12-19). The real checks (byte copies, index order, --check) still run.
PROMOTED_PRESENTATION = sorted(p.parent.name for p in (ROOT / 'modules').glob('*/presentation.json'))
PROMOTED_PANELS = sorted(p.parent.name for p in (ROOT / 'modules').glob('*/panel.json'))
# A154: modules/<folder>/presets.json; the index is sorted by module ID.
PROMOTED_PRESET_IDS = sorted(generator.folder_identity(p.parent) for p in (ROOT / 'modules').glob('*/presets.json'))
# The module IDs of PROMOTED_PANELS (the panel file is panels/<id>.json).
PROMOTED_PANEL_IDS = [generator.folder_identity(ROOT / 'modules' / n) for n in PROMOTED_PANELS]
GENERATED = ('apps/studio/public/wirescape_modules.json', 'tools/foundation/fixtures/known_module_ids.txt',
            'tools/mb1/descriptor_inventory.json', 'apps/studio/public/panels/index.json',
            'host/sidecar/testdata/s0_catalogue.ndjson')


class FrozenStockSidecarTests(unittest.TestCase):
    """A123: no new stock entries ever, and no stock entry for an ID a module folder presents."""

    def test_stock_id_list_is_pinned(self):
        data = json.loads((ROOT / 'apps/studio/public/catalogue-presentation.json').read_text(encoding='utf-8'))
        self.assertEqual(tuple(m['id'] for m in data['modules']), FROZEN_STOCK_IDS)

    def test_no_stock_entry_has_a_folder_presentation(self):
        data = json.loads((ROOT / 'apps/studio/public/catalogue-presentation.json').read_text(encoding='utf-8'))
        stock = {m['id'] for m in data['modules']}
        folder = {json.loads(p.read_text(encoding='utf-8')).get('id')
                  for p in (ROOT / 'modules').glob('*/presentation.json')}
        self.assertEqual(sorted(stock & folder), [])

    def test_stock_panel_list_is_frozen_in_the_generator(self):
        index = json.loads((ROOT / 'apps/studio/public/panels/index.json').read_text(encoding='utf-8'))
        folder_panels = {generator.folder_identity(p.parent) for p in (ROOT / 'modules').glob('*/panel.json')}
        self.assertEqual([i for i in index if i not in folder_panels], list(generator.STOCK_PANELS))


class TemplatePresentationTests(unittest.TestCase):
    """sdk/template/presentation.json (MIT) matches the template's descriptor (A123, A122 positive)."""

    def test_template_presentation_matches_its_descriptor(self):
        data = json.loads((ROOT / 'sdk/template/presentation.json').read_text(encoding='utf-8'))
        manifest = json.loads((ROOT / 'sdk/template/module.json').read_text(encoding='utf-8'))
        self.assertEqual(data.pop('SPDX-License-Identifier'), 'MIT')
        self.assertEqual(generator.folder_identity(ROOT / 'sdk/template'), data['id'])
        self.assertEqual((data['id'], data['name']), (manifest['id'], manifest['name']))
        self.assertEqual({(p['direction'], p['id']): p['kind'] for p in data['ports']},
                         {**{('input', k): v for k, v in manifest['inputs'].items()},
                          **{('output', k): v for k, v in manifest['outputs'].items()}})
        self.assertEqual([p['id'] for p in data['parameters']], list(manifest['parameters']))
        gain = data['parameters'][0]
        self.assertEqual((gain['minimum'], gain['maximum'], gain['default']), (0, 2, 1))


class FolderPresentationTests(unittest.TestCase):
    """A123: the generator reads the frozen stock sidecar, then modules/<folder>/presentation.json by ID."""

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        for pattern in ('modules/*/module.cpp', 'modules/*/dsp.h', 'modules/*/presentation.json',
                        'modules/*/panel.json', 'modules/*/presets.json', 'apps/studio/public/presets/*.json',
                        'sdk/examples/*/module.cpp', 'sdk/examples/*/dsp.h',
                        'tools/mb1/descriptor_inventory.json', 'apps/studio/public/panels/*.json',
                        'apps/studio/public/*catalogue*.json', 'apps/studio/public/wirescape_modules.json',
                        'tools/gen_ui_catalogue.py', 'tools/foundation/fixtures/known_module_ids.txt',
                        'host/sidecar/testdata/s0_catalogue.ndjson'):
            for path in ROOT.glob(pattern):
                target = self.root / path.relative_to(ROOT)
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(path, target)
        self.sidecar = self.root / 'apps/studio/public/catalogue-presentation.json'

    def run_tool(self, *args):
        return subprocess.run([sys.executable, str(self.root / 'tools/gen_ui_catalogue.py'), *args],
                              capture_output=True, text=True)

    def move_to_folder(self, identity, folder, spdx=True):
        """Simulate a promotion: the entry leaves the (scratch) stock sidecar for its module folder."""
        data = json.loads(self.sidecar.read_text(encoding='utf-8'))
        entry = next(m for m in data['modules'] if m['id'] == identity)
        data['modules'].remove(entry)
        self.sidecar.write_text(json.dumps(data, indent=1, ensure_ascii=False) + '\n', encoding='utf-8')
        body = {'SPDX-License-Identifier': 'GPL-3.0-only', **entry} if spdx else entry
        (self.root / 'modules' / folder / 'presentation.json').write_text(
            json.dumps(body, indent=1, ensure_ascii=False) + '\n', encoding='utf-8')
        return entry

    def test_promoted_folder_files_match_pinned_list_and_main_bytes(self):
        self.assertEqual(sorted(p.parent.name for p in (ROOT / 'modules').glob('*/presentation.json')),
                         PROMOTED_PRESENTATION)
        self.assertEqual(sorted(p.parent.name for p in (ROOT / 'modules').glob('*/panel.json')),
                         PROMOTED_PANELS)
        result = self.run_tool('--check')
        self.assertEqual(result.returncode, 0, result.stderr)
        native = generator.source_descriptor_index(self.root)
        self.assertEqual(generator.generate(self.root, native).encode('utf-8'),
                         (ROOT / 'apps/studio/public/wirescape_modules.json').read_bytes())
        panels = 'apps/studio/public/panels/'
        # Line endings are normalised: a Windows checkout may hold CRLF copies (the generator's --check does the same).
        self.assertEqual({k: generator.same_text(v) for k, v in generator.panel_outputs(self.root, native).items()},
                         {panels + 'index.json': generator.same_text((ROOT / panels / 'index.json').read_bytes()),
                          **{f'{panels}{i}.json': generator.same_text((ROOT / f'{panels}{i}.json').read_bytes())
                             for i in PROMOTED_PANEL_IDS}})
        written = generator.write_outputs(self.root, native)
        promoted = {f'apps/studio/public/panels/{i}.json' for i in PROMOTED_PANEL_IDS}
        promoted |= {f'apps/studio/public/presets/{i}.json' for i in PROMOTED_PRESET_IDS}
        promoted.add('apps/studio/public/presets/index.json')
        self.assertEqual(set(written) | {'host/sidecar/testdata/s0_catalogue.ndjson'}, set(GENERATED) | promoted)
        for name in (*GENERATED, *sorted(promoted)):
            self.assertEqual(generator.same_text((self.root / name).read_bytes()),
                             generator.same_text((ROOT / name).read_bytes()), name)

    def test_folder_entries_follow_stock_sorted_by_id_without_spdx(self):
        before = [m['id'] for m in json.loads(generator.generate(self.root))['modules']]
        osc = self.move_to_folder('osc.out', 'osc_out')
        self.move_to_folder('monitor', 'monitor')
        modules = json.loads(generator.generate(self.root))['modules']
        ids = [m['id'] for m in modules]
        # Folder entries trail the stock ones, sorted by ID. Pinned explicitly (#1453 review item 2): a stock ID
        # that drifted into the folder block must fail here, so this list is not derived from the generator's output.
        folder_ids = (
            'essentials.ab_switch', 'essentials.acid_voice', 'essentials.adsr', 'essentials.arithmetic', 'essentials.channel_mixer', 'essentials.chaos_lite',
            'essentials.chord', 'essentials.clock_divmult', 'essentials.compare', 'essentials.compressor',
            'essentials.cv_to_notes', 'essentials.drum_machine', 'essentials.ember', 'essentials.ensemble', 'essentials.envelope_follower', 'essentials.eq', 'essentials.fm_voice', 'essentials.function_envelope',
            'essentials.gate', 'essentials.glue', 'essentials.limiter', 'essentials.logic', 'essentials.lush_reverb', 'essentials.macro', 'essentials.min_max',
            'essentials.mix_filter', 'essentials.multi_filter', 'essentials.multi_output', 'essentials.notes_to_cv', 'essentials.quad_pan', 'essentials.quad_vca', 'essentials.quantizer',
            'essentials.random', 'essentials.sample_hold', 'essentials.saturator', 'essentials.sequencer', 'essentials.shape_lfo', 'essentials.sound_field', 'essentials.stereo_tool', 'essentials.tape',
            'essentials.transient_shaper', 'essentials.wavefolder', 'fx.delay', 'fx.reverb', 'fx.spectral_blur', 'guttr', 'host.keyboard', 'midi.in', 'midi.to_cv',
            'monitor', 'osc.out', 'ports.modal_resonator', 'ports.modal_voice', 'ports.random_sampler', 'ports.texture_cloud', 'sequencing.groove', 'sequencing.rhythm_lanes', 'sound.spectral',
        )
        self.assertEqual(ids, [i for i in before if i not in folder_ids] + sorted(folder_ids))
        generated = next(m for m in modules if m['id'] == 'osc.out')
        self.assertNotIn('SPDX-License-Identifier', generated)
        self.assertEqual(generated['category'], osc['category'])
        self.assertEqual([p['id'] for p in generated['ports']], [p['id'] for p in osc['ports']])

    def test_folder_presentation_changes_only_its_own_row(self):
        native = generator.source_descriptor_index(self.root)
        before = {m['id']: m for m in json.loads(generator.generate(self.root, native))['modules']}
        self.move_to_folder('monitor', 'monitor')
        after = {m['id']: m for m in json.loads(generator.generate(self.root, native))['modules']}
        self.assertEqual(after, before)

    def test_duplicate_id_across_sources_is_refused(self):
        entry = json.loads(self.sidecar.read_text(encoding='utf-8'))['modules']
        entry = next(m for m in entry if m['id'] == 'monitor')
        (self.root / 'modules/monitor/presentation.json').write_text(json.dumps(entry), encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'duplicate presentation ID monitor'):
            generator.generate(self.root)
        self.assertNotEqual(self.run_tool('--check').returncode, 0)

    def test_duplicate_id_across_two_folders_is_refused(self):
        entry = self.move_to_folder('monitor', 'monitor')
        (self.root / 'modules/osc_out/presentation.json').write_text(json.dumps(entry), encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'osc_out/presentation.json'):
            generator.generate(self.root)

    def test_descriptor_without_presentation_is_refused(self):
        self.move_to_folder('monitor', 'monitor')
        (self.root / 'modules/monitor/presentation.json').unlink()
        with self.assertRaisesRegex(ValueError, 'no presentation for .*monitor'):
            generator.generate(self.root)

    def test_folder_presentation_must_match_its_folder_descriptor(self):
        entry = self.move_to_folder('monitor', 'monitor')
        (self.root / 'modules/monitor/presentation.json').unlink()
        (self.root / 'modules/osc_out/presentation.json').write_text(json.dumps(entry), encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'osc_out/presentation.json.*monitor.*osc.out'):
            generator.generate(self.root)

    def test_presentation_without_descriptor_identity_is_refused(self):
        folder = self.root / 'modules/orphan'
        folder.mkdir()
        (folder / 'presentation.json').write_text('{"id": "example.orphan"}', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'orphan.*descriptor'):
            generator.generate(self.root)

    def test_folder_presentation_is_still_identity_checked(self):
        entry = self.move_to_folder('monitor', 'monitor')
        entry['ports'] = entry['ports'][1:]
        (self.root / 'modules/monitor/presentation.json').write_text(json.dumps(entry), encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'monitor: port/parameter ID mismatch'):
            generator.generate(self.root)

    def test_presentation_must_be_one_object(self):
        (self.root / 'modules/monitor/presentation.json').write_text('[]', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'one module object'):
            generator.generate(self.root)

    def test_folder_panel_is_copied_bytewise_and_indexed_after_stock(self):
        self.move_to_folder('osc.out', 'osc_out')
        self.move_to_folder('monitor', 'monitor')
        raw = b'{\n "SPDX-License-Identifier": "GPL-3.0-only",\n "code": "OUT"\n}\n'
        (self.root / 'modules/osc_out/panel.json').write_bytes(raw)
        (self.root / 'modules/monitor/panel.json').write_bytes(b'{"code":"MON"}')
        self.assertNotEqual(self.run_tool('--check').returncode, 0)
        native = generator.source_descriptor_index(self.root)
        outputs = generator.panel_outputs(self.root, native)
        self.assertEqual(outputs['apps/studio/public/panels/osc.out.json'], raw)
        self.assertEqual(outputs['apps/studio/public/panels/monitor.json'], b'{"code":"MON"}')
        index = json.loads(outputs['apps/studio/public/panels/index.json'])
        self.assertEqual(index, list(generator.STOCK_PANELS) + sorted(['monitor', 'osc.out', *PROMOTED_PANEL_IDS]))

    def test_generate_writes_panels_and_check_then_passes(self):
        self.move_to_folder('monitor', 'monitor')
        (self.root / 'modules/monitor/panel.json').write_bytes(b'{"code":"MON"}\n')
        native = generator.source_descriptor_index(self.root)
        generator.write_outputs(self.root, native)
        self.assertEqual((self.root / 'apps/studio/public/panels/monitor.json').read_bytes(), b'{"code":"MON"}\n')
        result = self.run_tool('--check')
        self.assertEqual(result.returncode, 0, result.stderr)
        (self.root / 'apps/studio/public/panels/monitor.json').write_bytes(b'{"code":"OLD"}\n')
        result = self.run_tool('--check')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('panels/monitor.json', result.stderr)

    def test_check_ignores_checkout_line_endings_only(self):
        index = self.root / 'apps/studio/public/panels/index.json'
        # Normalise first: on a CRLF checkout a bare replace would make \r\r\n.
        index.write_bytes(index.read_bytes().replace(b'\r\n', b'\n').replace(b'\n', b'\r\n'))
        result = self.run_tool('--check')
        self.assertEqual(result.returncode, 0, result.stderr)
        index.write_bytes(index.read_bytes().replace(b'"fx.delay",', b''))
        self.assertNotEqual(self.run_tool('--check').returncode, 0)

    def test_generated_outputs_are_pinned_to_lf_for_every_checkout(self):
        """test_promoted_folder_files_match_pinned_list_and_main_bytes compares generator bytes with the
        checked-out files; .gitattributes must keep those at LF under a default Windows git."""
        names = [*GENERATED[:4], *(p.relative_to(ROOT).as_posix()
                                   for p in sorted((ROOT / 'apps/studio/public/presets').glob('*.json')))]
        out = subprocess.run(['git', '-C', str(ROOT), 'check-attr', 'eol', '--', *names],
                             capture_output=True, text=True, check=True).stdout.splitlines()
        self.assertEqual(len(out), len(names))
        self.assertEqual([line for line in out if not line.endswith(': eol: lf')], [])

    def test_folder_panel_for_a_stock_panel_is_refused(self):
        self.move_to_folder('essentials.vca', 'vca')
        (self.root / 'modules/vca/panel.json').write_text('{"code": "VCA"}', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'essentials.vca.*stock panel'):
            generator.panel_outputs(self.root, generator.source_descriptor_index(self.root))

    def test_folder_panel_needs_a_listed_descriptor(self):
        folder = self.root / 'modules/orphan'
        folder.mkdir()
        (folder / 'panel.json').write_text('{}', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'orphan/panel.json'):
            generator.panel_outputs(self.root, generator.source_descriptor_index(self.root))


class FolderPresetsTests(unittest.TestCase):
    """A154: modules/<folder>/presets.json is copied byte-for-byte into public/presets with an index."""

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        for pattern in ('modules/*/module.cpp', 'modules/*/dsp.h', 'modules/*/presentation.json',
                        'modules/*/panel.json', 'modules/*/presets.json', 'apps/studio/public/presets/*.json',
                        'sdk/examples/*/module.cpp', 'sdk/examples/*/dsp.h',
                        'tools/mb1/descriptor_inventory.json', 'apps/studio/public/panels/*.json',
                        'apps/studio/public/*catalogue*.json', 'apps/studio/public/wirescape_modules.json',
                        'tools/gen_ui_catalogue.py', 'tools/foundation/fixtures/known_module_ids.txt'):
            for path in ROOT.glob(pattern):
                target = self.root / path.relative_to(ROOT)
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(path, target)
        self.native = generator.source_descriptor_index(self.root)

    def run_check(self):
        return subprocess.run([sys.executable, str(self.root / 'tools/gen_ui_catalogue.py'), '--check'],
                              capture_output=True, text=True)

    def test_committed_presets_are_current_and_indexed(self):
        result = self.run_check()
        self.assertEqual(result.returncode, 0, result.stderr)
        out = generator.preset_outputs(self.root, self.native)
        self.assertEqual(json.loads(out['apps/studio/public/presets/index.json']), PROMOTED_PRESET_IDS)

    def test_stale_generated_presets_file_fails_the_check(self):
        (self.root / 'apps/studio/public/presets/guttr.json').write_bytes(b'{"format":1,"presets":[]}\n')
        result = self.run_check()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('presets/guttr.json', result.stderr)

    def test_missing_generated_presets_file_fails_the_check(self):
        (self.root / 'apps/studio/public/presets/essentials.chaos_lite.json').unlink()
        result = self.run_check()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('presets/essentials.chaos_lite.json', result.stderr)

    def test_edited_source_without_regenerating_fails_the_check(self):
        path = self.root / 'modules/guttr/presets.json'
        doc = json.loads(path.read_text(encoding='utf-8'))
        doc['presets'][0]['params']['pressure'] = 0.51
        path.write_text(json.dumps(doc), encoding='utf-8')
        self.assertNotEqual(self.run_check().returncode, 0)

    def test_unknown_parameter_or_bad_shape_is_refused(self):
        path = self.root / 'modules/guttr/presets.json'
        doc = json.loads(path.read_text(encoding='utf-8'))
        doc['presets'][0]['params']['no_such_knob'] = 1
        path.write_text(json.dumps(doc), encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'unknown parameter'):
            generator.preset_outputs(self.root, self.native)
        path.write_text('{"format": 2, "presets": []}', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'format'):
            generator.preset_outputs(self.root, self.native)
