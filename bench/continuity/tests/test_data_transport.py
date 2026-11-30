# SPDX-License-Identifier: GPL-3.0-only
"""A176 gap 3: setData per data user and setTransport rows (no engine, no devices)."""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import probe
import run

HELLO = {'capabilities': ['applyGraph', 'transport'], 'catalogue': {'modules': [
    {'id': 'sequencing.groove', 'data_slots': ['pattern']},
    {'id': 'osc.in', 'data_slots': ['routes']},
    {'id': 'midi.cc_to_cv', 'data_slots': ['mapping']}]}}


def diff(a, b, path=''):
    """Leaf paths where two JSON values differ."""
    if isinstance(a, dict) and isinstance(b, dict) and a.keys() == b.keys():
        return [d for k in a for d in diff(a[k], b[k], f'{path}/{k}')]
    if isinstance(a, list) and isinstance(b, list) and len(a) == len(b):
        return [d for i, (x, y) in enumerate(zip(a, b)) for d in diff(x, y, f'{path}/{i}')]
    return [] if a == b else [path]


class DataRows(unittest.TestCase):
    def rows(self):
        return {e['name']: e for e in probe.edits() if e['cmd'][0] == 'setData'}

    def test_one_row_per_data_user_with_subjects(self):
        rows = self.rows()
        self.assertEqual(set(rows), {'setData Groove pattern', 'setData OSC In routes',
                                     'setData CC to CV mapping'})
        self.assertEqual({(e['cmd'][1]['moduleId'], e['cmd'][1]['slot']) for e in rows.values()},
                         {(60, 'pattern'), (70, 'routes'), (71, 'mapping')})
        g = rows['setData Groove pattern']
        self.assertEqual((g['subject'], g['changes_subject']), (7, True))
        for n in ('setData OSC In routes', 'setData CC to CV mapping'):
            self.assertIsNone(rows[n]['subject'])
            self.assertFalse(rows[n].get('changes_subject', False))

    def test_each_payload_differs_from_base_in_one_field(self):
        rows = self.rows()
        base = probe.base()
        osc = rows['setData OSC In routes']['cmd'][1]['value']
        self.assertEqual(diff({'rows': [{'pattern': '/probe/a', 'kind': 'cv'}]}, osc), ['/rows/0/pattern'])
        self.assertEqual(osc['rows'][0]['pattern'], '/probe/b')
        cc = rows['setData CC to CV mapping']['cmd'][1]['value']
        self.assertEqual(diff(next(m for m in base['modules'] if m['id'] == 71)['config'], cc),
                         ['/rows/0/controller'])
        g = rows['setData Groove pattern']['cmd'][1]['value']
        self.assertEqual(diff(probe.groove_pattern_slot(), g), ['/steps_1/2/key'])
        for k in ('length_1', 'length_2', 'count_1', 'count_2', 'tempo_source', 'steps_1', 'steps_2'):
            self.assertIn(k, g)

    def test_slot_names_are_in_requires(self):
        for e in self.rows().values():
            self.assertEqual(e['requires']['slot'], e['cmd'][1]['slot'])


class TransportRow(unittest.TestCase):
    def test_bpm_while_playing(self):
        (e,) = [e for e in probe.edits() if e['cmd'][0] == 'setTransport']
        self.assertEqual(e['name'], 'setTransport bpm')
        self.assertEqual(e['cmd'][1], dict(bpm=121, playing=True))
        self.assertIsNone(e['subject'])


class Skips(unittest.TestCase):
    def test_full_catalogue_skips_nothing(self):
        kept, skipped = run.split_skipped(probe.edits(), HELLO)
        self.assertEqual(skipped, [])
        self.assertEqual(len(kept), len(probe.edits()))

    def test_missing_data_slots_skips_that_module_with_reason(self):
        hello = {**HELLO, 'catalogue': {'modules': [
            {'id': 'sequencing.groove'}, {'id': 'osc.in', 'data_slots': ['routes']},
            {'id': 'midi.cc_to_cv', 'data_slots': ['mapping']}]}}
        kept, skipped = run.split_skipped(probe.edits(), hello)
        self.assertEqual([s['name'] for s in skipped], ['setData Groove pattern'])
        self.assertIn('pattern', skipped[0]['reason'])
        self.assertNotIn('setData Groove pattern', {e['name'] for e in kept})
        self.assertIn('setData OSC In routes', {e['name'] for e in kept})

    def test_no_transport_capability_skips_the_transport_row(self):
        _, skipped = run.split_skipped(probe.edits(), {**HELLO, 'capabilities': ['applyGraph']})
        self.assertEqual([s['name'] for s in skipped], ['setTransport bpm'])
        self.assertIn('transport', skipped[0]['reason'])


if __name__ == '__main__':
    unittest.main()
