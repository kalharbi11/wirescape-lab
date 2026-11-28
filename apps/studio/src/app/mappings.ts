// SPDX-License-Identifier: GPL-3.0-only
import type { ModuleRegistry } from '../modules/registry';
import { findParam, normToValue, valueToNorm } from '../modules/registry';
import type { ModuleParam } from '../modules/types';
import type { Connection, Endpoint, PatchModule, PatchV2 } from '../patch/types';
import { connKey } from '../patch/types';
import { ioObject, ioRows, oscProjection } from '../patch/ioProjection';
import { ccEffectiveRows, splitOscEditorSave } from './ioData';
import { matchOscAddress } from './oscCapture';
import type { OscConfig } from './OscEditor';

/** The one list of module types that can be a mapping source. */
export const MAPPING_SOURCE_MODULES: readonly string[] = ['essentials.macro', 'midi.cc_to_cv', 'osc.in'];
export type MappingSourceKind = 'macro' | 'cc' | 'osc';
export interface MappingSource { kind: MappingSourceKind; label: string; row: number }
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

/** Recognize only the eight signal outputs on the three defined mapping modules.
 * Unknown/legacy document bytes remain untouched; ordinary modulation is not ownership. */
export function mappingSource(patch: PatchV2, endpoint: Endpoint): MappingSource | undefined {
  const m = node(patch, endpoint.module);
  if (!m) return;
  if (m.module === 'essentials.macro') {
    const row = rowIndex(endpoint.port, 'out');
    if (!row) return;
    const labels = ioObject(ioObject(m.data).labels);
    const names = Array.isArray(labels.rows) ? labels.rows : [];
    const page = patch.modules.filter(x => x.module === m.module).findIndex(x => x.id === m.id) + 1;
    return { kind: 'macro', row: Number(row), label: text(labels.page, 'Macros ' + page) +
      ' · ' + text(ioObject(names[Number(row) - 1]).name, 'Knob ' + row) };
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
    const config = ioObject(ioRows(m, 'routes')[Number(row) - 1]);
    return { kind: 'osc', row: Number(row), label: 'OSC ' + text(config.pattern, 'row ' + row) };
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

export function mappingOwner(patch: PatchV2, registry: ModuleRegistry, target: Endpoint): Mapping | undefined {
  return deriveMappings(patch, registry).find(m =>
    m.connection.to.module === target.module && m.connection.to.port === target.port);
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

/** New mappings require a unipolar source; historical bipolar CC/OSC
 * mappings remain visible with their actual authored base/amount. */
function requireUnipolar(m: PatchModule, source: MappingSource): void {
  if (source.kind === 'macro') return;
  const row = source.kind === 'cc' ? ccEffectiveRows(m)[source.row - 1] :
    ioObject(ioRows(m, 'routes')[source.row - 1]);
  const lo = source.kind === 'cc' ? row.min : row.output_min ?? 0;
  const hi = source.kind === 'cc' ? row.max : row.output_max ?? 1;
  if (lo !== 0 || hi !== 1) throw new Error('Mapping source must output 0..1.');
  if (source.kind === 'osc' && row.enabled === false) throw new Error('Mapping source is disabled.');
}

/** Pure graph plans: one applyGraph transaction, no mutation before acceptance. */
export function planAddMapping(patch: PatchV2, registry: ModuleRegistry, from: Endpoint, to: Endpoint,
  currentTarget?: number, newNodes = 0): MappingGraphEdit {
  requireNodes(patch, newNodes);
  const owner = mappingOwner(patch, registry, to);
  if (owner) throw ownerRefusal(owner);
  const source = mappingSource(patch, from);
  const p = targetParameter(patch, registry, to);
  if (!source) throw new Error('Not a mapping source.');
  if (!p) throw new Error('sets voices or structure; map it in the Player');
  requireUnipolar(node(patch, from.module)!, source);
  const next = structuredClone(patch), writes: ParamWrite[] = [];
  const connection: Connection = { kind: 'modulation', from: structuredClone(from), to: structuredClone(to), amount: 1 };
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

/** Studio-only `ui.mappingNodes` (0024 3.5): modules the canvas does not draw. */
export const mappingNodeIds = (patch: PatchV2): number[] =>
  Array.isArray(patch.ui?.mappingNodes) ? (patch.ui.mappingNodes as unknown[]).filter((n): n is number => typeof n === 'number') : [];

/** A new Macro page: one more node, hidden from the canvas, shown in the Mappings panel. */
export function planAddMacroPage(patch: PatchV2, _registry: ModuleRegistry): { patch: PatchV2; id: number } {
  requireNodes(patch, 1);
  const next = structuredClone(patch);
  const id = Math.max(0, ...next.modules.map(m => m.id)) + 1;
  next.modules.push({ id, module: 'essentials.macro' });
  next.ui = { ...next.ui, mappingNodes: [...mappingNodeIds(patch), id] };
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
