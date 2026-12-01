// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { parsePrintConfig, syncRows } from '../src/app/scriptSync';
import type { OscRow } from '../src/app/OscEditor';

const row = (n: number, extra: Partial<OscRow> = {}): OscRow => ({
  pattern: `/ws/knob/${n}`, argument: 0, kind: 'cv', input_min: 0, input_max: 1,
  output_min: 0, output_max: 1, smoothing_ms: 5, timeout_ms: 0, stale: 'hold', ...extra });
const blank = (): OscRow[] => Array.from({ length: 8 }, (_, i) => row(i + 1, { pattern: '' }));
const decl = (label: string, extra: Partial<OscRow> = {}): OscRow =>
  row(1, { pattern: `/ws/${label.toLowerCase()}`, label, ...extra });

test('match by label updates in place and keeps the index', () => {
  const current = blank();
  current[3] = row(4, { label: 'Filter', pattern: '/old', output_max: 5 });
  const { rows, overflow } = syncRows(current, [decl('Filter', { pattern: '/ws/new', output_max: 1, kind: 'gate' })]);
  expect(rows[3]).toMatchObject({ label: 'Filter', pattern: '/ws/new', output_max: 1, kind: 'gate' });
  expect(rows).toHaveLength(8);
  expect(overflow).toEqual([]);
});

test('a new output takes the first free unlabelled row, in index order', () => {
  const current = blank();
  current[0] = row(1, { label: 'Kick' });
  current[1] = row(2, { pattern: '/hand/2' }); // hand-made, enabled, unlabelled: protected
  current[2] = row(3, { enabled: false }); // disabled, unlabelled: free
  const { rows } = syncRows(current, [decl('Kick'), decl('Snare')]);
  expect(rows[1]).toEqual(current[1]);
  expect(rows[2]).toMatchObject({ label: 'Snare', pattern: '/ws/snare' });
  expect(rows[2].enabled).toBeUndefined();
});

test('a removed output is disabled and keeps its label and fields', () => {
  const current = blank();
  current[0] = row(1, { label: 'Kick', output_max: 3 });
  const { rows } = syncRows(current, []);
  expect(rows[0]).toEqual({ ...current[0], enabled: false });
  expect(rows).toHaveLength(8);
});

test('a ninth output overflows by label and nothing shifts', () => {
  const current = Array.from({ length: 8 }, (_, i) => row(i + 1, { label: `L${i}` }));
  const { rows, overflow } = syncRows(current, [...current.map(r => decl(r.label!)), decl('Ninth')]);
  expect(overflow).toEqual(['Ninth']);
  expect(rows.map(r => r.label)).toEqual(current.map(r => r.label));
});

test('a second sync with the same declaration is a no-op', () => {
  const declared = [decl('A'), decl('B')];
  const current = blank();
  current[5] = row(6, { label: 'Gone' });
  const once = syncRows(current, declared);
  const twice = syncRows(once.rows, declared);
  expect(twice.rows).toEqual(once.rows);
  expect(twice.overflow).toEqual([]);
});

test('an unlabelled hand-made row is never overwritten unless disabled or empty', () => {
  const current = Array.from({ length: 8 }, (_, i) => row(i + 1, { pattern: `/hand/${i + 1}` }));
  const { rows, overflow } = syncRows(current, [decl('X')]);
  expect(rows).toEqual(current);
  expect(overflow).toEqual(['X']);
});

test('parsePrintConfig accepts the 0025 example and ignores unknown keys', () => {
  const doc = {
    format: 'wirescape.script', version: 1, name: 'generative_ws', port: 9000, extra: true,
    outputs: [{ name: 'Kick', address: '/ws/kick', kind: 'trigger' }],
    oscIn: [{ port: 9000, rows: [{ label: 'Kick', pattern: '/ws/kick', argument: 0, kind: 'trigger',
      input_min: 0, input_max: 1, output_min: 0, output_max: 1, smoothing_ms: 0, timeout_ms: 0, stale: 'hold', novel: 1 }] }],
  };
  const result = parsePrintConfig(JSON.stringify(doc));
  expect(result.ok).toBe(true);
  if (result.ok) {
    expect(result.value.oscIn[0].rows[0].label).toBe('Kick');
    expect('novel' in result.value.oscIn[0].rows[0]).toBe(false);
  }
});

test('parsePrintConfig rejects a wrong format with readable errors', () => {
  const result = parsePrintConfig(JSON.stringify({ format: 'other', version: 1, oscIn: [] }));
  expect(result.ok).toBe(false);
  if (!result.ok) expect(result.errors[0]).toContain('format');
  expect(parsePrintConfig('{nope').ok).toBe(false);
});

test('SC6c: untouched generic default rows are free unless cabled; Pico defaults are not', () => {
  const generic = Array.from({ length: 8 }, (_, i) => row(i + 1));
  const r = syncRows(generic, [decl('A'), decl('B')], new Set([0]));
  expect(r.overflow).toEqual([]);
  expect(r.rows[0]).toEqual(generic[0]);
  expect(r.rows.slice(1, 3).map(x => x.label)).toEqual(['A', 'B']);
  const pico = generic.map((x, i) => ({ ...x, pattern: `/pico1/knob/${i + 1}`, timeout_ms: 1000 }));
  expect(syncRows(pico, [decl('A')]).overflow).toEqual(['A']);
});
