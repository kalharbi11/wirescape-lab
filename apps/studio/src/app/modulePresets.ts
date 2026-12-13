// SPDX-License-Identifier: GPL-3.0-only
import type { ModuleDescriptor } from '../modules/types';

export interface ModulePreset { name: string; params: Readonly<Record<string, number>> }
/** Presets keyed by module ID, loaded from modules/<folder>/presets.json (A154). Names stay UI-only. */
const store: Record<string, readonly ModulePreset[]> = {};
export const MODULE_PRESETS: Readonly<Record<string, readonly ModulePreset[]>> = store;

/** Reads one generated presets document; the optional description and tags are ignored. */
export function parsePresets(doc: unknown): ModulePreset[] {
  const d = doc as { format?: unknown; presets?: unknown } | null;
  if (!d || d.format !== 1 || !Array.isArray(d.presets)) throw new Error('Unsupported presets file');
  return d.presets.map((p: { name?: unknown; params?: unknown }) => {
    if (typeof p?.name !== 'string' || !p.params || typeof p.params !== 'object') throw new Error('Invalid preset entry');
    return { name: p.name, params: { ...(p.params as Record<string, number>) } };
  });
}

/** Loads public/presets/index.json and each listed file. A missing file means no presets. */
export async function loadModulePresets(base = 'presets'): Promise<void> {
  try {
    const res = await fetch(`${base}/index.json`);
    if (!res.ok) return;
    const list = (await res.json()) as string[];
    await Promise.all(list.map(async id => {
      try {
        const r = await fetch(`${base}/${id}.json`);
        if (r.ok) store[id] = parsePresets(await r.json());
      } catch { /* one bad file must not hide the others */ }
    }));
  } catch { /* no presets at all is fine */ }
}

/** Expands a preset to ALL known descriptor params; unknown patch keys are untouched. */
export function resolvePreset(d: ModuleDescriptor, p: ModulePreset): Record<string, number> {
  const ids = new Set(d.parameters.map(x => x.id));
  for (const id of Object.keys(p.params)) if (!ids.has(id))
    throw new Error('Unknown preset parameter: ' + d.id + ':' + id);
  const values: Record<string, number> = {};
  for (const x of d.parameters) {
    const v = p.params[x.id] ?? x.default;
    if (!Number.isFinite(v) || v < x.minimum || v > x.maximum ||
        (x.step > 0 && Math.abs(v / x.step - Math.round(v / x.step)) > 1e-8))
      throw new Error('Invalid preset value: ' + d.id + ':' + x.id);
    values[x.id] = v;
  }
  return values;
}

/**
 * User presets: saved from a module card, kept per user in localStorage (the same place as Studio's prefs and
 * autosave), keyed by module ID. They list after the shipped ones; a shipped name cannot be reused.
 */
export const USER_PRESETS_KEY = 'wirescape.modulePresets.v1';
type PresetStorage = Pick<Storage, 'getItem' | 'setItem'>;
let userStorage: PresetStorage | null | undefined;
let userCache: Record<string, ModulePreset[]> | null = null;
/** The stored text the cache was built from, so another tab's (or a test's) change is noticed. */
let userRaw: string | null = null;

function storage(): PresetStorage | null {
  if (userStorage !== undefined) return userStorage;
  try { return globalThis.localStorage ?? null; } catch { return null; }
}

/** Tests: use this storage (null = none) and drop the cache; undefined goes back to localStorage. */
export function setUserPresetStorage(s: PresetStorage | null | undefined): void {
  userStorage = s;
  userCache = null;
}

function readUser(): Record<string, ModulePreset[]> {
  let raw: string | null = null;
  try { raw = storage()?.getItem(USER_PRESETS_KEY) ?? null; } catch { /* unreadable storage means no user presets */ }
  if (userCache && raw === userRaw) return userCache;
  userRaw = raw;
  const out: Record<string, ModulePreset[]> = {};
  try {
    const doc = raw ? JSON.parse(raw) as { format?: unknown; modules?: unknown } : null;
    if (doc && doc.format === 1 && doc.modules && typeof doc.modules === 'object')
      for (const [id, list] of Object.entries(doc.modules as Record<string, unknown>)) {
        try { out[id] = parsePresets({ format: 1, presets: list }); } catch { /* skip one bad module entry */ }
      }
  } catch { /* unreadable storage means no user presets */ }
  return (userCache = out);
}

function writeUser(next: Record<string, ModulePreset[]>): void {
  const s = storage();
  if (!s) throw new Error('Could not save presets: storage is unavailable.');
  const modules: Record<string, ModulePreset[]> = {};
  for (const [id, list] of Object.entries(next)) if (list.length) modules[id] = list;
  try { s.setItem(USER_PRESETS_KEY, JSON.stringify({ format: 1, modules })); }
  catch { throw new Error('Could not save presets: storage is full or blocked.'); }
  userCache = next;
  userRaw = s.getItem(USER_PRESETS_KEY);
  for (const cb of [...changeListeners]) cb();
}

const changeListeners = new Set<() => void>();
/** Called after any user-preset write (save, delete, import), so every open card can refresh its menu. */
export function onUserPresetsChanged(cb: () => void): () => void {
  changeListeners.add(cb);
  return () => changeListeners.delete(cb);
}

export function userPresets(moduleId: string): readonly ModulePreset[] { return readUser()[moduleId] ?? []; }

/** Shipped presets first, then the user's own. */
export function presetsFor(moduleId: string): readonly ModulePreset[] {
  return [...(MODULE_PRESETS[moduleId] ?? []), ...userPresets(moduleId)];
}

export function isUserPreset(moduleId: string, name: string): boolean {
  return userPresets(moduleId).some(p => p.name === name);
}

/** Saves every descriptor parameter's current value under `name` (same name replaces). Throws a user-facing message. */
export function saveUserPreset(d: ModuleDescriptor, name: string,
  params: Readonly<Record<string, number>>): ModulePreset {
  const n = name.trim();
  if (!n) throw new Error('A preset needs a name.');
  if ((MODULE_PRESETS[d.id] ?? []).some(p => p.name === n))
    throw new Error(`"${n}" is a built-in preset name. Choose another.`);
  const own: Record<string, number> = {};
  for (const x of d.parameters) if (params[x.id] !== undefined) own[x.id] = params[x.id]!;
  const preset: ModulePreset = { name: n, params: resolvePreset(d, { name: n, params: own }) };
  const current = readUser();
  const list = (current[d.id] ?? []).filter(p => p.name !== n);
  const existing = (current[d.id] ?? []).findIndex(p => p.name === n);
  if (existing >= 0) list.splice(existing, 0, preset); else list.push(preset);
  writeUser({ ...current, [d.id]: list });
  return preset;
}

/** Deletes one user preset; returns false when there was none by that name. */
export function deleteUserPreset(moduleId: string, name: string): boolean {
  const current = readUser();
  const list = current[moduleId] ?? [];
  if (!list.some(p => p.name === name)) return false;
  writeUser({ ...current, [moduleId]: list.filter(p => p.name !== name) });
  return true;
}

/** A label is inferred from current saved parameter values, never serialized. */
export function matchingPreset(d: ModuleDescriptor, params: Readonly<Record<string, number>>,
  presets: readonly ModulePreset[] = presetsFor(d.id)): string | null {
  for (const p of presets) {
    const resolved = resolvePreset(d, p);
    if (d.parameters.every(x => (params[x.id] ?? x.default) === resolved[x.id])) return p.name;
  }
  return null;
}

/**
 * Preset files (workshop preset-files). One small versioned JSON document that carries user presets for any
 * number of modules. Each module's list is exactly the lab's `presets.json` `presets` array (`{name, params}`),
 * so a module's list can be pasted into that module's `presets.json` to ship it as a built-in.
 * The same `modules` object rides inside a patch as `ui.modulePresets`.
 */
export const PRESET_FILE_FORMAT = 'wirescape.module-presets';
export interface PresetFile { format: typeof PRESET_FILE_FORMAT; version: 1; modules: Record<string, ModulePreset[]> }

/** The user's presets for these module IDs (modules without any are left out). */
export function userPresetsForModules(ids: Iterable<string>): Record<string, ModulePreset[]> {
  const out: Record<string, ModulePreset[]> = {};
  for (const id of new Set(ids)) {
    const list = userPresets(id);
    if (list.length) out[id] = list.map(p => ({ name: p.name, params: { ...p.params } }));
  }
  return out;
}

/** A preset file for one module, or for every module that has user presets; null when there is nothing to export. */
export function buildPresetFile(moduleId?: string): PresetFile | null {
  const modules = userPresetsForModules(moduleId ? [moduleId] : Object.keys(readUser()));
  return Object.keys(modules).length ? { format: PRESET_FILE_FORMAT, version: 1, modules } : null;
}

/** Reads the text of a preset file; throws a user-facing message when it is not one. */
export function parsePresetFile(text: string): Record<string, unknown> {
  let doc: { format?: unknown; version?: unknown; modules?: unknown };
  try { doc = JSON.parse(text); } catch { throw new Error('That file is not JSON.'); }
  if (!doc || doc.format !== PRESET_FILE_FORMAT) throw new Error('That file is not a Wirescape preset file.');
  if (doc.version !== 1) throw new Error('That preset file is from a newer version.');
  if (!doc.modules || typeof doc.modules !== 'object' || Array.isArray(doc.modules))
    throw new Error('That preset file has no modules.');
  return doc.modules as Record<string, unknown>;
}

export interface MergeReport {
  /** Presets stored (including renamed ones). */
  added: number;
  /** Presets whose name clashed with different values and were stored under a new name. */
  renamed: { module: string; from: string; to: string }[];
  /** Presets already present with the same name and values. */
  unchanged: number;
  /** Entries dropped: unknown module, or values the module does not accept. */
  skipped: number;
}

function freeName(taken: ReadonlySet<string>, base: string): string {
  for (let n = 2; ; n++) {
    const candidate = `${base.slice(0, 56)} (${n})`;
    if (!taken.has(candidate)) return candidate;
  }
}

/**
 * Adds imported presets to the user's own without losing anything: an identical preset is skipped, and a
 * name that is taken (by a built-in or by one of the user's, with different values) is stored as "Name (2)".
 * Values are checked against the module's descriptor; modules this Studio does not have are skipped.
 */
export function mergeUserPresets(modules: Record<string, unknown>,
  lookup: (moduleId: string) => ModuleDescriptor | undefined): MergeReport {
  const report: MergeReport = { added: 0, renamed: [], unchanged: 0, skipped: 0 };
  const next: Record<string, ModulePreset[]> = { ...readUser() };
  let changed = false;
  for (const [id, raw] of Object.entries(modules)) {
    const list = Array.isArray(raw) ? raw : [];
    const d = lookup(id);
    if (!d) { report.skipped += list.length || 1; continue; }
    const mine = [...(next[id] ?? [])];
    for (const entry of list) {
      let preset: ModulePreset;
      try {
        const [parsed] = parsePresets({ format: 1, presets: [entry] });
        const name = parsed!.name.trim();
        if (!name || name.length > 64) throw new Error('name');
        preset = { name, params: resolvePreset(d, parsed!) };
      } catch { report.skipped++; continue; }
      const shipped = MODULE_PRESETS[id] ?? [];
      const same = (q: ModulePreset) => d.parameters.every(x => (q.params[x.id] ?? x.default) === preset.params[x.id]);
      const clash = [...shipped, ...mine].find(q => q.name === preset.name);
      if (clash && same(clash)) { report.unchanged++; continue; }
      // An earlier import already stored this one under "Name (2)" and so on: not new.
      const copy = (q: ModulePreset) => q.name.startsWith(preset.name.slice(0, 56) + ' (') && /\(\d+\)$/.test(q.name);
      if (clash && mine.some(q => copy(q) && same(q))) { report.unchanged++; continue; }
      if (clash) {
        const to = freeName(new Set([...shipped, ...mine].map(q => q.name)), preset.name);
        report.renamed.push({ module: id, from: preset.name, to });
        preset = { ...preset, name: to };
      }
      mine.push(preset);
      report.added++;
      changed = true;
    }
    next[id] = mine;
  }
  if (changed) writeUser(next);
  return report;
}

/** One sentence for a toast. */
export function describeMerge(r: MergeReport): string {
  const parts = [`Imported ${r.added} preset${r.added === 1 ? '' : 's'}`];
  if (r.renamed.length)
    parts.push(`${r.renamed.length} renamed because the name was taken (${r.renamed.slice(0, 3)
      .map(x => `"${x.from}" is now "${x.to}"`).join(', ')}${r.renamed.length > 3 ? ', ...' : ''})`);
  if (r.unchanged) parts.push(`${r.unchanged} already here`);
  if (r.skipped) parts.push(`${r.skipped} skipped (unknown module or invalid values)`);
  return parts.join('; ') + '.';
}
