// SPDX-License-Identifier: GPL-3.0-only
// SC6 part 1 (0025 §4.3, §4.4): pure script-to-OSC-In row sync. No DOM, no I/O.
import type { OscRow } from './OscEditor';

export interface ScriptOscIn { port: number; rows: OscRow[] }
export interface PrintConfig { format: 'wirescape.script'; version: 1; oscIn: ScriptOscIn[] }
export type ParseResult = { ok: true; value: PrintConfig } | { ok: false; errors: string[] };

const isObject = (v: unknown): v is Record<string, unknown> =>
  v !== null && typeof v === 'object' && !Array.isArray(v);
const numberKeys = ['argument', 'input_min', 'input_max', 'output_min', 'output_max',
  'smoothing_ms', 'timeout_ms'] as const;
const kinds = ['cv', 'gate', 'trigger'];
const stales = ['hold', 'zero'];

function parseRow(raw: unknown, where: string, errors: string[]): OscRow | null {
  if (!isObject(raw)) { errors.push(`${where}: must be an object`); return null; }
  const before = errors.length;
  if (typeof raw.label !== 'string' || raw.label === '') errors.push(`${where}.label: must be a non-empty string`);
  if (typeof raw.pattern !== 'string') errors.push(`${where}.pattern: must be a string`);
  if (typeof raw.kind !== 'string' || !kinds.includes(raw.kind)) errors.push(`${where}.kind: must be cv, gate or trigger`);
  if (typeof raw.stale !== 'string' || !stales.includes(raw.stale)) errors.push(`${where}.stale: must be hold or zero`);
  for (const key of numberKeys) {
    if (typeof raw[key] !== 'number' || !Number.isFinite(raw[key])) errors.push(`${where}.${key}: must be a number`);
  }
  if (errors.length > before) return null;
  const row: OscRow = {
    pattern: raw.pattern as string, argument: raw.argument as number, kind: raw.kind as OscRow['kind'],
    input_min: raw.input_min as number, input_max: raw.input_max as number,
    output_min: raw.output_min as number, output_max: raw.output_max as number,
    smoothing_ms: raw.smoothing_ms as number, timeout_ms: raw.timeout_ms as number,
    stale: raw.stale as OscRow['stale'], label: raw.label as string,
  };
  return row;
}

/** Validate a `--print-config` document. Unknown keys are ignored. */
export function parsePrintConfig(text: string): ParseResult {
  let doc: unknown;
  try { doc = JSON.parse(text); } catch (e) {
    return { ok: false, errors: [`not valid JSON: ${(e as Error).message}`] };
  }
  if (!isObject(doc)) return { ok: false, errors: ['document must be a JSON object'] };
  const errors: string[] = [];
  if (doc.format !== 'wirescape.script') errors.push('format: must be "wirescape.script"');
  if (doc.version !== 1) errors.push('version: must be 1');
  const oscIn: ScriptOscIn[] = [];
  if (!Array.isArray(doc.oscIn)) errors.push('oscIn: must be an array');
  else doc.oscIn.forEach((part, i) => {
    const where = `oscIn[${i}]`;
    if (!isObject(part)) { errors.push(`${where}: must be an object`); return; }
    if (typeof part.port !== 'number' || !Number.isFinite(part.port)) errors.push(`${where}.port: must be a number`);
    if (!Array.isArray(part.rows)) { errors.push(`${where}.rows: must be an array`); return; }
    const rows: OscRow[] = [];
    part.rows.forEach((r, j) => { const row = parseRow(r, `${where}.rows[${j}]`, errors); if (row) rows.push(row); });
    oscIn.push({ port: part.port as number, rows });
  });
  return errors.length ? { ok: false, errors } : { ok: true, value: { format: 'wirescape.script', version: 1, oscIn } };
}

/** An unlabelled row that still holds the generic default for its slot (0025 §4.2, A184). */
const isUntouchedDefault = (row: OscRow, index: number): boolean => {
  if (index < 0 || index > 7) return false;
  // Mirrors genericOscDefaults() in OscEditor.ts (kept here so this module stays pure and loads under Node).
  const def: Record<string, unknown> = { pattern: `/ws/knob/${index + 1}`, argument: 0, kind: 'cv',
    input_min: 0, input_max: 1, output_min: 0, output_max: 1, smoothing_ms: 5, timeout_ms: 0, stale: 'hold' };
  const got = row as unknown as Record<string, unknown>;
  const keys = Object.keys(got).filter(k => k !== 'label' && k !== 'enabled' && got[k] !== undefined);
  return keys.length === Object.keys(def).length && keys.every(k => got[k] === def[k]);
};

/** `cabled` holds 0-based row indexes whose output has a cable; those rows are never taken as untouched defaults. */
const isFree = (row: OscRow, index: number, cabled: ReadonlySet<number>): boolean =>
  !row.label && (row.enabled === false || row.pattern === '' || (!cabled.has(index) && isUntouchedDefault(row, index)));

/** Apply declared rows to one linked OSC In module's rows (0025 §4.4). Never shifts or deletes rows. */
export function syncRows(current: OscRow[], declared: OscRow[], cabled: ReadonlySet<number> = new Set()): { rows: OscRow[]; overflow: string[] } {
  const rows: OscRow[] = current.map(r => ({ ...r }));
  const overflow: string[] = [];
  const claimed = new Set<number>();
  const pending: OscRow[] = [];
  const apply = (index: number, d: OscRow): void => {
    const next: OscRow = { ...d, label: d.label };
    delete next.enabled; // a declared output is live
    rows[index] = next;
    claimed.add(index);
  };
  for (const d of declared) {
    const index = d.label ? rows.findIndex((r, i) => !claimed.has(i) && r.label === d.label) : -1;
    if (index >= 0) apply(index, d); else pending.push(d);
  }
  for (const d of pending) {
    const index = rows.findIndex((r, i) => !claimed.has(i) && isFree(r, i, cabled));
    if (index >= 0) apply(index, d); else overflow.push(d.label ?? d.pattern);
  }
  rows.forEach((r, i) => { if (!claimed.has(i) && r.label) r.enabled = false; });
  return { rows, overflow };
}
