// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { grooveExecution, grooveEditorConfig, mergeGroovePattern, classifyGrooveApply } from '../src/groove/livePattern';
import { stepFor, upgrade, newGrooveConfig } from '../src/groove/pattern';
import { GrooveSession } from '../src/groove/GrooveSession';
import type { PatchDoc } from '../src/patch/PatchDoc';
import type { PatchModule, PatchV2 } from '../src/patch/types';

test('Groove E3b projection separates live fields and preserves typed rows', () => {
  const cfg = { version: 2, bpm: 120, tempo_source: 'host', extra: 'preserved',
    tracks: [{ length: 8, div: 2, armed: false, steps: [
      { kind: 'note', key: 64, keys: [64, 60, 67], velocity: .75, gate: .5,
        cond: { type: 'ab', a: 1, b: 2 }, mod1: .25, custom: true },
      { kind: 'tie', gate: .25 }, { kind: 'rest' },
    ] }] };
  const before = structuredClone(cfg);
  const first = grooveExecution(cfg)!;
  expect(first.config).toEqual({ version: 2, bpm: 120, tracks: [{ armed: false, div: 2 }] });
  expect(first.pattern.length_1).toBe(8);
  expect(first.pattern.length_2).toBe(32);
  expect(first.pattern.tempo_source).toBe('host');
  expect(first.pattern.steps_1).toHaveLength(64);
  expect(first.pattern.steps_1[0]).toEqual({ kind: 'note', key: 64, keys: [64, 60, 67, 0, 0],
    key_count: 3, velocity: .75, gate_q: 2, cond_type: 2, cond_a: 1, cond_b: 2, mod1: .25, mod2: 0 });
  expect(first.pattern.steps_1[1]).toMatchObject({ kind: 'tie', gate_q: 1 });
  expect(first.pattern.steps_1[2]).toEqual({});
  expect(cfg).toEqual(before);
  const edited = structuredClone(cfg);
  edited.tracks[0]!.length = 16;
  edited.tracks[0]!.steps[0]!.velocity = .5;
  const second = grooveExecution(edited)!;
  expect(second.config).toEqual(first.config);
  expect(second.pattern).not.toEqual(first.pattern);
  edited.bpm = 130;
  expect(grooveExecution(edited)!.config).not.toEqual(first.config);
});

test('Groove E3b legacy v1 keeps 32-step meaning and invalid chords are not repaired', () => {
  const legacy = { version: 1, bpm: 120, tracks: [{ steps: [{ kind: 'note', key: 72, velocity: .8 }] }] };
  const projected = grooveExecution(legacy)!;
  expect(projected.config).toEqual({ version: 1, bpm: 120, tracks: [{}] });
  expect(projected.pattern.length_1).toBe(32);
  expect(projected.pattern.steps_1[0]).toMatchObject({ key: 72, keys: [72, 0, 0, 0, 0],
    velocity: Math.fround(.8), key_count: 1 });
  expect(grooveExecution({ version: 2, bpm: 120, tracks: [{ steps: [
    { kind: 'note', key: 60, keys: [60, 60], velocity: 1 }] }] })).toBeNull();
});

test('Groove E3b canonical data hydrates the editor, explicit slot wins and unknown fields survive save', () => {
  const module = { config: { version: 2, bpm: 120, tracks: [{ div: 2,
    steps: [{ kind: 'note', key: 60, velocity: 1 }] }] }, data: { future_slot: { keep: true },
    pattern: { length_1: 8, length_2: 32, tempo_source: 'host', future: { opaque: true },
      steps_1: [{ kind: 'note', key: 72, velocity: .5, key_count: 2, keys: [72, 67, 0, 0, 0],
        gate_q: 2, cond_type: 1, cond_a: 50, future_row: 9 }], steps_2: [] } } };
  const before = structuredClone(module);
  const editor = grooveEditorConfig(module)!;
  expect(editor.tracks[0]!.steps[0]).toEqual({ kind: 'note', key: 72, velocity: .5,
    keys: [72, 67], gate: .5, cond: { type: 'chance', p: 50 } });
  expect(editor.tracks[0]!.length).toBe(8);
  expect(editor.tempo_source).toBe('host');
  editor.tracks[0]!.steps[0]!.velocity = .75;
  const wire = grooveExecution(editor)!.pattern;
  expect(wire.steps_1[0]).not.toHaveProperty('future_row');
  const saved = mergeGroovePattern(module.data, wire);
  expect(saved.future_slot).toEqual({ keep: true });
  expect(saved.pattern).toMatchObject({ future: { opaque: true } });
  expect((saved.pattern as { steps_1: unknown[] }).steps_1[0]).toMatchObject({ future_row: 9, velocity: .75 });
  expect(module).toEqual(before);
  expect(grooveEditorConfig({ config: module.config, data: { pattern: { length_1: 12 } } })).toBeNull();
  expect(grooveEditorConfig({ config: module.config, data: { pattern: {} } })!.tracks[0]!.steps).toEqual([]);
});

test('Groove E3b canonical hidden rows stay intact until an explicit truncation', () => {
  const rows = Array.from({ length: 10 }, (_, i) => i === 9
    ? { kind: 'note', key: 65, keys: [65, 0, 0, 0, 0], velocity: .5 } : {});
  const module = { config: { version: 2, bpm: 120, tracks: [{}] },
    data: { pattern: { length_1: 8, steps_1: rows } } };
  const editor = grooveEditorConfig(module)!;
  expect(editor.tracks[0]!.steps[9]).toMatchObject({ kind: 'note', key: 65 });
  const wire = grooveExecution(editor, true)!.pattern;
  expect(wire.steps_1[9]).toMatchObject({ kind: 'note', key: 65 });
  editor.tracks[0]!.steps.length = 8; // explicit editor length truncation
  expect(grooveExecution(editor, true)!.pattern.steps_1[9]).toEqual({});
  for (const invalid of [{ length_1: null }, { tempo_source: null }, { steps_1: null },
    { steps_1: [{ velocity: null }] }, { steps_1: [{ kind: null }] }]) {
    expect(grooveEditorConfig({ config: module.config, data: { pattern: invalid } })).toBeNull();
  }
});

test('Groove E3b one-track edit does not clear authored inactive-track rows', () => {
  const pattern = { length_1: 8, length_2: 64, steps_1: [],
    steps_2: [{ kind: 'note', key: 67, keys: [67, 0, 0, 0, 0], velocity: .5, future_row: 9 }] };
  const module = { config: { version: 2, bpm: 120, tracks: [{}] }, data: { pattern } };
  const editor = grooveEditorConfig(module)!;
  expect(editor.tracks).toHaveLength(1);
  editor.tracks[0]!.steps.push({ kind: 'note', key: 60, velocity: .5 });
  const wire = grooveExecution(editor, true, pattern)!.pattern;
  expect(wire.length_2).toBe(64);
  expect(wire.steps_2).toEqual([{ kind: 'note', key: 67, keys: [67, 0, 0, 0, 0], velocity: .5 }]);
  const saved = mergeGroovePattern(module.data, wire);
  expect((saved.pattern as { steps_2: unknown[] }).steps_2).toEqual(pattern.steps_2);
});

test('Groove E3b canonical slot removal reads silent descriptor defaults in the editor', () => {
  const config = { version: 2, bpm: 120, tracks: [{ div: 2, armed: false }] };
  for (const data of [undefined, {}, { future_slot: { keep: true } }]) {
    const editor = grooveEditorConfig({ config, data })!;
    expect(editor.tempo_source).toBe('internal');
    expect(editor.tracks).toEqual([{ div: 2, armed: false, length: 32, steps: [] }]);
  }
  const legacy = { version: 1, bpm: 120, tracks: [{ steps: [{ kind: 'note', key: 72, velocity: .8 }] }] };
  expect(grooveEditorConfig({ config: legacy, data: {} })).toEqual(legacy);
  expect(grooveEditorConfig({ config, data: { pattern: null } })).toBeNull();
});

test('Groove E3b A90 pattern-only Apply preserves v1 construction and unrelated saved bytes', () => {
  const module = { id: 17, config: { version: 1, bpm: 120, tracks: [{ armed: true }] },
    data: { other: { keep: true }, pattern: { length_1: 32, length_2: 64,
      steps_1: [{ kind: 'note', key: 60, keys: [60, 0, 0, 0, 0], velocity: .5 },
        { kind: 'tie', future: 'untouched' }],
      steps_2: [{ kind: 'note', key: 72, keys: [72, 0, 0, 0, 0], velocity: .75 }],
      future: 3 } } };
  const before = structuredClone(module);
  const editor = grooveEditorConfig(module)!;
  stepFor(editor, 0, 0).key = 61; // upgrade() adds the absent second track to the view
  expect(editor.tracks).toHaveLength(2);
  const result = classifyGrooveApply(module, editor)!;
  expect(result.kind).toBe('pattern');
  if (result.kind !== 'pattern') throw new Error('expected live pattern');
  const expected = structuredClone(module);
  expected.data.pattern.steps_1[0] = { kind: 'note', velocity: .5, key: 61, keys: [61, 0, 0, 0, 0] };
  expect(result.saved).toEqual(expected);
  expect(JSON.stringify(result.saved.config)).toBe(JSON.stringify(before.config));
  expect(result.pattern.steps_1[0]).toMatchObject({ key: 61, keys: [61, 0, 0, 0, 0] });
  expect(result.pattern.steps_2).toEqual(module.data.pattern.steps_2);
  expect(module).toEqual(before);
  expect(grooveEditorConfig(result.saved)!.tracks).toHaveLength(1);
  expect(grooveEditorConfig(result.saved)!.tracks[0]!.steps[0]!.key).toBe(61);
});

test('Groove E3b A90 divisor and explicit absent-track edits disclose construction', () => {
  const module = { config: { version: 1, bpm: 120, tracks: [{ steps: [{ kind: 'note', key: 60, velocity: .5 }] }] } };
  const note = grooveEditorConfig(module)!;
  stepFor(note, 0, 0).key = 62;
  const live = classifyGrooveApply(module, note)!;
  expect(live.kind).toBe('pattern');
  if (live.kind === 'pattern') {
    expect(live.saved.config).toEqual(module.config);
    expect(grooveEditorConfig(live.saved)!.tracks[0]!.steps[0]!.key).toBe(62);
  }
  const divisor = grooveEditorConfig(module)!;
  upgrade(divisor);
  divisor.tracks[0]!.div = 2;
  expect(classifyGrooveApply(module, divisor)).toMatchObject({ kind: 'construction', reason: 'divisor' });
  const second = grooveEditorConfig(module)!;
  stepFor(second, 1, 0).kind = 'note';
  expect(classifyGrooveApply(module, second)).toMatchObject({ kind: 'construction', reason: 'track-count' });
  const explicit = grooveEditorConfig(module)!;
  upgrade(explicit);
  expect(classifyGrooveApply(module, explicit, true)).toMatchObject({ kind: 'construction', reason: 'track-count' });
});

test('Groove E3b A90 absent or empty config preserves native v1 one-track default', () => {
  // Config{} in modules/groove/config.h: authored_version=1, track_count=1,
  // BPM=120. The live descriptor defaults to 32 steps, not the editor's
  // old new-module two-track template.
  const modules: { id: number; config?: unknown; data?: unknown }[] = [
    { id: 17 },
    { id: 17, config: {} },
    { id: 17, data: { future_slot: { keep: true }, pattern: {} } },
  ];
  for (const module of modules) {
    const before = structuredClone(module);
    const editor = grooveEditorConfig(module)!;
    expect(editor.tracks).toHaveLength(1);
    expect(editor.tracks[0]!.length).toBe(32);
    const note = stepFor(editor, 0, 0);
    note.kind = 'note';
    note.key = 63;
    note.velocity = .5;
    const live = classifyGrooveApply(module, editor);
    expect(live?.kind).toBe('pattern');
    if (live?.kind !== 'pattern') throw new Error('expected live pattern');
    expect(Object.prototype.hasOwnProperty.call(live.saved, 'config')).toBe(Object.prototype.hasOwnProperty.call(before, 'config'));
    expect(live.saved.config).toEqual(before.config);
    expect(live.pattern.length_1).toBe(32);
    expect(live.pattern.steps_1[0]).toMatchObject({ kind: 'note', key: 63, velocity: .5 });
    expect(grooveEditorConfig(live.saved)!.tracks).toHaveLength(1);
    expect(grooveEditorConfig(live.saved)!.tracks[0]!.steps[0]!.key).toBe(63);
    expect(module).toEqual(before);
    expect(classifyGrooveApply(module, editor, true)).toMatchObject({
      kind: 'construction', reason: 'track-count' });
  }
});


test('Groove E3b session projects accepted data, not the editor draft, until ACK', () => {
  const config = { version: 1, bpm: 120, tracks: [{ armed: true }] };
  const data = { pattern: { length_1: 32, steps_1: [{ kind: 'note', key: 60,
    keys: [60, 0, 0, 0, 0], velocity: .5 }], extra: 17 } };
  const original: PatchModule = { id: 1, module: 'sequencing.groove', config, data };
  const modules = new Map([[1, structuredClone(original)]]);
  const doc = { modules, on: () => () => {} } as unknown as PatchDoc;
  const session = new GrooveSession(doc);
  const patch = (): PatchV2 => ({ format: 'wirescape.native.patch', version: 2,
    modules: [...modules.values()], connections: [] });
  expect(session.project(patch()).modules[0]?.data).toEqual(data);
  const draft = session.editorConfig(1)!;
  expect(draft.tracks[0]!.steps[0]!.key).toBe(60);
  stepFor(draft, 0, 0).key = 61;
  modules.get(1)!.config = draft;
  expect(session.isDraft(1)).toBe(true);
  const edit = session.classify(1);
  expect(edit?.kind).toBe('pattern');
  if (edit?.kind !== 'pattern') throw new Error('expected pattern');
  expect(session.project(patch()).modules[0]?.data).toEqual(data);
  expect(session.appliedFields(1)).toEqual({ config, data });
  const restore = session.checkpoint();
  session.acceptPattern(1, edit.saved);
  modules.get(1)!.config = edit.saved.config;
  modules.get(1)!.data = edit.saved.data;
  expect(session.isDraft(1)).toBe(false);
  expect(session.editorConfig(1)!.tracks[0]!.steps[0]!.key).toBe(61);
  expect(session.project(patch()).modules[0]?.data).toEqual(edit.saved.data);
  expect(edit.saved.config).toEqual(config);
  expect(edit.saved.data.pattern).toMatchObject({ extra: 17 });
  restore();
  expect(session.project(patch()).modules[0]?.data).toEqual(data);
});


test('Groove E3b construction staging refreshes canonical data and restores on refusal', () => {
  const original: PatchModule = { id: 1, module: 'sequencing.groove',
    config: { version: 1, bpm: 120, tracks: [{}] },
    data: { pattern: { length_1: 32, steps_1: [{ kind: 'note', key: 60,
      keys: [60, 0, 0, 0, 0], velocity: .5 }], future: 'keep' } } };
  const modules = new Map([[1, structuredClone(original)]]);
  const doc = { modules, on: () => () => {} } as unknown as PatchDoc;
  const session = new GrooveSession(doc);
  const patch = (): PatchV2 => ({ format: 'wirescape.native.patch', version: 2,
    modules: [...modules.values()], connections: [] });
  session.project(patch());
  const edited = session.editorConfig(1)!;
  stepFor(edited, 0, 0).key = 65;
  edited.tracks[0]!.div = 4;
  modules.get(1)!.config = edited;
  expect(session.classify(1)).toMatchObject({ kind: 'construction', reason: 'divisor' });
  const next = session.constructionFields(1)!;
  expect(grooveEditorConfig(next)!.tracks[0]!.steps[0]!.key).toBe(65);
  expect(grooveEditorConfig(next)!.tracks[0]!.div).toBe(4);
  expect(next.data).toMatchObject({ pattern: { future: 'keep' } });
  const undo = session.stageFields(1, next);
  expect(session.project(patch()).modules[0]?.data).toEqual(next.data);
  undo();
  expect(session.project(patch()).modules[0]?.data).toEqual(original.data);
  expect(session.isDraft(1)).toBe(true);
});

test('newGrooveConfig: host is a v2 config; internal is today\'s absent config byte for byte (0008 decision 8)', () => {
  expect(newGrooveConfig('internal')).toBeUndefined();
  const host = newGrooveConfig('host')!;
  expect(host.version).toBe(2);
  expect(host.tempo_source).toBe('host');
  expect(grooveExecution(host)!.pattern.tempo_source).toBe('host');
});
