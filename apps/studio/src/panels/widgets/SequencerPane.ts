// SPDX-License-Identifier: GPL-3.0-only
import { el } from '../../app/dom';
import type { Telemetry } from '../../engine/EngineClient';
import { absMask } from '../../theory/scales';
import type { Pane, PaneContext } from '../panes';
import './sequencer.css';

/* ---- pattern model: the `pattern` data slot (app/modules/sequencer/README.md) ------------- */

export const SPEEDS = ['1/32', '1/16', '1/8', '1/4', '1/2', '1/16T', '1/8T'] as const;
const KINDS = ['rest', 'note', 'tie'] as const;
const CONDS = ['always', 'a_of_b', 'first', 'not_first'] as const;
const COND_LABEL = ['Always', 'A:B', 'First', 'Not first'];
const TRACKS = 4, MAX_STEPS = 64, PAGE = 16, VOICES = 5;

export interface Step {
  kind: typeof KINDS[number]; keys: number[]; key_count: number; velocity: number; gate: number;
  chance: number; condition: typeof CONDS[number]; cond_a: number; cond_b: number; mod1: number; mod2: number;
  [extra: string]: unknown;
}
export interface Track { length: number; speed: string; steps: Step[] }

const num = (v: unknown, lo: number, hi: number, fb: number): number =>
  typeof v === 'number' && Number.isFinite(v) ? Math.min(hi, Math.max(lo, v)) : fb;
const int = (v: unknown, lo: number, hi: number, fb: number): number => Math.round(num(v, lo, hi, fb));
const pick = <T extends string>(v: unknown, list: readonly T[], fb: T): T =>
  list.includes(v as T) ? v as T : fb;

export const newStep = (): Step => ({
  kind: 'rest', keys: [60, 60, 60, 60, 60], key_count: 1, velocity: 0.8, gate: 50, chance: 100,
  condition: 'always', cond_a: 1, cond_b: 1, mod1: 0, mod2: 0,
});

function normalizeStep(raw: unknown): Step {
  const r = raw && typeof raw === 'object' ? raw as Record<string, unknown> : {};
  const keys = Array.isArray(r.keys) ? r.keys.map(k => int(k, 0, 127, 60)).slice(0, VOICES) : [];
  while (keys.length < VOICES) keys.push(keys[0] ?? 60);
  return {
    ...r,
    kind: pick(r.kind, KINDS, 'rest'), keys, key_count: int(r.key_count, 1, VOICES, 1),
    velocity: num(r.velocity, 0, 1, 0.8), gate: int(r.gate, 1, 100, 50), chance: int(r.chance, 0, 100, 100),
    condition: pick(r.condition, CONDS, 'always'), cond_a: int(r.cond_a, 1, 8, 1), cond_b: int(r.cond_b, 1, 8, 1),
    mod1: num(r.mod1, 0, 1, 0), mod2: num(r.mod2, 0, 1, 0),
  };
}

/** The slot value as four tracks of 64 rows. An absent or partial slot reads as empty 16-step tracks. */
export function parsePattern(v: unknown): Track[] {
  const o = v && typeof v === 'object' ? v as Record<string, unknown> : {};
  return Array.from({ length: TRACKS }, (_, t) => {
    const rows = Array.isArray(o[`t${t + 1}_steps`]) ? o[`t${t + 1}_steps`] as unknown[] : [];
    return {
      length: int(o[`t${t + 1}_length`], 1, MAX_STEPS, 16),
      speed: pick(o[`t${t + 1}_speed`], SPEEDS, '1/16'),
      steps: Array.from({ length: MAX_STEPS }, (_, i) => normalizeStep(rows[i])),
    };
  });
}

/** Back to a slot value: rows up to the highest non-rest row or the track length; unknown fields survive. */
export function serializePattern(base: unknown, tracks: Track[]): Record<string, unknown> {
  const out: Record<string, unknown> = { ...(base && typeof base === 'object' ? base as Record<string, unknown> : {}), format: 1 };
  tracks.forEach((tr, t) => {
    let last = -1;
    tr.steps.forEach((s, i) => { if (s.kind !== 'rest') last = i; });
    out[`t${t + 1}_length`] = tr.length;
    out[`t${t + 1}_speed`] = tr.speed;
    out[`t${t + 1}_steps`] = tr.steps.slice(0, Math.max(tr.length, last + 1)).map(s => structuredClone(s));
  });
  return out;
}

/* ---- music helpers ---------------------------------------------------------------------- */

const NOTE = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'];
export const noteName = (k: number): string => `${NOTE[((k % 12) + 12) % 12]}${Math.floor(k / 12) - 1}`;
const CHORDS: [string, number[]][] = [
  ['maj', [0, 4, 7]], ['min', [0, 3, 7]], ['7', [0, 4, 7, 10]], ['maj7', [0, 4, 7, 11]], ['m7', [0, 3, 7, 10]],
  ['sus2', [0, 2, 7]], ['sus4', [0, 5, 7]], ['dim', [0, 3, 6]], ['aug', [0, 4, 8]],
];
/** Editor-only scale helper: scale index into theory/scales.ts masks (0 chromatic = no snapping). */
const SCALES: [string, number][] = [['Chromatic', 0], ['Major', 1], ['Minor', 2], ['Pentatonic', 9]];
/** Computer-keyboard piano, one octave from C (layout independent). */
const PIANO: Record<string, number> = {
  KeyA: 0, KeyW: 1, KeyS: 2, KeyE: 3, KeyD: 4, KeyF: 5, KeyT: 6, KeyG: 7, KeyY: 8, KeyH: 9, KeyU: 10, KeyJ: 11, KeyK: 12,
};
const HOLD_MS = 280;
const RESET_PULSE_MS = 60;
const FOLLOW_IDLE_MS = 3000;

let clipboard: Step[] | null = null;

/**
 * Sequencer (`essentials.sequencer`): four step rows, an inline step bar and a source bar. The pattern is
 * the module's `pattern` data slot, read and written through the generic data host (every edit is one
 * undoable document edit plus a live `setData`); the playhead comes from readouts `t1_step`..`t4_step`.
 */
export class SequencerPane implements Pane {
  readonly root = el('div', 'seq-pane');
  private readonly id: number;
  private pat: Track[];
  private base: unknown;
  private sel: { t: number; i: number } | null = null;
  private barOpen = false;
  private readonly page = [0, 0, 0, 0];
  private readonly touched = [0, 0, 0, 0];
  private readonly head = [-1, -1, -1, -1];
  private readonly lastKey: (number | undefined)[] = [undefined, undefined, undefined, undefined];
  private oct = 4;
  private scale = { root: 0, kind: 0 };
  private readonly held = new Set<string>();
  private holdTimer = 0;
  private holdFired = false;
  private sourceSeen = false;
  private source = 0;
  private serial = 0;
  private readonly offs: (() => void)[] = [];

  private readonly display = el('div', 'seq-display');
  private readonly runBtn = el('button', 'seq-btn seq-run', 'Run');
  private readonly clockEl = el('span', 'seq-clock');
  private readonly sourceBar = el('div', 'seq-source');
  private readonly sourceText = el('span', 'seq-source-text');
  private readonly srcInput = el('button', 'seq-seg-b', 'Input');
  private readonly srcSaved = el('button', 'seq-seg-b', 'Saved');
  private readonly rows: {
    on: HTMLButtonElement; mute: HTMLButtonElement; len: HTMLInputElement; speed: HTMLSelectElement;
    cells: HTMLButtonElement[]; tabs: HTMLElement; tabBtns: HTMLButtonElement[];
  }[] = [];
  private readonly bar = el('div', 'seq-bar');
  private readonly barKind: HTMLButtonElement[] = [];
  private readonly barKeys: HTMLSelectElement[] = [];
  private readonly barKeyBox = el('div', 'seq-bar-keys');
  private readonly barChord = el('select', 'seq-sel');
  private readonly barRange: Record<string, { input: HTMLInputElement; out: HTMLElement }> = {};
  private readonly barCond = el('select', 'seq-sel');
  private readonly barA = el('input', 'seq-num');
  private readonly barB = el('input', 'seq-num');
  private readonly barTitle = el('span', 'seq-bar-title');
  private readonly octEl = el('span', 'seq-oct');

  constructor(private readonly c: PaneContext) {
    this.id = c.moduleId;
    this.root.dataset.testid = `seq-pane-${this.id}`;
    this.root.dataset.ownsKeys = '';
    this.base = c.data!.get(this.id, 'pattern');
    this.pat = parsePattern(this.base);

    // Top strip.
    this.runBtn.dataset.testid = `seq-run-${this.id}`;
    this.runBtn.addEventListener('click', () => c.setValue('run', c.getValue('run') >= 0.5 ? 0 : 1, true));
    const reset = el('button', 'seq-btn', 'Reset');
    reset.dataset.testid = `seq-reset-${this.id}`;
    reset.addEventListener('click', () => {
      c.setValue('reset', 1, true);
      window.setTimeout(() => c.setValue('reset', 0, true), RESET_PULSE_MS);
    });
    const swing = c.knob('swing', 'S');
    this.clockEl.dataset.testid = `seq-clock-${this.id}`;
    this.display.dataset.testid = `seq-display-${this.id}`;
    const top = el('div', 'seq-top');
    top.append(this.runBtn, reset, ...(swing ? [labelled('Swing', swing.root)] : []), this.clockEl, this.display);

    // Source bar (Pattern In).
    this.sourceBar.dataset.testid = `seq-source-${this.id}`;
    this.sourceBar.hidden = true;
    this.srcInput.dataset.testid = `seq-src-input-${this.id}`;
    this.srcSaved.dataset.testid = `seq-src-saved-${this.id}`;
    this.srcInput.addEventListener('click', () => c.setValue('use_input', 1, true));
    this.srcSaved.addEventListener('click', () => c.setValue('use_input', 0, true));
    const seg = el('div', 'seq-seg');
    seg.append(this.srcInput, this.srcSaved);
    this.sourceBar.append(this.sourceText, seg);

    // Track rows.
    const grid = el('div', 'seq-grid');
    for (let t = 0; t < TRACKS; t++) grid.append(this.buildRow(t));

    // Page tools and scale helper.
    const tools = el('div', 'seq-tools');
    const tool = (text: string, tip: string, fn: () => void) => {
      const b = el('button', 'seq-btn ln', text);
      b.title = tip;
      b.addEventListener('click', fn);
      return b;
    };
    const copy = tool('Copy page', 'Copy the 16 steps of the selected track page', () => this.copyPage());
    const paste = tool('Paste', 'Paste onto the selected track page', () => this.pastePage());
    const clear = tool('Clear page', 'Make the 16 steps rest', () => this.clearPage());
    for (const [b, n] of [[copy, 'copy'], [paste, 'paste'], [clear, 'clear']] as const) b.dataset.testid = `seq-${n}-${this.id}`;
    const rootSel = el('select', 'seq-sel');
    NOTE.forEach((n, i) => rootSel.append(new Option(n, String(i))));
    const kindSel = el('select', 'seq-sel');
    SCALES.forEach(([n, v]) => kindSel.append(new Option(n, String(v))));
    rootSel.title = 'Scale root (editor only)';
    kindSel.title = 'Wheel, arrows and keys snap to this scale (editor only)';
    rootSel.dataset.testid = `seq-scale-root-${this.id}`;
    kindSel.dataset.testid = `seq-scale-kind-${this.id}`;
    rootSel.addEventListener('change', () => { this.scale.root = Number(rootSel.value); });
    kindSel.addEventListener('change', () => { this.scale.kind = Number(kindSel.value); });
    this.octEl.title = 'Computer keyboard octave: Z down, X up';
    tools.append(copy, paste, clear, el('span', 'seq-fill'), el('span', 'seq-lab', 'Scale'), rootSel, kindSel, this.octEl);

    this.buildBar();
    this.root.append(top, this.sourceBar, grid, tools, this.bar);
    this.bar.hidden = true;

    this.root.addEventListener('keydown', e => {
      if (e.key === 'Escape' && this.barOpen) { this.closeBar(); e.stopPropagation(); }
    });
    this.root.addEventListener('focusout', e => {
      if (!this.root.contains(e.relatedTarget as Node | null)) this.held.clear();
    });

    this.offs.push(c.ticker.bind(this.id, t => this.tick(t)));
    this.offs.push(c.doc.on(e => {
      if (e.t === 'config' && e.id === this.id) this.reload();
      else if (e.t === 'connection-added' || e.t === 'connection-removed') this.paintClock();
    }));
    this.refresh();
  }

  destroy(): void {
    window.clearTimeout(this.holdTimer);
    this.offs.forEach(off => off());
  }

  /** Repaint from the document (undo, presets, automation, a param changed outside). */
  refresh(): void {
    this.reload();
  }

  private reload(): void {
    this.base = this.c.data!.get(this.id, 'pattern');
    this.pat = parsePattern(this.base);
    this.paint();
  }

  /* ---- building ---- */

  private buildRow(t: number): HTMLElement {
    const id = this.id, c = this.c;
    const row = el('div', 'seq-row');
    row.dataset.track = String(t + 1);
    const label = el('span', 'seq-tlabel', `T${t + 1}`);
    const on = el('button', 'seq-led');
    on.dataset.testid = `seq-on-${id}-${t + 1}`;
    on.title = 'Track on (starts and stops at the next bar)';
    on.addEventListener('click', () => c.setValue(`t${t + 1}_on`, c.getValue(`t${t + 1}_on`) >= 0.5 ? 0 : 1, true));
    const mute = el('button', 'seq-btn seq-m', 'M');
    mute.dataset.testid = `seq-mute-${id}-${t + 1}`;
    mute.title = 'Mute';
    mute.addEventListener('click', () => c.setValue(`t${t + 1}_mute`, c.getValue(`t${t + 1}_mute`) >= 0.5 ? 0 : 1, true));
    const len = el('input', 'seq-num');
    len.type = 'number'; len.min = '1'; len.max = String(MAX_STEPS); len.title = 'Steps (1-64)';
    len.dataset.testid = `seq-len-${id}-${t + 1}`;
    len.addEventListener('change', () => {
      const v = int(Number(len.value), 1, MAX_STEPS, this.pat[t]!.length);
      this.edit(`T${t + 1} length`, p => { p[t]!.length = v; });
      this.page[t] = Math.min(this.page[t]!, Math.floor((v - 1) / PAGE));
    });
    const speed = el('select', 'seq-sel');
    SPEEDS.forEach(s => speed.append(new Option(s, s)));
    speed.title = 'Speed';
    speed.dataset.testid = `seq-speed-${id}-${t + 1}`;
    speed.addEventListener('change', () => this.edit(`T${t + 1} speed`, p => { p[t]!.speed = speed.value; }));

    const cellsEl = el('div', 'seq-cells');
    const cells: HTMLButtonElement[] = [];
    for (let ci = 0; ci < PAGE; ci++) {
      const b = el('button', 'seq-cell');
      b.tabIndex = -1;
      b.dataset.testid = `seq-cell-${id}-${t + 1}-${ci}`;
      b.append(el('span', 'seq-vel'), el('span', 'seq-gt'), el('span', 'seq-nm'), el('span', 'seq-mk'));
      this.wireCell(b, t, ci);
      cells.push(b);
      cellsEl.append(b);
    }
    const tabs = el('div', 'seq-tabs');
    const tabBtns: HTMLButtonElement[] = [];
    for (let p = 0; p < MAX_STEPS / PAGE; p++) {
      const b = el('button', 'seq-tab', String(p + 1));
      b.dataset.testid = `seq-tab-${id}-${t + 1}-${p}`;
      b.title = `Steps ${p * PAGE + 1}-${p * PAGE + PAGE}`;
      b.addEventListener('click', () => { this.page[t] = p; this.touched[t] = performance.now(); this.paint(); });
      tabBtns.push(b);
      tabs.append(b);
    }
    row.append(label, on, mute, len, speed, cellsEl, tabs);
    this.rows[t] = { on, mute, len, speed, cells, tabs, tabBtns };
    return row;
  }

  private wireCell(b: HTMLButtonElement, t: number, ci: number): void {
    const step = () => this.page[t]! * PAGE + ci;
    b.addEventListener('pointerdown', e => {
      if (e.button !== 0) return;
      this.holdFired = false;
      window.clearTimeout(this.holdTimer);
      this.holdTimer = window.setTimeout(() => {
        this.holdFired = true;
        this.select(t, step(), true);
        this.openBar();
      }, HOLD_MS);
    });
    const cancel = () => window.clearTimeout(this.holdTimer);
    b.addEventListener('pointerup', cancel);
    b.addEventListener('pointerleave', cancel);
    b.addEventListener('pointercancel', cancel);
    b.addEventListener('contextmenu', e => {
      e.preventDefault();
      this.select(t, step(), true);
      this.openBar();
    });
    b.addEventListener('click', e => {
      if (this.holdFired) { this.holdFired = false; return; }
      this.select(t, step(), true);
      if (e.shiftKey) { this.openBar(); return; }
      const s = this.pat[t]!.steps[step()]!;
      if (s.kind === 'rest') this.setNote(t, step(), this.keyFor(t));
      else this.edit(`T${t + 1} step ${step() + 1} rest`, p => { p[t]!.steps[step()]!.kind = 'rest'; });
    });
    b.addEventListener('wheel', e => {
      e.preventDefault();
      if (this.pat[t]!.steps[step()]!.kind !== 'note') return;
      this.select(t, step(), false);
      this.nudge(t, step(), e.deltaY < 0 ? 1 : -1, e.shiftKey);
    }, { passive: false });
    b.addEventListener('pointerenter', () => this.say(t, step()));
    b.addEventListener('focus', () => { this.sel = { t, i: step() }; this.say(t, step()); this.paintSel(); });
    b.addEventListener('keydown', e => this.onKey(e, t, step()));
    b.addEventListener('keyup', e => { this.held.delete(e.code); });
  }

  private buildBar(): void {
    const id = this.id;
    this.bar.dataset.testid = `seq-bar-${id}`;
    const head = el('div', 'seq-bar-head');
    const close = el('button', 'seq-btn', 'Close');
    close.title = 'Esc';
    close.addEventListener('click', () => this.closeBar());
    head.append(this.barTitle, el('span', 'seq-fill'), close);

    const kindRow = el('div', 'seq-bar-row');
    const kseg = el('div', 'seq-seg');
    KINDS.forEach(k => {
      const b = el('button', 'seq-seg-b', k[0]!.toUpperCase() + k.slice(1));
      b.dataset.testid = `seq-bar-kind-${id}-${k}`;
      b.addEventListener('click', () => this.mutateSel(`kind ${k}`, s => { s.kind = k; }));
      this.barKind.push(b);
      kseg.append(b);
    });
    kindRow.append(el('span', 'seq-lab', 'Kind'), kseg);

    const keysRow = el('div', 'seq-bar-row');
    for (let v = 0; v < VOICES; v++) {
      const sel = el('select', 'seq-sel seq-key');
      for (let k = 127; k >= 0; k--) sel.append(new Option(noteName(k), String(k)));
      sel.dataset.testid = `seq-bar-key-${id}-${v}`;
      sel.addEventListener('change', () => this.mutateSel('key', s => { s.keys[v] = Number(sel.value); if (v === 0) this.lastKeyOf(s); }));
      this.barKeys.push(sel);
      this.barKeyBox.append(sel);
    }
    const addV = el('button', 'seq-btn ln', '+');
    const subV = el('button', 'seq-btn ln', '−');
    addV.title = 'Add a chord voice'; subV.title = 'Remove a chord voice';
    addV.dataset.testid = `seq-bar-addvoice-${id}`; subV.dataset.testid = `seq-bar-subvoice-${id}`;
    addV.addEventListener('click', () => this.mutateSel('voices', s => {
      if (s.key_count < VOICES) { s.keys[s.key_count] = Math.min(127, s.keys[s.key_count - 1]! + 4); s.key_count++; }
    }));
    subV.addEventListener('click', () => this.mutateSel('voices', s => { if (s.key_count > 1) s.key_count--; }));
    this.barChord.append(new Option('Chord…', ''));
    CHORDS.forEach(([n], i) => this.barChord.append(new Option(n, String(i))));
    this.barChord.dataset.testid = `seq-bar-chord-${id}`;
    this.barChord.addEventListener('change', () => {
      const ch = CHORDS[Number(this.barChord.value)];
      this.barChord.value = '';
      if (!ch) return;
      this.mutateSel('chord', s => {
        const root = s.keys[0]!;
        ch[1].forEach((iv, i) => { s.keys[i] = Math.min(127, root + iv); });
        s.key_count = ch[1].length;
      });
    });
    const inv = el('button', 'seq-btn ln', 'Inv');
    inv.title = 'Inversion: the lowest voice goes up an octave';
    inv.dataset.testid = `seq-bar-inv-${id}`;
    inv.addEventListener('click', () => this.mutateSel('inversion', s => {
      if (s.key_count < 2 || s.keys[0]! + 12 > 127) return;
      const first = s.keys[0]! + 12;
      for (let i = 0; i < s.key_count - 1; i++) s.keys[i] = s.keys[i + 1]!;
      s.keys[s.key_count - 1] = first;
    }));
    keysRow.append(el('span', 'seq-lab', 'Keys'), this.barKeyBox, subV, addV, this.barChord, inv);

    const mk = (key: 'velocity' | 'gate' | 'chance' | 'mod1' | 'mod2', name: string, lo: number, hi: number, st: number,
      show: (v: number) => string) => {
      const wrap = el('label', 'seq-field');
      const input = el('input', 'seq-range');
      input.type = 'range'; input.min = String(lo); input.max = String(hi); input.step = String(st);
      input.dataset.testid = `seq-bar-${key}-${id}`;
      const out = el('span', 'seq-val');
      input.addEventListener('input', () => this.mutateSel(key, s => { (s as Record<string, unknown>)[key] = Number(input.value); }));
      this.barRange[key] = { input, out };
      this.rangeShow[key] = show;
      wrap.append(el('span', 'seq-lab', name), input, out);
      return wrap;
    };
    const pct = (v: number) => `${Math.round(v * 100)}`;
    const fields = el('div', 'seq-bar-fields');
    fields.append(
      mk('velocity', 'Vel', 0, 1, 0.01, pct), mk('gate', 'Gate', 1, 100, 1, v => `${Math.round(v)}%`),
      mk('chance', 'Chance', 0, 100, 1, v => `${Math.round(v)}%`),
      mk('mod1', 'Mod 1', 0, 1, 0.01, pct), mk('mod2', 'Mod 2', 0, 1, 0.01, pct));

    const condRow = el('div', 'seq-bar-row');
    COND_LABEL.forEach((n, i) => this.barCond.append(new Option(n, CONDS[i]!)));
    this.barCond.dataset.testid = `seq-bar-cond-${id}`;
    this.barCond.addEventListener('change', () => this.mutateSel('condition', s => { s.condition = pick(this.barCond.value, CONDS, 'always'); }));
    for (const [inp, key] of [[this.barA, 'cond_a'], [this.barB, 'cond_b']] as const) {
      inp.type = 'number'; inp.min = '1'; inp.max = '8';
      inp.dataset.testid = `seq-bar-${key}-${id}`;
      inp.addEventListener('change', () => this.mutateSel(key, s => { s[key] = int(Number(inp.value), 1, 8, 1); }));
    }
    condRow.append(el('span', 'seq-lab', 'Play'), this.barCond, this.barA, el('span', 'seq-lab', 'of'), this.barB);
    this.bar.append(head, kindRow, keysRow, fields, condRow);
  }
  private readonly rangeShow: Record<string, (v: number) => string> = {};

  /* ---- editing ---- */

  /** One undoable document edit through the data host. */
  private edit(label: string, fn: (p: Track[]) => void): void {
    fn(this.pat);
    const v = serializePattern(this.base, this.pat);
    this.base = v;
    this.c.data!.set(this.id, 'pattern', v, label);
    this.paint();
  }

  private mutateSel(label: string, fn: (s: Step) => void): void {
    const sel = this.sel;
    if (!sel) return;
    this.edit(`T${sel.t + 1} step ${sel.i + 1} ${label}`, p => fn(p[sel.t]!.steps[sel.i]!));
  }

  private lastKeyOf(s: Step): void { if (this.sel) this.lastKey[this.sel.t] = s.keys[0]; }

  /** The key a new note on this track starts with: the track's last key, else C4. */
  private keyFor(t: number): number {
    if (this.lastKey[t] !== undefined) return this.lastKey[t]!;
    const tr = this.pat[t]!;
    for (let i = MAX_STEPS - 1; i >= 0; i--) if (tr.steps[i]!.kind === 'note') return tr.steps[i]!.keys[0]!;
    return 60;
  }

  private setNote(t: number, i: number, key: number, add = false): void {
    this.lastKey[t] = key;
    this.edit(`T${t + 1} step ${i + 1} note`, p => {
      const s = p[t]!.steps[i]!;
      if (add && s.kind === 'note' && s.key_count < VOICES && !s.keys.slice(0, s.key_count).includes(key)) {
        s.keys[s.key_count++] = key;
        return;
      }
      s.kind = 'note';
      s.keys = Array(VOICES).fill(key);
      s.key_count = 1;
    });
  }

  private snap(key: number, dir: number): number {
    if (!this.scale.kind) return Math.min(127, Math.max(0, key + dir));
    const mask = absMask(this.scale.kind, this.scale.root);
    let k = key;
    for (let n = 0; n < 12; n++) {
      k += dir;
      if (k < 0 || k > 127) return key;
      if ((mask >> (((k % 12) + 12) % 12)) & 1) return k;
    }
    return key;
  }

  private nudge(t: number, i: number, dir: number, octave: boolean): void {
    const s = this.pat[t]!.steps[i]!;
    const root = s.keys[0]!;
    const next = octave ? root + 12 * dir : this.snap(root, dir);
    const delta = next - root;
    if (!delta || s.keys.slice(0, s.key_count).some(k => k + delta < 0 || k + delta > 127)) return;
    this.lastKey[t] = next;
    this.edit(`T${t + 1} step ${i + 1} pitch`, p => {
      const st = p[t]!.steps[i]!;
      st.keys = st.keys.map(k => Math.min(127, Math.max(0, k + delta)));
    });
    this.say(t, i);
  }

  private onKey(e: KeyboardEvent, t: number, i: number): void {
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    const handled = () => { e.preventDefault(); e.stopPropagation(); };
    const s = this.pat[t]!.steps[i]!;
    const semi = PIANO[e.code];
    if (semi !== undefined) {
      handled();
      if (e.repeat) return;
      const key = Math.min(127, Math.max(0, (this.oct + 1) * 12 + semi));
      this.setNote(t, i, key, this.held.size > 0);
      this.held.add(e.code);
      return;
    }
    switch (e.key) {
      case 'ArrowUp': case 'ArrowDown':
        handled();
        if (s.kind === 'note') this.nudge(t, i, e.key === 'ArrowUp' ? 1 : -1, e.shiftKey);
        break;
      case 'ArrowLeft': case 'ArrowRight': {
        handled();
        const len = this.pat[t]!.length, n = Math.min(len - 1, Math.max(0, i + (e.key === 'ArrowRight' ? 1 : -1)));
        this.page[t] = Math.floor(n / PAGE);
        this.select(t, n, true);
        break;
      }
      case 'Delete': case 'Backspace':
        handled();
        this.edit(`T${t + 1} step ${i + 1} rest`, p => { p[t]!.steps[i]!.kind = 'rest'; });
        break;
      case '-':
        handled();
        this.edit(`T${t + 1} step ${i + 1} tie`, p => { p[t]!.steps[i]!.kind = 'tie'; });
        break;
      default:
        if (e.code === 'KeyZ') { handled(); this.oct = Math.max(-1, this.oct - 1); this.paintOct(); }
        else if (e.code === 'KeyX') { handled(); this.oct = Math.min(9, this.oct + 1); this.paintOct(); }
    }
  }

  private select(t: number, i: number, focus: boolean): void {
    this.sel = { t, i };
    this.touched[t] = performance.now();
    this.paint();
    if (focus) this.rows[t]!.cells[i - this.page[t]! * PAGE]?.focus({ preventScroll: true });
  }

  private openBar(): void { this.barOpen = true; this.paint(); this.c.layoutChanged?.(); }
  private closeBar(): void {
    this.barOpen = false;
    this.paint();
    this.c.layoutChanged?.();
    if (this.sel) this.rows[this.sel.t]!.cells[this.sel.i - this.page[this.sel.t]! * PAGE]?.focus({ preventScroll: true });
  }

  private copyPage(): void {
    if (!this.sel) return this.sayText('Select a step first');
    const { t } = this.sel, from = this.page[t]! * PAGE;
    clipboard = this.pat[t]!.steps.slice(from, from + PAGE).map(s => structuredClone(s));
    this.sayText(`Copied T${t + 1} page ${this.page[t]! + 1}`);
  }
  private pastePage(): void {
    if (!this.sel || !clipboard) return this.sayText(clipboard ? 'Select a track first' : 'Nothing copied');
    const { t } = this.sel, from = this.page[t]! * PAGE, src = clipboard;
    this.edit(`T${t + 1} paste page`, p => src.forEach((s, k) => { if (from + k < MAX_STEPS) p[t]!.steps[from + k] = structuredClone(s); }));
  }
  private clearPage(): void {
    if (!this.sel) return this.sayText('Select a step first');
    const { t } = this.sel, from = this.page[t]! * PAGE;
    this.edit(`T${t + 1} clear page`, p => { for (let k = 0; k < PAGE; k++) p[t]!.steps[from + k] = newStep(); });
  }

  /* ---- painting ---- */

  private say(t: number, i: number): void {
    const s = this.pat[t]?.steps[i];
    if (!s) return;
    const what = s.kind === 'rest' ? 'rest' : s.kind === 'tie' ? 'tie'
      : s.keys.slice(0, s.key_count).map(noteName).join(' ');
    this.sayText(`T${t + 1} · step ${i + 1} · ${what}` + (s.kind === 'rest' ? '' : ` · vel ${Math.round(s.velocity * 100)} · gate ${s.gate}%`
      + (s.chance < 100 ? ` · ${s.chance}%` : '')));
  }
  private sayText(text: string): void { this.display.textContent = text; }

  private paintOct(): void {
    this.octEl.textContent = `Oct ${this.oct}`;
    this.sayText(`Computer keyboard octave ${this.oct}`);
  }

  private paintClock(): void {
    const patched = this.c.doc.connections.some(k => k.to.module === this.id && k.to.port === 'clock');
    this.clockEl.textContent = patched ? 'Clock in' : 'Host';
    this.clockEl.title = patched ? 'The patched clock drives the steps' : 'The host transport drives the steps';
  }

  private paint(): void {
    const c = this.c;
    this.paintClock();
    this.octEl.textContent = `Oct ${this.oct}`;
    this.runBtn.setAttribute('aria-pressed', String(c.getValue('run') >= 0.5));
    const dim = this.source === 1 && c.getValue('use_input') >= 0.5;
    this.root.classList.toggle('dim', dim);
    this.sourceBar.hidden = !this.sourceSeen;
    this.srcInput.setAttribute('aria-pressed', String(c.getValue('use_input') >= 0.5));
    this.srcSaved.setAttribute('aria-pressed', String(c.getValue('use_input') < 0.5));
    this.sourceText.textContent = `Playing Pattern In · ${this.serial} edit${this.serial === 1 ? '' : 's'}`
      + (this.source === 1 ? '' : ' (saved pattern plays)');
    for (let t = 0; t < TRACKS; t++) this.paintRow(t);
    this.paintBar();
  }

  private paintRow(t: number): void {
    const r = this.rows[t]!, tr = this.pat[t]!;
    r.on.setAttribute('aria-pressed', String(this.c.getValue(`t${t + 1}_on`) >= 0.5));
    r.mute.setAttribute('aria-pressed', String(this.c.getValue(`t${t + 1}_mute`) >= 0.5));
    if (document.activeElement !== r.len) r.len.value = String(tr.length);
    r.speed.value = tr.speed;
    const pages = Math.ceil(tr.length / PAGE);
    this.page[t] = Math.min(this.page[t]!, pages - 1);
    r.tabs.hidden = pages <= 1;
    r.tabBtns.forEach((b, p) => {
      b.hidden = p >= pages;
      b.setAttribute('aria-pressed', String(p === this.page[t]));
      b.classList.toggle('play', p === Math.floor(Math.max(0, this.head[t]!) / PAGE) && this.head[t]! >= 0);
    });
    const from = this.page[t]! * PAGE;
    r.cells.forEach((b, ci) => {
      const i = from + ci;
      b.hidden = i >= tr.length;
      if (b.hidden) return;
      const s = tr.steps[i]!;
      b.dataset.kind = s.kind;
      b.dataset.step = String(i);
      b.classList.toggle('chord', s.kind === 'note' && s.key_count > 1);
      b.classList.toggle('tie', s.kind === 'tie');
      b.classList.toggle('beat', i % 4 === 0);
      b.classList.toggle('play', i === this.head[t]);
      b.classList.toggle('sel', !!this.sel && this.sel.t === t && this.sel.i === i);
      b.tabIndex = this.sel && this.sel.t === t && this.sel.i === i ? 0 : -1;
      (b.children[0] as HTMLElement).style.height = s.kind === 'note' ? `${Math.round(s.velocity * 100)}%` : '0';
      (b.children[1] as HTMLElement).style.width = s.kind === 'note' ? `${s.gate}%` : '0';
      b.children[2]!.textContent = s.kind === 'note'
        ? noteName(s.keys[0]!) + (s.key_count > 1 ? `+${s.key_count - 1}` : '') : s.kind === 'tie' ? '' : '';
      const marks = (s.kind !== 'rest' && s.chance < 100 ? '%' : '') + (s.kind !== 'rest' && s.condition !== 'always' ? '◆' : '');
      b.children[3]!.textContent = marks;
      b.setAttribute('aria-label', `Track ${t + 1} step ${i + 1}: ${s.kind === 'note' ? noteName(s.keys[0]!) : s.kind}`);
    });
  }

  private paintSel(): void {
    this.rows.forEach((r, t) => r.cells.forEach((b, ci) => {
      const i = this.page[t]! * PAGE + ci;
      b.classList.toggle('sel', !!this.sel && this.sel.t === t && this.sel.i === i);
      b.tabIndex = this.sel && this.sel.t === t && this.sel.i === i ? 0 : -1;
    }));
  }

  private paintBar(): void {
    this.bar.hidden = !(this.barOpen && this.sel);
    if (this.bar.hidden) return;
    const { t, i } = this.sel!, s = this.pat[t]!.steps[i]!;
    this.barTitle.textContent = `T${t + 1} · step ${i + 1}`;
    this.barKind.forEach((b, k) => b.setAttribute('aria-pressed', String(KINDS[k] === s.kind)));
    this.barKeys.forEach((sel, v) => { sel.hidden = v >= s.key_count; sel.value = String(s.keys[v]); });
    for (const [key, { input, out }] of Object.entries(this.barRange)) {
      const v = s[key] as number;
      if (document.activeElement !== input) input.value = String(v);
      out.textContent = this.rangeShow[key]!(v);
    }
    this.barCond.value = s.condition;
    this.barA.value = String(s.cond_a);
    this.barB.value = String(s.cond_b);
    this.barA.hidden = this.barB.hidden = s.condition !== 'a_of_b';
  }

  private tick(t: Telemetry): void {
    const r = t.readouts?.[this.id];
    if (!r) return;
    const now = performance.now();
    let changed = false;
    for (let k = 0; k < TRACKS; k++) {
      const v = r[`t${k + 1}_step`];
      if (typeof v !== 'number' || !Number.isFinite(v)) continue;
      const h = Math.round(v);
      if (h === this.head[k]) continue;
      this.head[k] = h;
      changed = true;
      if (h >= 0 && this.pat[k]!.length > PAGE && now - this.touched[k]! > FOLLOW_IDLE_MS) this.page[k] = Math.floor(h / PAGE);
    }
    const src = typeof r.source === 'number' ? Math.round(r.source) : this.source;
    const ser = typeof r.input_serial === 'number' ? Math.round(r.input_serial) : this.serial;
    if (src !== this.source || ser !== this.serial) {
      this.source = src; this.serial = ser;
      if (src === 1 || ser > 0) this.sourceSeen = true;
      changed = true;
    }
    if (changed) this.paint();
  }
}

function labelled(text: string, node: HTMLElement): HTMLElement {
  const w = el('span', 'seq-labelled');
  w.append(el('span', 'seq-lab', text), node);
  return w;
}
