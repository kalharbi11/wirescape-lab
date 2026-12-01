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
        self.assertEqual(len(osc['rows']), 8)
        self.assertEqual(diff({'rows': [{'pattern': '/probe/a', 'kind': 'cv'}] + [{}] * 7}, osc),
                         ['/rows/0/pattern'])
        self.assertEqual(osc['rows'][0]['pattern'], '/probe/b')
        cc = rows['setData CC to CV mapping']['cmd'][1]['value']
        self.assertEqual(len(cc['rows']), 8)
        cfg = next(m for m in base['modules'] if m['id'] == 71)['config']
        self.assertEqual(diff({'rows': cfg['rows'] + [{}] * 7}, cc), ['/rows/0/controller'])
        g = rows['setData Groove pattern']['cmd'][1]['value']
        self.assertEqual(diff(probe.groove_pattern_slot(), g), ['/steps_1/2/key', '/steps_1/2/keys/0'])
        self.assertEqual((g['steps_1'][2]['key'], g['steps_1'][2]['keys'][0]), (64, 64))
        for k in ('length_1', 'length_2', 'tempo_source', 'steps_1', 'steps_2'):
            self.assertIn(k, g)
        for k in ('count_1', 'count_2'):
            self.assertNotIn(k, g)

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


def _rep(ok, code=None, message=None, result=None, comparison=None):
    w = dict(control_comparison=comparison) if comparison else {}
    return dict(ok=ok, code=code, message=message, result=result, bracket_blocks=1,
                b0=1, b1=1, gen_before='1', gen_after='1', segments=[], all_marks=[],
                reference_marks=[], applygraph=dict(ok=ok, code=code, path=None, replaced=None, unapplied=None),
                witnesses={'subject': dict(w), 'tone': dict(w)})


COMPARISON = dict(identical=True, first_mismatch_from_edit=None)


def _doc(rows):
    return dict(provenance=dict(lab_commit='x', dirty=False, date_utc='d', rate=48000, block=64,
                                machine=dict(kind='k', system='s', arch='a', cpu='c')),
                repeats=1, method='m', rows=rows, unsupported=[], skipped=[])


class RefusedAndResults(unittest.TestCase):
    def edit(self, name='setData OSC In routes', cmd='setData'):
        return dict(name=name, cmd=(cmd, {}), subject=5)

    def test_edit_result_keeps_path_replaced_unapplied(self):
        reply = dict(ok=True, result=dict(path='live', replaced=[3], unapplied=[], extra=1))
        self.assertEqual(run.edit_result(reply), dict(path='live', replaced=[3], unapplied=[]))
        self.assertIsNone(run.edit_result(dict(ok=False, code='invalid', result=dict(path='live'))))

    def test_refused_row_has_code_message_and_no_comparison_rows(self):
        msg = 'routes.rows: invalid type, value or length'
        e = self.edit()
        rows = run.build_rows([e], {e['name']: [_rep(False, 'invalid', msg, comparison=COMPARISON)]})
        self.assertTrue(all(r['refused'] for r in rows))
        self.assertEqual(rows[0]['refusals'], [dict(repeat=1, code='invalid', message=msg)])
        text = run.markdown(_doc(rows))
        self.assertIn('## Refused edits', text)
        self.assertIn(f'| setData OSC In routes | 1 | invalid | {msg} |', text)
        table = text.split('## Aligned no-edit comparison by repeat')[1].split('## Refused edits')[0]
        self.assertNotIn('setData OSC In routes', table)
        head = text.split('## Aligned')[0]
        self.assertNotIn('| setData OSC In routes |', head)

    def test_accepted_result_is_in_json_rows_and_subject_table(self):
        res = dict(path='live', replaced=[], unapplied=[])
        e = self.edit('applyGraph one parameter', 'applyGraph')
        rows = run.build_rows([e], {e['name']: [_rep(True, result=res, comparison=COMPARISON)]})
        self.assertEqual(rows[0]['results'], [res])
        self.assertNotIn('refused', rows[0])
        text = run.markdown(_doc(rows))
        self.assertIn('| result |', text)
        self.assertIn('live, replaced [], unapplied []', text)
        self.assertNotIn('## Refused edits', text)
