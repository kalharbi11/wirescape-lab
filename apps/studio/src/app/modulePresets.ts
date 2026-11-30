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

/** A label is inferred from current saved parameter values, never serialized. */
export function matchingPreset(d: ModuleDescriptor, params: Readonly<Record<string, number>>,
  presets: readonly ModulePreset[] = MODULE_PRESETS[d.id] ?? []): string | null {
  for (const p of presets) {
    const resolved = resolvePreset(d, p);
    if (d.parameters.every(x => (params[x.id] ?? x.default) === resolved[x.id])) return p.name;
  }
  return null;
}
