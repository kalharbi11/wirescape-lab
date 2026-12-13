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
  if (userCache) return userCache;
  const out: Record<string, ModulePreset[]> = {};
  try {
    const raw = storage()?.getItem(USER_PRESETS_KEY);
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
