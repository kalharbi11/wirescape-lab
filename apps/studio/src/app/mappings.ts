// SPDX-License-Identifier: GPL-3.0-only
import type { ModuleRegistry } from '../modules/registry';
import { findParam, normToValue, outputs, valueToNorm } from '../modules/registry';
import type { ModuleParam } from '../modules/types';
import type { Connection, Endpoint, PatchModule, PatchV2 } from '../patch/types';
import { connKey } from '../patch/types';
import { ioObject, ioRows, oscProjection } from '../patch/ioProjection';
import { ccEffectiveRows, splitOscEditorSave } from './ioData';
import { matchOscAddress } from './oscCapture';
import type { OscConfig } from './OscEditor';

/** Controls you turn: a new mapping from one of these takes the knob over and sweeps its whole range. Any other
 * signal output (LFO, envelope, random ...) can be mapped too, but adds to the knob's own value (`deriveModulations`). */
export const MAPPING_SOURCE_MODULES: readonly string[] = ['essentials.macro', 'midi.cc_to_cv', 'osc.in'];
export type MappingSourceKind = 'macro' | 'cc' | 'osc' | 'mod';
/** `row` is 1-8 for a Macros knob, CC or OSC row, and 0 for any other output (kind `mod`). */
export interface MappingSource { kind: MappingSourceKind; label: string; row: number }
/** What a new mapping adds when it does not take the knob over, as a share of the knob's travel. */
export const ADD_AMOUNT = 0.3;
export interface Mapping {
  connection: Connection;
  source: MappingSource;
  parameter: ModuleParam;
  /** Display endpoints in normalized target space (legacy ranges may clamp). */
  min: number;
  max: number;
  inverted: boolean;
  base: number;
  amount: number;
}
const clamp = (n: number) => Math.max(0, Math.min(1, n));
const text = (value: unknown, fallback: string) => typeof value === 'string' && value.length ? value : fallback;
const node = (patch: PatchV2, id: number) => patch.modules.find(m => m.id === id);
const rowIndex = (port: string, prefix: string) =>
  new RegExp('^' + prefix + '([1-8])$').exec(port)?.[1];

const MACRO = 'essentials.macro';
/** Names of one Macros module. Page n is the nth Macros in the patch, and its knobs count on
 * from the page before: 1-8, then 9-16, then 17-24. Parameter and port IDs stay knob1..knob8 / out1..out8. */
export interface MacroNames { page: number; title: string; first: number; knobs: string[] }
export function macroNames(patch: PatchV2, id: number): MacroNames {
  const page = patch.modules.filter(m => m.module === MACRO).findIndex(m => m.id === id) + 1;
  const labels = ioObject(ioObject(node(patch, id)?.data).labels);
  const rows = Array.isArray(labels.rows) ? labels.rows : [];
  const first = (Math.max(1, page) - 1) * 8 + 1;
  return { page, first, title: patch.ui?.labels?.[String(id)] ?? text(labels.page, 'Macros ' + page),
    knobs: Array.from({ length: 8 }, (_, i) => text(ioObject(rows[i]).name, 'Knob ' + (first + i))) };
}

/** A module's name as the user sees it; two unnamed modules of one type also show their ID. */
export function moduleName(patch: PatchV2, registry: ModuleRegistry, id: number): string {
  const m = node(patch, id);
  const own = patch.ui?.labels?.[String(id)];
  if (own) return own;
  if (!m) return '#' + id;
  if (m.module === MACRO) return macroNames(patch, id).title;
  const twins = patch.modules.some(x => x.id !== id && x.module === m.module && !patch.ui?.labels?.[String(x.id)]);
  return (registry.get(m.module)?.name ?? m.module) + (twins ? ' #' + id : '');
}
export function paramName(patch: PatchV2, registry: ModuleRegistry, target: Endpoint): string {
  const m = node(patch, target.module), d = m && registry.get(m.module);
  const knob = m?.module === MACRO ? rowIndex(target.port, 'knob') : undefined;
  if (knob) return macroNames(patch, target.module).knobs[Number(knob) - 1];
  return (d && findParam(d, target.port)?.name) ?? target.port;
}

/** Modules that only reshape a control signal: "where does this go" looks through them to the parameters behind. */
const CV_THROUGH: readonly string[] = ['essentials.scale_offset', 'essentials.slew', 'essentials.arithmetic',
  'essentials.min_max', 'essentials.compare', 'essentials.logic', 'essentials.ab_switch', 'essentials.poly_split'];
export interface OutputTarget { module: string; param: string; via: string[]; to: Endpoint; modulation: boolean }
/** Everything one output moves, by name: modulated parameters and patched inputs, for any module's output. */
export function outputTargets(patch: PatchV2, registry: ModuleRegistry, from: Endpoint): OutputTarget[] {
  const out = new Map<string, OutputTarget>(), seen = new Set<number>([from.module]);
  const walk = (cables: Connection[], via: string[]): void => {
    for (const c of cables) {
      const m = node(patch, c.to.module);
      if (!m) continue;
      const name = moduleName(patch, registry, m.id);
      if (c.kind !== 'modulation' && CV_THROUGH.includes(m.module)) {
        const next = patch.connections.filter(x => x.from.module === m.id);
        if (next.length) {
          if (!seen.has(m.id)) { seen.add(m.id); walk(next, [...via, name]); }
          continue;
        }
      }
      const d = registry.get(m.module);
      const param = c.kind === 'modulation' ? paramName(patch, registry, c.to)
        : d?.ports.find(p => p.direction === 'input' && p.id === c.to.port)?.name ?? c.to.port;
      const key = c.kind + ':' + m.id + ':' + c.to.port;
      if (!out.has(key)) out.set(key, { module: name, param, via, to: c.to, modulation: c.kind === 'modulation' });
    }
  };
  walk(patch.connections.filter(c => c.from.module === from.module && c.from.port === from.port), []);
  return [...out.values()];
}

/** Recognize only the eight signal outputs on the three defined mapping modules.
 * Unknown/legacy document bytes remain untouched; ordinary modulation is not ownership. */
export function mappingSource(patch: PatchV2, endpoint: Endpoint): MappingSource | undefined {
  const m = node(patch, endpoint.module);
  if (!m) return;
  if (m.module === 'essentials.macro') {
    const row = rowIndex(endpoint.port, 'out');
    if (!row) return;
    const names = macroNames(patch, m.id);
    return { kind: 'macro', row: Number(row), label: names.title + ' · ' + names.knobs[Number(row) - 1] };
  }
  if (m.module === 'midi.cc_to_cv') {
    const row = rowIndex(endpoint.port, 'cc');
    if (!row) return;
    const config = ccEffectiveRows(m)[Number(row) - 1];
    const source = patch.connections.find(c => c.kind === 'event' && c.to.module === m.id && c.to.port === 'midi');
    const deviceEndpoint = source && ioObject(node(patch, source.from.module)?.config).endpoint;
    return { kind: 'cc', row: Number(row), label: 'CC ' + config.controller +
      ' · ' + (config.channel === 0 ? 'any channel' : 'ch ' + config.channel) +
      (typeof deviceEndpoint === 'string' ? ' · ' + deviceEndpoint : '') };
  }
  if (m.module === 'osc.in') {
    const row = rowIndex(endpoint.port, 'row');
    if (!row) return;
    const config = oscEffectiveRows(m)[Number(row) - 1];
    return { kind: 'osc', row: Number(row), label: 'OSC ' + text(config.label, text(config.pattern, 'row ' + row)) };
  }
}

function targetParameter(patch: PatchV2, registry: ModuleRegistry, endpoint: Endpoint): ModuleParam | undefined {
  const m = node(patch, endpoint.module);
  const d = m && registry.get(m.module);
  const p = d && findParam(d, endpoint.port);
  return p?.modulatable ? p : undefined;
}

export function deriveMappings(patch: PatchV2, registry: ModuleRegistry): Mapping[] {
  const out: Mapping[] = [];
  for (const c of patch.connections) {
    if (c.kind !== 'modulation') continue;
    const source = mappingSource(patch, c.from);
    const parameter = targetParameter(patch, registry, c.to);
    if (!source || !parameter) continue;
    const base = node(patch, c.to.module)?.parameters?.[c.to.port] ?? parameter.default;
    const amount = c.amount ?? 0;
    const min = valueToNorm(parameter, base);
    out.push({ connection: structuredClone(c), source, parameter, base, amount,
      min, max: clamp(min + amount), inverted: amount < 0 });
  }
  return out;
}

/** Every modulation in the patch as a mapping, whatever its source: what the knob labels, the target lists
 * and the Mappings panel show. `deriveMappings` is the part of it that comes from Macros, CC and OSC. */
export function deriveModulations(patch: PatchV2, registry: ModuleRegistry): Mapping[] {
  const out: Mapping[] = [];
  for (const c of patch.connections) {
    if (c.kind !== 'modulation') continue;
    const m = mappingOf(patch, registry, c);
    if (m) out.push(m);
  }
  return out;
}
function mappingOf(patch: PatchV2, registry: ModuleRegistry, c: Connection): Mapping | undefined {
  const parameter = targetParameter(patch, registry, c.to);
  if (!parameter) return;
  const source = mappingSource(patch, c.from) ?? { kind: 'mod' as const, row: 0, label: sourceName(patch, registry, c.from) };
  const base = node(patch, c.to.module)?.parameters?.[c.to.port] ?? parameter.default;
  const amount = c.amount ?? 0, min = valueToNorm(parameter, base);
  return { connection: c, source, parameter, base, amount, min, max: clamp(min + amount), inverted: amount < 0 };
}

/** A control that sweeps the knob's whole travel replaces it: the knob itself is locked until the amount is lowered.
 * Anything less, and every LFO or envelope, adds to the knob, which stays movable as the starting point. */
export function replacesKnob(m: Mapping): boolean {
  return m.source.kind !== 'mod' && Math.abs(m.amount) >= 0.999 && (m.amount > 0 ? m.min <= 0.001 : m.min >= 0.999);
}

/** The short name a knob label has room for: "LFO", "Macro 9" or the Macros knob's own name, "CC 21", "OSC Kick". */
export function sourceName(patch: PatchV2, registry: ModuleRegistry, from: Endpoint): string {
  const s = mappingSource(patch, from);
  if (s?.kind === 'macro') {
    const names = macroNames(patch, from.module), name = names.knobs[s.row - 1];
    return name === `Knob ${names.first + s.row - 1}` ? `Macro ${names.first + s.row - 1}` : name;
  }
  if (s) return s.label.split(' · ')[0];
  const name = moduleName(patch, registry, from.module), m = node(patch, from.module), d = m && registry.get(m.module);
  const outs = d ? outputs(d).filter(p => p.kind === 'signal') : [];
  // A module's first output is the one its name stands for; the others say which they are.
  return outs[0]?.id === from.port || !d ? name : `${name} ${outs.find(p => p.id === from.port)?.name ?? from.port}`;
}

/** The lowest and highest value an output sends: -1..1, or 0..1 for macros, envelopes, gates and velocities. */
export function sourceSpan(patch: PatchV2, registry: ModuleRegistry, from: Endpoint): [number, number] {
  const m = node(patch, from.module);
  if (!m) return [-1, 1];
  const s = mappingSource(patch, from);
  if (s) return isUnipolar(m, s) ? [0, 1] : [-1, 1];
  const d = registry.get(m.module), hint = String(d && outputs(d).find(p => p.id === from.port)?.hint);
  return ['cv_uni', 'gate', 'trigger'].includes(hint) ? [0, 1] : [-1, 1];
}

/** How one modulation is drawn: a label on its knob, or a cable. Saved per connection in `ui.mappingView`, only
 * where it differs from the default: Macros, CC and OSC are labels, a cable somebody drew from anything else stays one. */
export type MappingView = 'label' | 'cable';
export const defaultMappingView = (sourceModule: string | undefined): MappingView =>
  MAPPING_SOURCE_MODULES.includes(sourceModule ?? '') ? 'label' : 'cable';

export function mappingOwner(patch: PatchV2, registry: ModuleRegistry, target: Endpoint): Mapping | undefined {
  return deriveMappings(patch, registry).find(m =>
    m.connection.to.module === target.module && m.connection.to.port === target.port);
}

/** What an incoming OSC address already moves on this port: learning it again would tie both together. */
export function oscAlreadyMoves(patch: PatchV2, registry: ModuleRegistry, ev: OscLearnEvent): string[] {
  const out: string[] = [];
  for (const m of patch.modules) {
    if (m.module !== 'osc.in' || oscPort(m) !== ev.port) continue;
    oscEffectiveRows(m).forEach((r, i) => {
      if (r.enabled === false || typeof r.pattern !== 'string' || !matchOscAddress(r.pattern, ev.address)) return;
      for (const t of outputTargets(patch, registry, { module: m.id, port: 'row' + (i + 1) }))
        out.push(t.module + ' · ' + t.param);
    });
  }
  return [...new Set(out)];
}

/** The other parameters the same controller knob moves: a CC learned twice drives both (the usual reason
 * a second Macros seems tied to the first). Channel 0 and an all-devices MIDI In overlap with any. */
export function alsoMovedByCc(patch: PatchV2, registry: ModuleRegistry, target: Endpoint): string[] {
  const cc = deriveMappings(patch, registry).filter(m => m.source.kind === 'cc').map(m => {
    const from = node(patch, m.connection.from.module)!;
    const feed = patch.connections.find(c => c.kind === 'event' && c.to.module === from.id && c.to.port === 'midi');
    const config = feed && ioObject(node(patch, feed.from.module)?.config);
    const device = typeof config?.endpoint === 'string' && config.endpoint !== 'all_enabled'
      ? config.endpoint + '|' + (config.system_name ?? '') : '';
    return { m, device, row: ccEffectiveRows(from)[m.source.row - 1] };
  });
  const mine = cc.find(x => x.m.connection.to.module === target.module && x.m.connection.to.port === target.port);
  if (!mine) return [];
  return cc.filter(x => x !== mine && x.row.controller === mine.row.controller &&
    (x.row.channel === mine.row.channel || !x.row.channel || !mine.row.channel) &&
    (x.device === mine.device || !x.device || !mine.device))
    .map(x => moduleName(patch, registry, x.m.connection.to.module) + ' · ' + paramName(patch, registry, x.m.connection.to));
}

export function ownerRefusal(owner: Mapping): Error {
  return new Error('Mapped to ' + owner.source.label + '. Remove that mapping, or map the source to a macro.');
}

function currentMapping(patch: PatchV2, registry: ModuleRegistry, c: Connection): Mapping {
  const found = deriveMappings(patch, registry).find(m => connKey(m.connection) === connKey(c));
  if (!found) throw new Error('The mapping no longer exists.');
  return found;
}

export interface MappingRangeEdit { connection: Connection; base?: number; amount: number }
/** Inputs are normalized target positions. Snap through the descriptor before
 * computing the new amount, so stepped targets use their actual authored base. */
export function planMappingRange(patch: PatchV2, registry: ModuleRegistry, c: Connection,
  end: 'min' | 'max', normalized: number): MappingRangeEdit {
  if (!Number.isFinite(normalized)) throw new Error('Mapping range must be finite.');
  const m = currentMapping(patch, registry, c);
  const value = normToValue(m.parameter, normalized);
  const n = valueToNorm(m.parameter, value);
  return end === 'min' ? { connection: m.connection, base: value, amount: m.max - n }
    : { connection: m.connection, amount: n - m.min };
}

interface ParamWrite { module: number; param: string; value: number }
export interface MappingGraphEdit { patch: PatchV2; connection: Connection; writes: ParamWrite[] }
function write(patch: PatchV2, writes: ParamWrite[], module: number, param: string, value: number): void {
  const m = node(patch, module)!;
  (m.parameters ??= {})[param] = value;
  writes.push({ module, param, value });
}

/** Does this CC or OSC row send 0..1 (a macro always does)? Only such a source can sweep a knob from end to end. */
function isUnipolar(m: PatchModule, source: MappingSource): boolean {
  if (source.kind === 'macro') return true;
  const row = source.kind === 'cc' ? ccEffectiveRows(m)[source.row - 1] :
    ioObject(ioRows(m, 'routes')[source.row - 1]);
  const lo = source.kind === 'cc' ? row.min : row.output_min ?? 0;
  const hi = source.kind === 'cc' ? row.max : row.output_max ?? 1;
  return lo === 0 && hi === 1;
}

/** Pure graph plans: one applyGraph transaction, no mutation before acceptance.
 * A 0..1 control on a knob no other control moves takes the whole range. On a knob another control already moves,
 * and for a control that also goes below zero, it adds a part of the range and leaves the knob's value alone. */
export function planAddMapping(patch: PatchV2, registry: ModuleRegistry, from: Endpoint, to: Endpoint,
  currentTarget?: number, newNodes = 0): MappingGraphEdit {
  requireNodes(patch, newNodes);
  const source = mappingSource(patch, from);
  const p = targetParameter(patch, registry, to);
  if (!source) throw new Error('Not a mapping source.');
  if (!p) throw new Error('sets voices or structure; map it in the Player');
  const sourceNode = node(patch, from.module)!;
  if (source.kind === 'osc' && ioObject(ioRows(sourceNode, 'routes')[source.row - 1]).enabled === false)
    throw new Error('Mapping source is disabled.');
  const takesOver = !mappingOwner(patch, registry, to) && isUnipolar(sourceNode, source);
  const next = structuredClone(patch), writes: ParamWrite[] = [];
  const connection: Connection = { kind: 'modulation', from: structuredClone(from), to: structuredClone(to),
    amount: takesOver ? 1 : ADD_AMOUNT };
  if (!takesOver) { next.connections.push(connection); return { patch: next, connection, writes }; }
  // With an LFO on the knob the value heard now is already modulated; start from the knob's own value instead.
  if (patch.connections.some(c => c.kind === 'modulation' && c.to.module === to.module && c.to.port === to.port))
    currentTarget = undefined;
  if (source.kind === 'macro' && !deriveMappings(patch, registry).some(m =>
    m.connection.from.module === from.module && m.connection.from.port === from.port)) {
    const base = node(patch, to.module)?.parameters?.[to.port] ?? p.default;
    write(next, writes, from.module, 'knob' + source.row,
      valueToNorm(p, currentTarget !== undefined && Number.isFinite(currentTarget) ? currentTarget : base));
  }
  write(next, writes, to.module, to.port, p.minimum);
  next.connections.push(connection);
  return { patch: next, connection, writes };
}

/** When the current source value is unavailable, preserve the authored base.
 * The source contribution is removed without baking unrelated additive cables
 * into the base. A legacy bipolar source is not silently normalized. */
export function planRemoveMapping(patch: PatchV2, registry: ModuleRegistry, c: Connection,
  sourceValue?: number): MappingGraphEdit {
  const m = currentMapping(patch, registry, c);
  const next = structuredClone(patch), writes: ParamWrite[] = [];
  const value = sourceValue !== undefined && Number.isFinite(sourceValue)
    ? normToValue(m.parameter, m.min + m.amount * sourceValue) : m.base;
  write(next, writes, m.connection.to.module, m.connection.to.port, value);
  next.connections = next.connections.filter(x => connKey(x) !== connKey(c));
  return { patch: next, connection: m.connection, writes };
}

/** I5: mapping nodes and Macro pages are graph nodes; the sidecar holds 64 per patch. */
export const MAPPING_NODE_CAP = 64;
export const nodeBudget = (patch: PatchV2) => ({ used: patch.modules.length, cap: MAPPING_NODE_CAP });
function requireNodes(patch: PatchV2, extra: number): void {
  if (extra > 0 && patch.modules.length + extra > MAPPING_NODE_CAP)
    throw new Error('This needs a ' + (patch.modules.length + extra) + 'th node, past the ' + MAPPING_NODE_CAP +
      '-node limit (nodes ' + patch.modules.length + '/' + MAPPING_NODE_CAP +
      '). Mapping nodes and Macro pages count against it; remove a module first.');
}

/** Studio-only `ui.mappingNodes` (0024 3.5): modules the canvas does not draw (Macros are always drawn). */
export const mappingNodeIds = (patch: PatchV2): number[] =>
  Array.isArray(patch.ui?.mappingNodes) ? (patch.ui.mappingNodes as unknown[]).filter((n): n is number => typeof n === 'number') : [];

/** The next Macros module (knobs 9-16, 17-24 ...): one more node, drawn on the canvas like any other. */
export function planAddMacroPage(patch: PatchV2, _registry: ModuleRegistry): { patch: PatchV2; id: number } {
  requireNodes(patch, 1);
  const next = structuredClone(patch);
  const id = Math.max(0, ...next.modules.map(m => m.id)) + 1;
  next.modules.push({ id, module: 'essentials.macro' });
  return { patch: next, id };
}

export type TargetState = { state: 'free' } | { state: 'owned'; owner: Mapping } |
  { state: 'setparam-only'; reason: string };
export const SETPARAM_ONLY_REASON = 'sets voices or structure; map it in the Player';
/** I2/I4: who owns a parameter, or why it cannot be mapped. */
export function targetState(patch: PatchV2, registry: ModuleRegistry, target: Endpoint): TargetState {
  const m = node(patch, target.module);
  const d = m && registry.get(m.module);
  const p = d && findParam(d, target.port);
  if (!p) return { state: 'free' };
  if (!p.modulatable) return { state: 'setparam-only', reason: SETPARAM_ONLY_REASON };
  const owner = mappingOwner(patch, registry, target);
  return owner ? { state: 'owned', owner } : { state: 'free' };
}

/** The receiving port and address of a controller-stream OSC event (0025 §3.2). */
export interface OscLearnEvent { port: number; address: string }
export const oscLearnNoInput = (port: number) =>
  'OSC learn needs an OSC In listening on port ' + port + '; add one first.';
const OSC_ROW_DEFAULT = { argument: 0, kind: 'cv', input_min: 0, input_max: 1, output_min: 0, output_max: 1,
  smoothing_ms: 5, timeout_ms: 0, stale: 'hold' };
/** Effective rows: authored fields over the engine's indexed fallback (OscEditor's picoDefaults). */
function oscEffectiveRows(m: PatchModule): Record<string, unknown>[] {
  const rows = ioRows(m, 'routes');
  return Array.from({ length: 8 }, (_, i) => ({ ...OSC_ROW_DEFAULT, pattern: '/pico1/knob/' + (i + 1),
    timeout_ms: 1000, ...ioObject(rows[i]) }));
}
const oscPort = (m: PatchModule) => { const p = oscProjection(m).port; return typeof p === 'number' ? p : 9000; };
const isDefaultPattern = (pattern: unknown, i: number) =>
  pattern === '/ws/knob/' + (i + 1) || pattern === '/pico1/knob/' + (i + 1);

/**
 * Map mode's OSC learn (0024 §3.5, §3.7): the learned address takes a row of an OSC In on the receiving
 * port. An enabled row that already matches is reused; otherwise the lowest unwired row still on its
 * default pattern is rewritten as cv 0..1; a full OSC In gets a second, hidden one on the same port.
 * One applyGraph; the target takes the full range like every new mapping.
 */
export function planOscLearn(patch: PatchV2, registry: ModuleRegistry, target: Endpoint, ev: OscLearnEvent,
  newId: number, currentTarget?: number): MappingGraphEdit {
  const owner = mappingOwner(patch, registry, target);
  if (owner) throw ownerRefusal(owner);
  if (!targetParameter(patch, registry, target)) throw new Error(SETPARAM_ONLY_REASON);
  const inputs = patch.modules.filter(m => m.module === 'osc.in' && oscPort(m) === ev.port).sort((a, b) => a.id - b.id);
  if (!inputs.length) throw new Error(oscLearnNoInput(ev.port));
  const wired = (id: number, row: number) => patch.connections.some(c => c.from.module === id && c.from.port === 'row' + (row + 1));
  for (const m of inputs) {
    const row = oscEffectiveRows(m).findIndex(r => r.enabled !== false && typeof r.pattern === 'string' &&
      matchOscAddress(r.pattern, ev.address));
    if (row >= 0) return planAddMapping(patch, registry, { module: m.id, port: 'row' + (row + 1) }, target, currentTarget);
  }
  const next = structuredClone(patch);
  let source: Endpoint | undefined;
  for (const m of inputs) {
    const rows = oscEffectiveRows(m);
    const row = rows.findIndex((r, i) => !wired(m.id, i) && isDefaultPattern(r.pattern, i));
    if (row < 0) continue;
    writeOscRow(next, m.id, rows, row, ev.address);
    source = { module: m.id, port: 'row' + (row + 1) };
    break;
  }
  if (!source) {
    requireNodes(patch, 1);
    const lan = oscProjection(inputs[0]).lan === true;
    next.modules.push({ id: newId, module: 'osc.in' });
    const rows = Array.from({ length: 8 }, (_, i) => ({ ...OSC_ROW_DEFAULT, pattern: '/ws/knob/' + (i + 1) }));
    writeOscRow(next, newId, rows, 0, ev.address, { port: ev.port, lan });
    next.ui = { ...next.ui, mappingNodes: [...mappingNodeIds(patch), newId] };
    source = { module: newId, port: 'row1' };
  }
  return planAddMapping(next, registry, source, target, currentTarget);
}

function writeOscRow(patch: PatchV2, id: number, rows: Record<string, unknown>[], row: number, address: string,
  construction?: { port: number; lan: boolean }): void {
  const i = patch.modules.findIndex(m => m.id === id);
  const m = patch.modules[i];
  const cfg = oscProjection(m);
  const draft = { ...(construction ?? { port: oscPort(m), lan: cfg.lan === true }),
    ...(cfg.version === 1 ? { version: 1 } : {}),
    rows: rows.map((r, n) => n === row ? { ...r, ...OSC_ROW_DEFAULT, pattern: address, enabled: true } : r) };
  patch.modules[i] = splitOscEditorSave(m, draft as unknown as OscConfig).authored;
}
