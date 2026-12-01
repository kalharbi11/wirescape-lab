// SPDX-License-Identifier: GPL-3.0-only
// SC6 part 2 (0025 §4.4): ask the desktop runner for a script's print-config and
// compute one linked OSC In module's rows. No DOM; the editor and App apply the result.
import type { OscRow } from './OscEditor';
import { parsePrintConfig, syncRows } from './scriptSync';

/** `ui.scriptLinks["<moduleId>"]`: Studio-only; the engine and the Player ignore it. */
export interface ScriptLink { script: string; part: number }

/** The desktop `window.wirescapeScripting` subset this feature uses (C-1b). */
export interface ScriptingApi {
  send(message: Record<string, unknown>): Promise<boolean>;
  onMessage(listener: (message: Record<string, unknown>) => void): () => void;
}
/** The desktop `window.wirescapeScriptFiles` subset this feature uses (SC5a). */
export interface ScriptFilesApi { list(): Promise<string[]> }

/** Carried across an editor re-render after a sync. */
export interface ScriptLinkNotice { message?: string; overflow?: string[]; syncNow?: boolean }

/** What App hands the OSC In editor for one module (A182 seam). */
export interface ScriptLinkContext {
  moduleId: number;
  link: ScriptLink | undefined;
  scripting: ScriptingApi | undefined;
  files: ScriptFilesApi | undefined;
  notice?: ScriptLinkNotice;
  /** 0-based rows of this module whose output has a cable (A184). */
  cabledRows?: ReadonlySet<number>;
  /** Write (link) or delete (null) the link and commit `rows` as one undo step; null rows leave rows alone. */
  apply(link: ScriptLink | null, rows: OscRow[] | null): Promise<boolean>;
  /** Re-render the editor from the patch, keeping a notice. */
  reopen(notice?: ScriptLinkNotice): void;
  /** Add one OSC In next to this module, linked to the same script with `part + 1`, and open it. */
  linkAnother(link: ScriptLink): Promise<boolean>;
}

export const PRINT_CONFIG_TIMEOUT_MS = 5000; // 0025 §4.3

const object = (v: unknown): Record<string, unknown> | undefined =>
  v !== null && typeof v === 'object' && !Array.isArray(v) ? v as Record<string, unknown> : undefined;

/** A well-formed link for `id`, or undefined. */
export function readScriptLink(links: unknown, id: number): ScriptLink | undefined {
  const link = object(object(links)?.[String(id)]);
  if (!link || typeof link.script !== 'string' || !link.script ||
      typeof link.part !== 'number' || !Number.isInteger(link.part) || link.part < 0) return undefined;
  return { script: link.script, part: link.part };
}

/**
 * `fileName` was saved (0025 §4.4): sync every target linked to it, one at a time, exactly as "Sync now"
 * does. Targets linked to other files are not touched, and no request is sent when none matches.
 * Nothing calls this yet: SC5a's save reports only its promise, and the SC5d editor calls it later.
 */
export async function onScriptSaved(fileName: string, scripting: ScriptingApi | undefined,
  targets: readonly ScriptSaveTarget[]): Promise<ScriptSaveOutcome[]> {
  const outcomes: ScriptSaveOutcome[] = [];
  if (!scripting) return outcomes;
  for (const target of targets) {
    if (target.link.script !== fileName) continue;
    const result = await syncFromScript(scripting, target.link, target.current, undefined, target.cabledRows);
    if (!result.ok) { outcomes.push({ moduleId: target.moduleId, ok: false, error: result.error }); continue; }
    if (await target.apply(target.link, result.rows)) outcomes.push({ moduleId: target.moduleId, ok: true, overflow: result.overflow });
    else outcomes.push({ moduleId: target.moduleId, ok: false, error: 'The engine refused the synced rows; the patch is unchanged.' });
  }
  return outcomes;
}

let nextRequest = 1;

export type SyncResult = { ok: true; rows: OscRow[]; overflow: string[] } | { ok: false; error: string };

/** One OSC In module with a link, as the App sees it when a script is saved. */
export interface ScriptSaveTarget {
  moduleId: number;
  link: ScriptLink;
  /** The module's rows now. */
  current: OscRow[];
  /** 0-based rows whose output has a cable (A184). */
  cabledRows?: ReadonlySet<number>;
  /** Commit the synced rows as one undo step, as the editor's "Sync now" does. */
  apply(link: ScriptLink, rows: OscRow[]): Promise<boolean>;
}
export type ScriptSaveOutcome =
  | { moduleId: number; ok: true; overflow: string[] }
  | { moduleId: number; ok: false; error: string };

/** Ask the runner for `file`'s print-config, then sync `current` against `oscIn[part]`. */
export async function syncFromScript(api: ScriptingApi, link: ScriptLink, current: OscRow[],
  timeoutMs = PRINT_CONFIG_TIMEOUT_MS, cabledRows?: ReadonlySet<number>): Promise<SyncResult> {
  const id = nextRequest++;
  let stop = () => {};
  let timer: ReturnType<typeof setTimeout> | undefined;
  try {
    const reply = await new Promise<Record<string, unknown>>((resolve, reject) => {
      stop = api.onMessage(m => { if (m.type === 'reply' && m.re === id) resolve(m); });
      timer = setTimeout(() => reject(new Error(`The script runner did not answer within ${timeoutMs / 1000} s.`)), timeoutMs);
      api.send({ type: 'printConfig', id, file: link.script }).then(sent => {
        if (!sent) reject(new Error('The script runner is not running.'));
      }, reject);
    });
    if (reply.ok !== true) {
      const err = object(reply.error);
      const message = typeof reply.message === 'string' ? reply.message
        : typeof err?.message === 'string' ? err.message : typeof reply.error === 'string' ? reply.error : 'unknown error';
      return { ok: false, error: `${link.script}: the runner refused print-config (${message}).` };
    }
    const text = typeof reply.result === 'string' ? reply.result : JSON.stringify(reply.result ?? null);
    const parsed = parsePrintConfig(text);
    if (!parsed.ok) return { ok: false, error: `${link.script}: ${parsed.errors[0]}${parsed.errors.length > 1 ? ` (+${parsed.errors.length - 1} more)` : ''}` };
    const part = parsed.value.oscIn[link.part];
    if (!part) return { ok: false, error: `${link.script} declares no OSC In part ${link.part + 1}.` };
    return { ok: true, ...syncRows(current, part.rows, cabledRows) };
  } catch (e) {
    return { ok: false, error: e instanceof Error ? e.message : 'Could not reach the script runner.' };
  } finally {
    stop();
    if (timer !== undefined) clearTimeout(timer);
  }
}
