// SPDX-License-Identifier: GPL-3.0-only
// SC7 (0025 §4.3, §4.5): a linked script's declared controls and run state, drawn with the existing
// 0015 generic widgets. Desktop only: the caller shows nothing without a `scripting` API.
import { el } from './dom';
import type { ScriptingApi } from './scriptLink';
import type { ModuleParam } from '../modules/types';
import { Ticker } from '../runtime/Ticker';
import { Knob } from '../panels/widgets/Knob';
import { Fader } from '../panels/widgets/Fader';
import { Toggle } from '../panels/widgets/Toggle';
import { NumberBox } from '../panels/widgets/NumberBox';
import { Selector } from '../panels/widgets/Selector';

export type RunState = 'running' | 'stalled' | 'stopped' | 'crashed' | 'restarting' | 'error' | 'unknown';
export interface ScriptControl {
  id: string; type: string; label: string;
  min?: number; max?: number; step?: number; default?: unknown; choices?: string[];
}

const isObject = (v: unknown): v is Record<string, unknown> =>
  v !== null && typeof v === 'object' && !Array.isArray(v);

/** Declared controls from a `controls[]` array; malformed entries are dropped. */
export function readControls(raw: unknown): ScriptControl[] {
  if (!Array.isArray(raw)) return [];
  const out: ScriptControl[] = [];
  for (const c of raw) {
    if (!isObject(c) || typeof c.id !== 'string' || !c.id || typeof c.type !== 'string') continue;
    const num = (v: unknown) => typeof v === 'number' && Number.isFinite(v) ? v : undefined;
    out.push({
      id: c.id, type: c.type, label: typeof c.label === 'string' ? c.label : c.id,
      min: num(c.min), max: num(c.max), step: num(c.step), default: c.default,
      choices: Array.isArray(c.choices) ? c.choices.map(String) : undefined,
    });
  }
  return out;
}

const param = (c: ScriptControl, o: Partial<ModuleParam>): ModuleParam => ({
  id: c.id, name: c.label, minimum: 0, maximum: 1, default: 0, unit: '', taper: 'linear',
  step: 0, decimals: 2, modulatable: false, ...o,
});
const rangeParam = (c: ScriptControl): ModuleParam => {
  const minimum = c.min ?? 0, maximum = c.max !== undefined && c.max > minimum ? c.max : minimum + 1;
  const d = typeof c.default === 'number' ? c.default : minimum;
  return param(c, { minimum, maximum, default: Math.min(maximum, Math.max(minimum, d)), step: c.step ?? 0 });
};

/** Draw one control; `send` gets the value the script should see. Returns undefined for nothing drawable. */
export function drawControl(c: ScriptControl, moduleId: number, ticker: Ticker,
  send: (id: string, value: unknown) => void): { root: HTMLElement; destroy(): void } {
  const wrap = el('div', 'script-control');
  wrap.dataset.testid = `script-control-${c.id}`;
  wrap.dataset.type = c.type;
  let widget: { root: HTMLElement; destroy(): void } | undefined;
  if (c.type === 'knob' || c.type === 'slider' || c.type === 'number') {
    const p = rangeParam(c);
    let v = p.default;
    const opts = { param: p, moduleId, getValue: () => v,
      setValue: (n: number, commit: boolean) => { v = n; if (commit) send(c.id, n); } };
    widget = c.type === 'knob'
      ? new Knob({ ...opts, tier: 'M', ticker, getMods: () => [], describeSource: () => '', sourceValue: () => 0, cableColor: () => '#888' })
      : c.type === 'slider' ? new Fader(opts) : new NumberBox(opts);
  } else if (c.type === 'toggle') {
    const p = param(c, { choices: [{ value: 0, label: 'Off' }, { value: 1, label: 'On' }] });
    let v = c.default === true || c.default === 1 ? 1 : 0;
    widget = new Toggle({ param: p, moduleId, getValue: () => v, setValue: n => { v = n; send(c.id, n === 1); } });
  } else if (c.type === 'dropdown' && c.choices?.length) {
    const names = c.choices;
    const p = param(c, { maximum: names.length - 1, choices: names.map((label, value) => ({ value, label })) });
    let v = Math.max(0, names.indexOf(String(c.default)));
    widget = new Selector({ param: p, moduleId, getValue: () => v, setValue: n => { v = n; send(c.id, names[n]); } });
  } else if (c.type === 'button') {
    const b = el('button', 'btn', c.label) as HTMLButtonElement;
    b.type = 'button'; b.dataset.testid = `script-button-${c.id}`;
    b.addEventListener('click', () => send(c.id, 1)); // the runner's own `press`
    widget = { root: b, destroy() {} };
  } else if (c.type === 'label') {
    widget = { root: el('p', 'script-label', c.label), destroy() {} };
  } else {
    widget = { root: el('p', 'osc-help', `${c.label}: control type not drawn yet`), destroy() {} };
    widget.root.dataset.testid = `script-undrawn-${c.id}`;
  }
  wrap.append(widget.root);
  return { root: wrap, destroy: () => widget!.destroy() };
}

export interface ScriptControlsOptions {
  moduleId: number; script: string; port: number; scripting: ScriptingApi;
}

const declaredControls = new Map<string, ScriptControl[]>();

/** An API that notes the `controls` of each print-config reply, so the section needs no second request. */
export function tapPrintConfig(api: ScriptingApi): ScriptingApi {
  const files = new Map<unknown, string>();
  return {
    send: m => { if (m.type === 'printConfig' && typeof m.file === 'string') files.set(m.id, m.file); return api.send(m); },
    onMessage: listener => api.onMessage(m => {
      const file = m.type === 'reply' && m.ok === true ? files.get(m.re) : undefined;
      if (file !== undefined) {
        files.delete(m.re);
        try {
          const d = typeof m.result === 'string' ? JSON.parse(m.result) : m.result;
          if (isObject(d)) declaredControls.set(file, readControls(d.controls));
        } catch { /* syncFromScript reports a bad document */ }
      }
      listener(m);
    }),
  };
}

/** The "Script controls" section of the generic panel for one linked OSC In. */
export function scriptControlsSection(o: ScriptControlsOptions): { root: HTMLElement; destroy(): void } {
  const root = el('section', 'osc-script-controls');
  root.dataset.testid = 'script-controls';
  root.append(el('h3', '', 'Script controls'));
  const stateLine = el('p', 'script-state'); stateLine.dataset.testid = 'script-state';
  stateLine.setAttribute('role', 'status');
  const actions = el('div', 'osc-script-actions');
  const mk = (label: string, id: string, msg: Record<string, unknown>) => {
    const b = el('button', 'btn', label) as HTMLButtonElement;
    b.type = 'button'; b.dataset.testid = `script-${id}`;
    b.addEventListener('click', () => void o.scripting.send({ ...msg, file: o.script }));
    return b;
  };
  actions.append(mk('Start', 'start', { type: 'start', port: o.port }), mk('Stop', 'stop', { type: 'stop' }),
    mk('Restart', 'restart', { type: 'restart' }));
  const body = el('div', 'script-control-list'); body.dataset.testid = 'script-control-list';
  root.append(stateLine, actions, body);

  const ticker = new Ticker();
  let drawn: { destroy(): void }[] = [];
  let signature = '';
  let state: RunState = 'unknown';
  let lastBeat: number | undefined;
  const send = (id: string, value: unknown) =>
    void o.scripting.send({ type: 'control', file: o.script, id, value });
  const draw = (controls: ScriptControl[]) => {
    const sig = JSON.stringify(controls);
    if (sig === signature) return;
    signature = sig;
    drawn.forEach(d => d.destroy());
    const items = controls.map(c => drawControl(c, o.moduleId, ticker, send));
    drawn = items;
    body.replaceChildren(...items.map(i => i.root));
    if (!items.length) body.append(el('p', 'osc-help', 'This script declares no controls.'));
  };
  const showState = () => {
    const age = lastBeat === undefined ? 'no heartbeat yet'
      : `last heartbeat ${Math.max(0, Math.round((Date.now() - lastBeat) / 1000))} s ago`;
    stateLine.textContent = `${state} · ${age}`;
    stateLine.dataset.state = state;
  };
  const known: RunState[] = ['running', 'stalled', 'stopped', 'crashed', 'restarting', 'error'];
  const stop = o.scripting.onMessage(m => {
    if (m.file !== o.script) return;
    if (m.type === 'state') {
      state = known.includes(m.state as RunState) ? m.state as RunState : 'unknown';
      if (typeof m.heartbeatAge === 'number') lastBeat = Date.now() - m.heartbeatAge * 1000;
      else if (state === 'stopped') lastBeat = undefined;
      const controls = readControls(m.controls);
      if (controls.length) draw(controls);
      showState();
    } else if (m.type === 'heartbeat') { lastBeat = Date.now(); showState(); }
  });
  // Before the script runs, the declaration comes from the last print-config the link's Sync read (§4.3).
  const cached = declaredControls.get(o.script);
  if (cached?.length) draw(cached); else body.append(el('p', 'osc-help', 'Sync now or Start to see this script\'s controls.'));
  showState();
  const timer = setInterval(showState, 1000);
  return { root, destroy: () => { stop(); clearInterval(timer); drawn.forEach(d => d.destroy()); } };
}
