// SPDX-License-Identifier: GPL-3.0-only
import type { PatchV2, PatchModule, PatchUi, Connection, Endpoint } from './types';
import { EMPTY_PATCH, connKey } from './types';
import { ccEffectiveRows } from '../app/ioData';
import { defaultMappingView, type MappingView } from '../app/mappings';
import catalogue from '../../public/wirescape_modules.json' with { type: 'json' };

const descriptors = new Map(catalogue.modules.map(m => [m.id, m]));
const outputRoutes = (module: number) => [0, 1].map(bus_channel => ({ module, port: 'audio', bus_channel }));

/** One patch `outputs` entry: a module output port sent to device bus `bus_channel` (0..15). */
export interface OutputRoute { module: number; port: string; bus_channel: number; [extra: string]: unknown }
/** One undoable routing gesture on a module: new buses per port, optionally a new rail count. */
export interface RouteEdit {
  module: number;
  routes: { port: string; buses: number[] }[];
  portsShown?: { dir: 'input' | 'output'; count: number };
}
/** Device buses a route may name (patch/types.ts `outputs`; bus n plays on device channel n + 1). */
export const BUS_COUNT = 16;
const MULTI_OUT_INPUT = /^in([1-9]|1[0-6])$/;
/**
 * The output port a sink module's input is routed through, or undefined when the
 * input has no device-channel picker. Output passes `audio` to `audio`; Multi Out
 * passes `inN` to `outN`.
 */
export function routePortFor(type: string, input: string): string | undefined {
  if (type === 'essentials.output') return input === 'audio' ? 'audio' : undefined;
  if (type === 'essentials.multi_output') return MULTI_OUT_INPUT.test(input) ? `out${input.slice(2)}` : undefined;
  return undefined;
}
/** Routes a newly added module gets: Output on buses 0 and 1, Multi Out's Ch 1 / Ch 2 on 0 / 1. */
export function defaultRoutes(type: string, module: number): OutputRoute[] {
  if (type === 'essentials.output') return outputRoutes(module);
  if (type === 'essentials.multi_output') return [0, 1].map(bus_channel => ({ module, port: `out${bus_channel + 1}`, bus_channel }));
  return [];
}

export type PatchEvent =
  | { t: 'reset' }
  | { t: 'module-added'; id: number }
  | { t: 'module-removed'; id: number }
  | { t: 'connection-added'; c: Connection }
  | { t: 'connection-removed'; c: Connection }
  | { t: 'param'; id: number; paramId: string; value: number }
  | { t: 'config'; id: number }
  | { t: 'mod-amount'; c: Connection; amount: number }
  | { t: 'mapping-view'; c: Connection }
  | { t: 'position'; id: number }
  | { t: 'label'; id: number }
  | { t: 'ui'; id: number }
  | { t: 'routes'; id: number }
  | { t: 'view' };

type Listener = (e: PatchEvent) => void;

/**
 * The patch document. Pure state — no DOM, no engine. Everything the user
 * edits lives here, and this is what gets written to disk.
 *
 * Unknown fields survive load -> save: each module and connection keeps the
 * object it was parsed from, and unrecognised top-level and `ui` keys are
 * held in `extras`.
 */
export class PatchDoc {
  modules = new Map<number, PatchModule>();
  connections: Connection[] = [];
  ui: PatchUi = { positions: {}, view: { x: 0, y: 0, zoom: 1 }, labels: {} };
  /** Unrecognised top-level keys, replayed on save. */
  private extras: Record<string, unknown> = { outputs: [] };
  private listeners = new Set<Listener>();
  private _dirty = false;
  private sourceHasUi = true;

  get dirty(): boolean { return this._dirty; }
  markClean(): void { this._dirty = false; }
  /** Restores the unsaved state of a document that was put back after a refused load. */
  markDirty(): void { this._dirty = true; }

  on(cb: Listener): () => void { this.listeners.add(cb); return () => this.listeners.delete(cb); }
  private emit(e: PatchEvent): void {
    if (e.t !== 'view') this._dirty = true;
    for (const l of [...this.listeners]) l(e);
  }

  /** TR3: the patch's one transport (0008 decision 1). Marks the document dirty; not an edit, so no undo entry. */
  setTransportSetting(t: { bpm: number; playing: boolean }): void {
    const settings = (this.extras.settings && typeof this.extras.settings === 'object' ? this.extras.settings : {}) as Record<string, unknown>;
    this.extras.settings = { ...settings, transport: { bpm: t.bpm, playing: t.playing } };
    this._dirty = true;
    this.emit({ t: 'view' });
  }

  // ---- lifecycle --------------------------------------------------------

  static from(patch: PatchV2): PatchDoc {
    const d = new PatchDoc();
    d.replace(patch);
    d._dirty = false;
    return d;
  }

  replace(patch: PatchV2): void {
    // Validate the ingress envelope before clearing the current editable document.
    // Legacy Python/visual formats are inspection-only, never native migrations.
    if (!patch || patch.format !== 'wirescape.native.patch' ||
        !Number.isInteger(patch.version) || ![1, 2].includes(patch.version)) {
      throw new Error('Unsupported patch format or version; the current patch was kept.');
    }
    if ((patch.modules !== undefined && !Array.isArray(patch.modules)) ||
        (patch.connections !== undefined && !Array.isArray(patch.connections))) {
      throw new Error('Invalid patch containers; the current patch was kept.');
    }
    const object = (value: unknown): boolean => !!value && typeof value === 'object' && !Array.isArray(value);
    if (patch.ui !== undefined && (!object(patch.ui) ||
        ['positions', 'view', 'labels', 'cableColors'].some(key => patch.ui?.[key] !== undefined && !object(patch.ui[key])))) {
      throw new Error('Invalid patch UI containers; the current patch was kept.');
    }
    const v1 = (patch as { version: number }).version === 1;
    if (v1 && (!Array.isArray(patch.modules) || !Array.isArray(patch.connections))) {
      throw new Error('Invalid v1 patch containers; the current patch was kept.');
    }
    const ids = new Set<number>();
    for (const m of patch.modules ?? []) {
      if (!m || !Number.isSafeInteger(m.id) || m.id <= 0 || ids.has(m.id) ||
          typeof (v1 ? m.type : m.module) !== 'string' ||
          (v1 && m.values != null && typeof m.values !== 'object')) {
        throw new Error('Invalid or duplicate patch module; the current patch was kept.');
      }
      ids.add(m.id);
    }
    for (const c of patch.connections ?? []) {
      const readable = v1 ? c && ['audio', 'control', 'signal', 'modulation', 'event'].includes(c.kind) &&
        Number.isSafeInteger(c.fromNode) && Number(c.fromNode) > 0 && typeof c.fromPort === 'string' &&
        Number.isSafeInteger(c.toNode) && Number(c.toNode) > 0 && typeof c.toPort === 'string' : isConnection(c);
      if (!readable) throw new Error('Invalid patch connection; the current patch was kept.');
    }
    // Mirror the native document's v1 migration, preserving the original envelope.
    if ((patch as { version: number }).version === 1) patch = migrateV1(patch);
    patch = structuredClone(patch);
    const { format: _f, version: _v, modules, connections, ui, ...rest } = patch as PatchV2 & Record<string, unknown>;
    this.extras = rest;
    this.modules.clear();
    for (const m of modules ?? []) {
      this.modules.set(m.id, m);
    }
    this.connections = (connections ?? []).map(c => ({ ...c }));
    this.sourceHasUi = 'ui' in patch;
    this.ui = ui ?? {};
    this.emit({ t: 'reset' });
  }

  /** The document's own arrays in patch shape, uncloned: for reading names and cables while painting. */
  view(): PatchV2 {
    return { format: 'wirescape.native.patch', version: 2, modules: [...this.modules.values()],
      connections: this.connections, ui: this.ui };
  }

  toJSON(): PatchV2 {
    // Defaults belong to the engine execution copy (protocol §5). A read/save
    // must not author settings, routes, descriptor versions or UI metadata.
    return structuredClone({
      format: 'wirescape.native.patch',
      version: 2,
      ...this.extras,
      modules: [...this.modules.values()],
      connections: this.connections,
      ...(this.sourceHasUi || Object.keys(this.ui).length ? { ui: this.ui } : {}),
    }) as PatchV2;
  }

  // ---- modules ----------------------------------------------------------

  nextId(): number {
    let n = 1;
    for (const id of this.modules.keys()) if (id >= n) n = id + 1;
    return n;
  }

  addModule(type: string, params: Record<string, number>, x: number, y: number, id = this.nextId(), config?: unknown): number {
    const version = descriptors.get(type)?.version;
    this.modules.set(id, { id, module: type, ...(version !== undefined ? { version } : {}), parameters: { ...params },
      ...(config !== undefined ? { config: structuredClone(config) as PatchModule['config'] } : {}) });
    const added = defaultRoutes(type, id);
    if (Array.isArray(this.extras.outputs)) this.extras.outputs.push(...added);
    // Without an `outputs` array only the lowest Output plays (protocol §5); Multi Out authors the array.
    else if (added.length && type !== 'essentials.output') this.extras.outputs = [...this.routes(), ...added];
    (this.ui.positions ??= {})[String(id)] = [Math.round(x), Math.round(y)];
    this.emit({ t: 'module-added', id });
    return id;
  }

  removeModule(id: number): void {
    if (!this.modules.has(id)) return;
    for (const c of this.connections.filter(c => c.from.module === id || c.to.module === id)) {
      this.disconnect(c);
    }
    this.modules.delete(id);
    if (Array.isArray(this.extras.outputs)) this.extras.outputs = this.extras.outputs.filter(o => o.module !== id);
    if (this.ui.positions) delete this.ui.positions[String(id)];
    if (this.ui.labels) delete this.ui.labels[String(id)];
    if (Array.isArray(this.ui.mappingNodes)) this.ui.mappingNodes = this.ui.mappingNodes.filter(n => n !== id);
    const g = this.ui.groove;
    if (g && typeof g === 'object') delete g[String(id)];
    this.emit({ t: 'module-removed', id });
  }

  /** Studio-only `ui.mappingNodes` (0024 3.5): modules the canvas does not draw. Read-only here.
   * Macros are always drawn, also when an older "Add Macro page" listed them: a hidden page left only
   * the first Macros on screen after a reload, with no way to use the second. */
  mappingNodes(): number[] {
    return Array.isArray(this.ui.mappingNodes) ? this.ui.mappingNodes.filter((n): n is number =>
      typeof n === 'number' && this.modules.get(n)?.module !== 'essentials.macro') : [];
  }

  position(id: number): [number, number] { return this.ui.positions?.[String(id)] ?? [0, 0]; }
  setPosition(id: number, x: number, y: number): void {
    (this.ui.positions ??= {})[String(id)] = [Math.round(x), Math.round(y)];
    this.emit({ t: 'position', id });
  }

  cableColor(key: string): string | undefined { return this.ui.cableColors?.[key]; }
  setCableColor(key: string, name: string | null): void {
    const map = { ...(this.ui.cableColors ?? {}) };
    if (name) map[key] = name; else delete map[key];
    this.ui.cableColors = map;
  }

  /** Is this modulation drawn as a label on its knob or as a cable? Cables into ordinary inputs are always cables. */
  mappingView(c: Connection): MappingView {
    if (c.kind !== 'modulation') return 'cable';
    const saved = (this.ui.mappingView as Record<string, unknown> | undefined)?.[connKey(c)];
    return saved === 'label' || saved === 'cable' ? saved : defaultMappingView(this.modules.get(c.from.module)?.module);
  }
  /** Saved in `ui.mappingView` only where it differs from the default; null goes back to the default. */
  setMappingView(c: Connection, view: MappingView | null): void {
    const fallback = defaultMappingView(this.modules.get(c.from.module)?.module), key = connKey(c);
    const map = { ...(this.ui.mappingView as Record<string, unknown> | undefined) };
    const next = view === null || view === fallback ? undefined : view;
    if (map[key] === next) return;
    if (next) map[key] = next; else delete map[key];
    if (Object.keys(map).length) this.ui.mappingView = map; else delete this.ui.mappingView;
    this.emit({ t: 'mapping-view', c });
  }

  /** The Groove scale helper saved for `id`, if it is well formed. */
  grooveScale(id: number): { root: number; scale: string } | undefined {
    const g = this.ui.groove, v = g && typeof g === 'object' ? g[String(id)] : undefined;
    if (!v || typeof v !== 'object' || !Number.isInteger(v.root) || v.root < 0 || v.root > 11
      || typeof v.scale !== 'string') return undefined;
    return { root: v.root, scale: v.scale };
  }
  /** Save the scale helper in `ui.groove`, keeping other keys there; never touches module config. */
  setGrooveScale(id: number, root: number, scale: string): void {
    const g = this.ui.groove && typeof this.ui.groove === 'object' ? this.ui.groove : (this.ui.groove = {});
    const prev = g[String(id)];
    g[String(id)] = { ...(prev && typeof prev === 'object' ? prev : {}), root, scale };
    this.emit({ t: 'ui', id });
  }

  label(id: number): string | undefined { return this.ui.labels?.[String(id)]; }
  setLabel(id: number, text: string): void {
    const t = text.trim();
    if (t) (this.ui.labels ??= {})[String(id)] = t;
    else if (this.ui.labels) delete this.ui.labels[String(id)];
    this.emit({ t: 'label', id });
  }

  setView(x: number, y: number, zoom: number): void {
    this.ui.view = { ...this.ui.view, x, y, zoom };
    this.emit({ t: 'view' });
  }

  // ---- device-channel routes (patch `outputs`) ---------------------------

  /**
   * Every route in the patch. A patch without an `outputs` array plays through the
   * engine's default (protocol §5: the lowest-numbered Output's `audio` on buses 0
   * and 1), so that default is what this returns, and what the first edit authors.
   */
  routes(): readonly OutputRoute[] {
    if (Array.isArray(this.extras.outputs)) return this.extras.outputs as OutputRoute[];
    const first = [...this.modules.values()].filter(m => m.module === 'essentials.output').sort((a, b) => a.id - b.id)[0];
    return first ? outputRoutes(first.id) : [];
  }

  /** How many routes the patch would keep if each listed port were routed to its new buses. */
  routeCountAfter(module: number, changes: readonly { port: string; buses: readonly number[] }[]): number {
    const ports = new Set(changes.map(c => c.port));
    return this.routes().filter(r => !(r.module === module && ports.has(r.port))).length
      + changes.reduce((n, c) => n + new Set(c.buses).size, 0);
  }

  /** Buses one module port is routed to, ascending. */
  busesFor(module: number, port: string): number[] {
    return this.routes().filter(r => r.module === module && r.port === port).map(r => r.bus_channel).sort((a, b) => a - b);
  }

  /** The lowest bus no route in the patch uses, or undefined when all 16 are taken. */
  freeBus(): number | undefined {
    const used = new Set(this.routes().map(r => r.bus_channel));
    for (let b = 0; b < BUS_COUNT; ++b) if (!used.has(b)) return b;
    return undefined;
  }

  /**
   * Route one module port to exactly `buses` (none removes its routes). Other routes keep
   * their order and fields; the port's new entries take the place of its first old one.
   */
  setRoute(module: number, port: string, buses: readonly number[]): void {
    if (!this.modules.has(module)) return;
    const wanted = [...new Set(buses)].filter(b => Number.isInteger(b) && b >= 0 && b < BUS_COUNT).sort((a, b) => a - b);
    const list = [...this.routes()];
    const mine = (r: OutputRoute) => r.module === module && r.port === port;
    const at = list.findIndex(mine);
    const kept = list.filter(r => !mine(r));
    const fresh = wanted.map(bus_channel => ({ module, port, bus_channel }));
    kept.splice(at < 0 ? kept.length : list.slice(0, at).filter(r => !mine(r)).length, 0, ...fresh);
    this.extras.outputs = kept;
    this.emit({ t: 'routes', id: module });
  }

  /** How many ports a collapsed rail shows (`ui.portsShown`), as a document edit. */
  setPortsShown(module: number, dir: 'input' | 'output', count: number): void {
    const all = { ...((this.ui.portsShown ?? {}) as Record<string, Record<string, number>>) };
    all[String(module)] = { ...(all[String(module)] ?? {}), [dir]: count };
    this.ui.portsShown = all;
    this.emit({ t: 'ui', id: module });
  }

  // ---- parameters -------------------------------------------------------

  param(id: number, paramId: string): number | undefined {
    return this.modules.get(id)?.parameters?.[paramId];
  }

  setParam(id: number, paramId: string, value: number): void {
    const m = this.modules.get(id);
    if (!m) return;
    (m.parameters ??= {})[paramId] = value;
    this.emit({ t: 'param', id, paramId, value });
  }

  /** Preserve unrelated native module config keys when selecting MIDI input. */
  setModuleEndpoint(id: number, endpoint: string, systemName?: string): void {
    const m = this.modules.get(id);
    if (!m || m.module !== 'midi.in') return;
    const current = m.config;
    const config = current && typeof current === 'object' && !Array.isArray(current)
      ? current as Record<string, unknown> : {};
    const { system_name: _drop, ...rest } = config;
    m.config = systemName === undefined ? { ...rest, endpoint }
      : { ...rest, endpoint, system_name: systemName };
    this.emit({ t: 'config', id });
  }

  /** Replace one module's authored config (Groove editor); unknown keys are the caller's to keep. */
  setModuleConfig(id: number, config: unknown): void {
    const m = this.modules.get(id);
    if (!m) return;
    if (config === undefined) delete m.config; else m.config = structuredClone(config);
    this.emit({ t: 'config', id });
  }

  /** Eight effective rows; legacy short configurations project without authoring a migration. */
  ccRows(id: number): Record<string, unknown>[] {
    const m = this.modules.get(id);
    return m?.module === 'midi.cc_to_cv' ? ccEffectiveRows(m) : [];
  }

  /** Atomically author the config/data pair for a live I/O edit. */
  setIoFields(id: number, config: unknown, data: unknown): void {
    const m = this.modules.get(id);
    if (!m) return;
    if (config === undefined) delete m.config; else m.config = structuredClone(config);
    if (data === undefined) delete m.data; else m.data = structuredClone(data);
    this.emit({ t: 'config', id });
  }

  /** Author only a data-slot edit; a pending construction config is independent. */
  setModuleData(id: number, data: unknown): void {
    const m = this.modules.get(id);
    if (!m) return;
    if (data === undefined) delete m.data; else m.data = structuredClone(data);
    this.emit({ t: 'config', id });
  }

  /** Replace a module's whole `config` (absent when `undefined`); Learn's rows and their inverse. */
  setConfig(id: number, config: unknown): void {
    const m = this.modules.get(id);
    if (!m) return;
    if (config === undefined) delete m.config;
    else m.config = structuredClone(config) as typeof m.config;
    this.emit({ t: 'config', id });
  }

  // ---- connections ------------------------------------------------------

  has(c: Connection): boolean {
    const k = connKey(c);
    return this.connections.some(x => connKey(x) === k);
  }

  connect(c: Connection): void {
    if (this.has(c)) return;
    this.connections.push(c);
    this.emit({ t: 'connection-added', c });
  }

  disconnect(c: Connection): void {
    const k = connKey(c);
    const i = this.connections.findIndex(x => connKey(x) === k);
    if (i < 0) return;
    const [gone] = this.connections.splice(i, 1);
    this.emit({ t: 'connection-removed', c: gone! });
  }

  setModAmount(c: Connection, amount: number): void {
    const k = connKey(c);
    const found = this.connections.find(x => connKey(x) === k);
    if (!found) return;
    found.amount = Math.max(-1, Math.min(1, amount));
    this.emit({ t: 'mod-amount', c: found, amount: found.amount });
  }

  /** Signal/event cables arriving at a given input port. */
  cablesInto(module: number, port: string): Connection[] {
    return this.connections.filter(c => c.kind !== 'modulation' && c.to.module === module && c.to.port === port);
  }

  /** Modulation cables arriving at a given parameter. */
  modsInto(module: number, paramId: string): Connection[] {
    return this.connections.filter(c => c.kind === 'modulation' && c.to.module === module && c.to.port === paramId);
  }

  cablesFrom(module: number, port: string): Connection[] {
    return this.connections.filter(c => c.from.module === module && c.from.port === port);
  }

  /** Cables that loop back upstream, which get a feedback marker. */
  feedbackKeys(): Set<string> {
    const adj = new Map<number, Set<number>>();
    for (const c of this.connections) {
      if (!adj.has(c.from.module)) adj.set(c.from.module, new Set());
      adj.get(c.from.module)!.add(c.to.module);
    }
    const marks = new Set<string>();
    for (const c of this.connections) {
      if (c.from.module === c.to.module) { marks.add(connKey(c)); continue; }
      // A cable is "feedback" when its target can already reach its source.
      if (reaches(adj, c.to.module, c.from.module, new Set())) marks.add(connKey(c));
    }
    return marks;
  }
}

function reaches(adj: Map<number, Set<number>>, from: number, target: number, seen: Set<number>): boolean {
  if (from === target) return true;
  if (seen.has(from)) return false;
  seen.add(from);
  for (const n of adj.get(from) ?? []) if (reaches(adj, n, target, seen)) return true;
  return false;
}

function isConnection(c: unknown): c is Connection {
  const x = c as Connection;
  return !!x && typeof x === 'object'
    && (x.kind === 'signal' || x.kind === 'modulation' || x.kind === 'event')
    && isEndpoint(x.from) && isEndpoint(x.to);
}
function isEndpoint(e: unknown): e is Endpoint {
  const x = e as Endpoint;
  return !!x && typeof x === 'object' && Number.isSafeInteger(x.module) && x.module > 0 && typeof x.port === 'string';
}
export const EMPTY = EMPTY_PATCH;

function migrateV1(source: PatchV2): PatchV2 {
  const original = structuredClone(source);
  const modules = source.modules.map(m => {
    const type = String(m.type);
    const descriptor = descriptors.get(type);
    const mapping = (descriptor?.legacy_parameters ?? {}) as Record<string, number>;
    const values = (m.values ?? {}) as Record<string, number>;
    const parameters = Object.fromEntries(Object.entries(mapping)
      .filter(([, legacy]) => String(legacy) in values).map(([id, legacy]) => [id, values[String(legacy)]]));
    // Preserve colliding v1 fields in the same envelope as native patch_document.
    const { type: _t, values: _v, state: _s, inactive: _i, channel_seed: _c, ...rest } = m;
    return { ...rest, module: type, ...(descriptor ? { version: descriptor.version } : {}),
      config: {}, parameters, preserved: structuredClone(m), ...(!descriptor ? { inactive: true } : {}) };
  });
  const connections = source.connections.map(c => {
    const { fromNode, fromPort, toNode, toPort, ...rest } = c;
    const kind = (c.kind as string) === 'audio' || (c.kind as string) === 'control' ? 'signal' : c.kind;
    if (kind === 'signal' && kind !== c.kind) {
      delete rest.amount; delete rest.feedback; delete rest.stereo_pair;
    }
    return { ...rest, kind, from: { module: Number(fromNode), port: String(fromPort) },
      to: { module: Number(toNode), port: String(toPort) } };
  });
  return { ...source, version: 2, modules, connections, preserved: original,
    // The native migration selects output port zero (audio for the existing examples).
    outputs: modules.filter(m => m.id === source.outputNode).flatMap(m => outputRoutes(m.id)),
    host_mappings: [], devices: [] };
}
