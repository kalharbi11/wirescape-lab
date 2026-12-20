// SPDX-License-Identifier: GPL-3.0-only
import { el, svgEl } from '../../app/dom';
import type { Telemetry } from '../../engine/EngineClient';
import type { ModuleParam } from '../../modules/types';
import type { PaneContext } from '../panes';
import { Knob, knobText, type KnobRedirect } from './Knob';
import './drum.css';

/**
 * Drum Machine (`essentials.drum_machine`) pane, option C (notes/items/drum-module-ui.md): a top bar with the
 * position, a display line and the globals; one sound strip for the selected track (no pages); eight rows of
 * mixer cells (Level, Pan, Mute, LFO) and 16 steps; a step bar for the held step.
 *
 * Steps, Len and Speed live in the module's `pattern` data slot (contract: drum-module-contract.md), written
 * whole through `PaneContext.data` (one undo step per gesture, sent live). Holding a step turns the track's
 * lockable knobs into lock editors for that step (`Knob.redirect`). Playheads, hits, LFO values and the beat
 * come from the module's eight packed readouts (adapter `DrumMachine::publish`).
 */

interface TrackDef { id: string; code: string; name: string; sound: string[] }
const TRACKS: TrackDef[] = [
  { id: 'kick', code: 'BD', name: 'Kick', sound: ['tune', 'decay', 'attack', 'tone', 'sweep'] },
  { id: 'snare', code: 'SD', name: 'Snare', sound: ['tune', 'decay', 'tone', 'snappy'] },
  { id: 'clap', code: 'CP', name: 'Clap', sound: ['decay', 'tone'] },
  { id: 'ch', code: 'CH', name: 'Closed Hat', sound: ['tune', 'decay', 'tone'] },
  { id: 'oh', code: 'OH', name: 'Open Hat', sound: ['tune', 'decay', 'tone'] },
  { id: 'cym', code: 'CY', name: 'Cymbal', sound: ['tune', 'decay', 'tone'] },
  { id: 'm1', code: 'M1', name: 'Model 1', sound: ['model', 'tune', 'decay', 'tone', 'sweep'] },
  { id: 'm2', code: 'M2', name: 'Model 2', sound: ['model', 'tune', 'decay', 'tone', 'sweep'] },
];
const LABEL: Record<string, string> = {
  tune: 'Tune', decay: 'Decay', attack: 'Attack', tone: 'Tone', sweep: 'Sweep', snappy: 'Snappy', model: 'Model',
  drive: 'Drive', random: 'Random', swing: 'Swing', lfo_rate: 'Rate', lfo_depth: 'Depth', lfo_dest: 'Dest',
  level: 'Level', pan: 'Pan',
};
const MAIN = new Set(['tune', 'decay']);
/** The pane's M knob is drawn at 64 px (Studio's M is 76; the owner wants no big knobs). */
const M_SIZE = 64;
const SPEEDS = ['1/8', '1/16', '1/32', '1/16T'];
const CONDS: { id: string; name: string; short: string }[] = [
  { id: 'always', name: 'Always', short: '' }, { id: '1:2', name: '1:2', short: '1:2' },
  { id: '2:2', name: '2:2', short: '2:2' }, { id: '1:4', name: '1:4', short: '1:4' }, { id: '2:4', name: '2:4', short: '2:4' },
  { id: '3:4', name: '3:4', short: '3:4' }, { id: '4:4', name: '4:4', short: '4:4' },
  { id: 'first', name: 'First', short: '1st' }, { id: 'not_first', name: 'Not First', short: '!1st' },
];
const LFO_BEATS = [0.25, 0.5, 1, 2, 4, 8, 16, 32, 64, 1 / 3, 2 / 3, 4 / 3];
const DEST_SHORT = ['LEVEL', 'PAN', 'TUNE', 'DECAY', 'TONE', 'DRIVE'];
const PAGE = 16, MAX_STEPS = 64, HOLD_MS = 280, WRITE_MS = 120;
const ACCENTS = ['standard', 'blue', 'olive', 'plum', 'ochre', 'slate', 'teal'];

interface Step {
  on: boolean; accent: boolean; probability: number; ratchet: number; condition: number; nudge: number;
  mask: number; locks: number[];
}
interface Track { length: number; speed: number; steps: Step[] }

const blank = (): Step => ({ on: false, accent: false, probability: 100, ratchet: 1, condition: 0, nudge: 0, mask: 0, locks: [0, 0, 0, 0, 0, 0, 0, 0] });
const isBlank = (s: Step) => !s.on && !s.accent && s.probability === 100 && s.ratchet === 1 && !s.condition && !s.nudge && !s.mask;
const int = (v: unknown, lo: number, hi: number, fb: number) =>
  typeof v === 'number' && Number.isFinite(v) ? Math.min(hi, Math.max(lo, Math.round(v))) : fb;
const clamp = (v: number, lo: number, hi: number) => Math.min(hi, Math.max(lo, v));
/** Lock slot of a track control: Level, Pan, Drive, then the track's sound params (contract). -1: not lockable. */
const slotOf = (t: number, suffix: string) => {
  const i = ['level', 'pan', 'drive'].indexOf(suffix);
  if (i >= 0) return i;
  const s = TRACKS[t].sound.indexOf(suffix);
  return s >= 0 ? 3 + s : -1;
};
/** Triangle locked to the beat, as the kernel's `Machine::lfo_value`: 0 at phase 0, +1 a quarter in. */
const tri = (phase: number) => { const x = phase - Math.floor(phase); return x < 0.25 ? 4 * x : x < 0.75 ? 2 - 4 * x : 4 * x - 4; };

/** Read the `pattern` slot as the engine would (missing keys take defaults, out-of-range values clamp). */
export function parsePattern(value: unknown): Track[] {
  const slot = value && typeof value === 'object' && !Array.isArray(value) ? value as Record<string, unknown> : undefined;
  return TRACKS.map(({ id }) => {
    const sp = slot?.[`speed_${id}`];
    const speed = typeof sp === 'string' ? SPEEDS.indexOf(sp) : int(sp, 0, 3, 1);
    const rows = Array.isArray(slot?.[`steps_${id}`]) ? slot![`steps_${id}`] as unknown[] : [];
    const steps = Array.from({ length: MAX_STEPS }, (_, i) => {
      const s = blank(), r = rows[i];
      if (!r || typeof r !== 'object') return s;
      const o = r as Record<string, unknown>;
      s.on = o.on === true; s.accent = o.accent === true;
      s.probability = int(o.probability, 0, 100, 100);
      s.ratchet = int(o.ratchet, 1, 4, 1);
      const c = o.condition;
      s.condition = typeof c === 'string' ? Math.max(0, CONDS.findIndex(x => x.id === c)) : int(c, 0, 8, 0);
      s.nudge = int(o.nudge, -50, 50, 0);
      s.mask = int(o.lock_mask, 0, 255, 0);
      const locks = Array.isArray(o.locks) ? o.locks as unknown[] : [];
      s.locks = s.locks.map((_, k) => typeof locks[k] === 'number' && Number.isFinite(locks[k]) ? locks[k] as number : 0);
      return s;
    });
    return { length: int(slot?.[`length_${id}`], 1, MAX_STEPS, 16), speed: speed < 0 ? 1 : speed, steps };
  });
}

/** The complete slot value: every track's length, speed and its rows up to the last non-empty step. */
export function writePattern(tracks: Track[]): Record<string, unknown> {
  const out: Record<string, unknown> = {};
  tracks.forEach((tr, t) => {
    const id = TRACKS[t].id;
    let last = -1;
    tr.steps.forEach((s, i) => { if (!isBlank(s)) last = i; });
    out[`length_${id}`] = tr.length;
    out[`speed_${id}`] = SPEEDS[tr.speed];
    out[`steps_${id}`] = tr.steps.slice(0, last + 1).map(s => {
      const r: Record<string, unknown> = { on: s.on };
      if (s.accent) r.accent = true;
      if (s.probability !== 100) r.probability = s.probability;
      if (s.ratchet !== 1) r.ratchet = s.ratchet;
      if (s.condition) r.condition = CONDS[s.condition].id;
      if (s.nudge) r.nudge = s.nudge;
      if (s.mask) { r.lock_mask = s.mask; r.locks = s.locks.map((v, k) => (s.mask >> k) & 1 ? v : 0); }
      return r;
    });
  });
  return out;
}

interface Bound { knob: Knob; t: number; suffix: string; pid: string }
interface Row {
  row: HTMLElement; led: HTMLElement; mute: HTMLButtonElement; lfo: HTMLButtonElement; lfoText: HTMLElement; lfoBar: HTMLElement;
  cells: HTMLElement[]; len: HTMLElement; spd: HTMLElement;
}

export class DrumPane {
  readonly root = el('div', 'drm-pane');
  private readonly id: number;
  private tracks: Track[];
  private sel = 0;
  private step: { t: number; i: number } | null = null;
  private page = 0;
  private readonly bound: Bound[] = [];
  private readonly strips: HTMLElement[] = [];
  private readonly lfoGroups: HTMLElement[] = [];
  private readonly mixSegs: HTMLButtonElement[][] = [];
  private readonly previews: { tri: SVGPathElement; dot: SVGCircleElement }[] = [];
  private readonly rows: Row[] = [];
  private readonly pages: HTMLButtonElement[] = [];
  private readonly pos = el('span', 'drm-pos', '–');
  private readonly screen = el('div', 'drm-screen');
  private readonly stepbar = el('div', 'drm-stepbar');
  private touched: Bound | null = null;
  private written = '';
  private writeTimer = 0;
  private barTimer = 0;
  /** Live state from readouts: step playing (1-based, 0 none), hit counters, LFO values, beat. */
  private live = { steps: new Array<number>(8).fill(0), hits: new Array<number>(8).fill(-1), lfo: new Array<number>(8).fill(0), beat: -1, at: 0 };
  private readonly fired = new Array<number>(8).fill(0);
  private readonly unbind: (() => void)[] = [];

  constructor(private readonly c: PaneContext) {
    this.id = c.moduleId;
    this.root.dataset.testid = `drm-${this.id}`;
    this.root.dataset.ownsKeys = ''; // Delete or Backspace inside the pane never deletes the module
    const accent = typeof c.options.accent === 'string' && ACCENTS.includes(c.options.accent) ? c.options.accent : 'standard';
    this.root.style.setProperty('--drm-ax', `var(--accent-${accent})`);
    this.tracks = parsePattern(c.data?.get(this.id, 'pattern'));
    this.written = JSON.stringify(writePattern(this.tracks));
    if (!c.data) this.root.classList.add('readonly');

    this.root.append(this.buildTop(), this.buildStrips(), this.buildHead(), this.buildGrid(), this.stepbar);
    this.selectTrack(0);
    this.paintPages();

    this.unbind.push(c.ticker.bind(this.id, t => this.onTelemetry(t)));
    this.unbind.push(c.doc.on(e => {
      if (e.t !== 'config' || e.id !== this.id) return;
      // Our own write comes back identical; anything else (a refusal restoring the document) reloads.
      const next = parsePattern(c.data?.get(this.id, 'pattern'));
      const json = JSON.stringify(writePattern(next));
      if (json === this.written) return;
      this.tracks = next; this.written = json;
      if (this.step && this.step.i >= MAX_STEPS) this.step = null;
      this.paintAll();
    }));
    const keys = (e: KeyboardEvent) => {
      if (e.key !== 'Escape' || !this.step || !this.root.isConnected) return;
      const tag = (e.target as HTMLElement | null)?.tagName;
      if (tag === 'INPUT' || tag === 'SELECT' || tag === 'TEXTAREA') return;
      this.selectStep(null);
    };
    window.addEventListener('keydown', keys, true);
    this.unbind.push(() => window.removeEventListener('keydown', keys, true));
    this.root.addEventListener('contextmenu', e => {
      // Right-click on a step selects it (below); elsewhere in the grid it does nothing either.
      if ((e.target as HTMLElement).closest('.drm-cells')) e.preventDefault();
    });
  }

  destroy(): void {
    this.flushWrite();
    clearTimeout(this.barTimer);
    for (const u of this.unbind) u();
    for (const b of this.bound) b.knob.destroy();
  }

  /** A parameter changed outside the pane (undo, preset, MIDI): repaint what shows it. */
  refresh(): void {
    for (const b of this.bound) if (b.t < 0 || b.t === this.sel || b.suffix === 'level' || b.suffix === 'pan') b.knob.refresh();
    this.paintLocks();
    this.paintRows();
    this.paintStrip();
  }

  // ---- building -------------------------------------------------------

  private knob(t: number, suffix: string, tier: 'M' | 'S' | 'XS', bare = false): Knob | null {
    const pid = t < 0 ? suffix : `${TRACKS[t].id}_${suffix}`;
    const k = this.c.knob(pid, tier, LABEL[suffix] ?? this.c.param(pid)?.name,
      { size: tier === 'M' ? M_SIZE : undefined, bare });
    if (!k) return null;
    const b: Bound = { knob: k, t, suffix, pid };
    k.onTouch = () => { this.touched = b; this.paintScreen(); };
    this.bound.push(b);
    return k;
  }

  private buildTop(): HTMLElement {
    const top = el('div', 'drm-top');
    this.pos.dataset.testid = `drm-pos-${this.id}`;
    this.pos.title = 'Position (bar.beat)';
    this.screen.dataset.testid = `drm-screen-${this.id}`;
    const globals = el('div', 'drm-globals');
    const names: Record<string, string> = { level: 'Level', accent: 'Accent', clock_ppq: 'PPQ', seed: 'Seed' };
    for (const pid of ['level', 'accent', 'clock_ppq', 'seed']) {
      const k = this.c.knob(pid, 'XS', names[pid]);
      if (!k) continue;
      const b: Bound = { knob: k, t: -1, suffix: pid, pid };
      k.onTouch = () => { this.touched = b; this.paintScreen(); };
      this.bound.push(b);
      globals.append(k.root);
    }
    top.append(this.pos, this.screen, globals);
    return top;
  }

  private buildStrips(): HTMLElement {
    const wrap = el('div', 'drm-strips');
    TRACKS.forEach((tr, t) => {
      const strip = el('div', 'drm-strip');
      strip.dataset.testid = `drm-strip-${this.id}-${tr.id}`;
      const ident = el('div', 'drm-ident');
      ident.append(el('div', 'drm-code', tr.code), el('div', 'drm-name', tr.name));
      strip.append(ident);
      const group = (label: string, cls = '') => {
        const g = el('div', `drm-grp ${cls}`.trim());
        const row = el('div', 'drm-grp-row');
        g.append(el('div', 'drm-lbl', label), row);
        strip.append(g);
        return { g, row };
      };
      const voice = group('Voice');
      for (const s of tr.sound) { const k = this.knob(t, s, MAIN.has(s) ? 'M' : 'S'); if (k) voice.row.append(k.root); }
      const amp = group('Amp');
      const drive = this.knob(t, 'drive', 'S');
      if (drive) amp.row.append(drive.root);
      const hit = group('Hit · Out', 'drm-nolock');
      for (const s of ['random', 'swing']) { const k = this.knob(t, s, 'S'); if (k) hit.row.append(k.root); }
      const mix = el('div', 'drm-mini');
      mix.title = 'Auto: leave Mix when this track’s own out has a cable';
      const seg = el('div', 'drm-seg');
      const segs = ['Auto', 'On', 'Off'].map((label, v) => {
        const b = el('button', '', label) as HTMLButtonElement;
        b.type = 'button';
        b.dataset.testid = `drm-mix-${this.id}-${tr.id}-${v}`;
        b.addEventListener('click', () => { this.c.setValue(`${tr.id}_mix`, v, true); this.paintStrip(); });
        seg.append(b);
        return b;
      });
      this.mixSegs[t] = segs;
      mix.append(el('div', 'drm-lbl', 'Mix'), seg);
      hit.row.append(mix);
      const lfo = group('LFO', 'drm-nolock');
      this.lfoGroups[t] = lfo.g;
      for (const s of ['lfo_rate', 'lfo_depth', 'lfo_dest']) { const k = this.knob(t, s, 'S'); if (k) lfo.row.append(k.root); }
      const svg = svgEl('svg', { class: 'drm-lfow', viewBox: '0 0 64 30', width: '64', height: '30' });
      const triP = svgEl('path', { class: 'tri' });
      const dot = svgEl('circle', { class: 'ph', r: '2.2', cx: '0', cy: '15' });
      svg.append(svgEl('line', { x1: '0', x2: '64', y1: '15', y2: '15', class: 'base' }), triP, dot);
      this.previews[t] = { tri: triP, dot };
      lfo.row.append(svg);
      this.strips.push(strip);
      wrap.append(strip);
    });
    return wrap;
  }

  private buildHead(): HTMLElement {
    const head = el('div', 'drm-colhead');
    const lab = (text: string, w: number) => { const s = el('span', 'drm-lbl drm-col', text); s.style.width = `${w}px`; return s; };
    const spacer = el('span'); spacer.style.width = '44px';
    const pages = el('div', 'drm-pages');
    for (let p = 0; p < 4; p++) {
      const b = el('button', 'drm-btn', `${p * PAGE + 1}–${p * PAGE + PAGE}`) as HTMLButtonElement;
      b.type = 'button';
      b.dataset.testid = `drm-page-${this.id}-${p}`;
      b.addEventListener('click', () => { this.page = p; this.paintPages(); this.paintGrid(); });
      this.pages.push(b);
      pages.append(b);
    }
    const sep = el('span', 'drm-sep'); sep.style.visibility = 'hidden';
    const len = lab('Len', 28); len.style.textAlign = 'right';
    head.append(spacer, lab('Lvl', 30), lab('Pan', 30), lab('M', 17), lab('LFO', 40), sep, pages, el('span', 'drm-fill'), len);
    return head;
  }

  private buildGrid(): HTMLElement {
    const grid = el('div', 'drm-grid');
    TRACKS.forEach((tr, t) => {
      const row = el('div', 'drm-row');
      row.dataset.testid = `drm-row-${this.id}-${tr.id}`;
      const tb = el('button', 'drm-tb') as HTMLButtonElement;
      tb.type = 'button';
      tb.dataset.testid = `drm-track-${this.id}-${tr.id}`;
      tb.title = tr.name;
      const led = el('span', 'drm-led');
      tb.append(led, el('span', 'drm-tc', tr.code));
      tb.addEventListener('click', () => this.selectTrack(t));
      const mix = el('div', 'drm-mix');
      for (const s of ['level', 'pan']) { const k = this.knob(t, s, 'XS', true); if (k) mix.append(k.root); }
      const mute = el('button', 'drm-mute', 'M') as HTMLButtonElement;
      mute.type = 'button';
      mute.title = `Mute ${tr.name}`;
      mute.dataset.testid = `drm-mute-${this.id}-${tr.id}`;
      mute.addEventListener('click', () => {
        this.c.setValue(`${tr.id}_mute`, this.c.getValue(`${tr.id}_mute`) >= 0.5 ? 0 : 1, true);
        this.paintRows();
      });
      const lfo = el('button', 'drm-lfo') as HTMLButtonElement;
      lfo.type = 'button';
      lfo.dataset.testid = `drm-lfo-${this.id}-${tr.id}`;
      const lfoText = el('span'), lfoBar = el('i');
      lfo.append(lfoText, lfoBar);
      lfo.addEventListener('click', () => {
        this.selectTrack(t);
        const g = this.lfoGroups[t];
        g.classList.remove('flash'); void g.offsetWidth; g.classList.add('flash');
        setTimeout(() => g.classList.remove('flash'), 700);
      });
      mix.append(mute, lfo);
      const cells = el('div', 'drm-cells'), list: HTMLElement[] = [];
      for (let q = 0; q < 4; q++) {
        const cg = el('div', 'drm-cg');
        for (let j = 0; j < 4; j++) {
          const k = q * 4 + j, cell = el('div', 'drm-cell');
          cell.dataset.testid = `drm-cell-${this.id}-${tr.id}-${k}`;
          cell.append(el('div', 'pf'), el('div', 'rt'), el('span', 'ck'), el('i', 'nd'));
          this.bindCell(cell, t, k);
          cg.append(cell); list.push(cell);
        }
        cells.append(cg);
      }
      const ls = el('div', 'drm-ls');
      const len = el('span', 'drm-num'), spd = el('span', 'drm-num s');
      len.dataset.testid = `drm-len-${this.id}-${tr.id}`;
      spd.dataset.testid = `drm-speed-${this.id}-${tr.id}`;
      len.title = 'Length 1..64 (drag up or down)';
      spd.title = 'Speed 1/8, 1/16, 1/32, 1/16T (drag up or down)';
      this.dragNum(len, () => this.tracks[t].length, v => { this.tracks[t].length = v; }, 1, MAX_STEPS, 6);
      this.dragNum(spd, () => this.tracks[t].speed, v => { this.tracks[t].speed = v; }, 0, 3, 18);
      ls.append(len, spd);
      row.append(tb, mix, el('span', 'drm-sep'), cells, ls);
      grid.append(row);
      this.rows.push({ row, led, mute, lfo, lfoText, lfoBar, cells: list, len, spd });
    });
    return grid;
  }

  private dragNum(node: HTMLElement, get: () => number, set: (v: number) => void, lo: number, hi: number, px: number): void {
    node.addEventListener('pointerdown', e => {
      if (e.button !== 0 || !this.c.data) return;
      e.preventDefault(); e.stopPropagation();
      node.setPointerCapture(e.pointerId);
      const y0 = e.clientY, v0 = get();
      const move = (ev: PointerEvent) => {
        const v = clamp(Math.round(v0 + (y0 - ev.clientY) / px), lo, hi);
        if (v === get()) return;
        set(v);
        this.paintRows(); this.paintPages(); this.paintGrid(); this.paintLocks();
        this.scheduleWrite(false);
      };
      const up = () => {
        node.removeEventListener('pointermove', move);
        node.removeEventListener('pointerup', up);
        node.removeEventListener('pointercancel', up);
        this.scheduleWrite(true);
      };
      node.addEventListener('pointermove', move);
      node.addEventListener('pointerup', up);
      node.addEventListener('pointercancel', up);
    });
  }

  private bindCell(cell: HTMLElement, t: number, k: number): void {
    let timer = 0, held = false, down = false;
    const index = () => this.page * PAGE + k;
    const cancel = () => { clearTimeout(timer); timer = 0; cell.classList.remove('hold'); };
    cell.addEventListener('pointerdown', e => {
      if (e.button !== 0) return;
      e.stopPropagation();
      held = false; down = true;
      if (index() >= this.tracks[t].length) return;
      cell.classList.add('hold');
      timer = window.setTimeout(() => { held = true; cell.classList.remove('hold'); this.selectStep({ t, i: index() }); }, HOLD_MS);
    });
    cell.addEventListener('pointerleave', cancel);
    cell.addEventListener('pointercancel', () => { cancel(); down = false; });
    cell.addEventListener('pointerup', e => {
      if (e.button !== 0 || !down) return;
      down = false;
      cancel();
      if (held) return;
      const i = index();
      if (i >= this.tracks[t].length) return;
      if (e.shiftKey) { this.selectStep({ t, i }); return; }
      if (this.step && this.step.t === t && this.step.i === i) { this.selectStep(null); return; }
      if (!this.c.data) return;
      const st = this.tracks[t].steps[i];
      if (e.altKey) { st.accent = !st.accent; st.on = true; }
      else st.on = !st.on;
      if (this.sel !== t) this.selectTrack(t);
      this.paintGrid(); this.paintStepBarSoon();
      this.scheduleWrite(true);
    });
    cell.addEventListener('contextmenu', e => {
      e.preventDefault(); e.stopPropagation();
      if (index() < this.tracks[t].length) this.selectStep({ t, i: index() });
    });
  }

  // ---- selection ------------------------------------------------------

  private selectTrack(t: number): void {
    this.sel = t;
    if (this.step && this.step.t !== t) this.leaveStepEdit();
    this.touched = null;
    this.strips.forEach((s, i) => { s.hidden = i !== t; });
    for (const b of this.bound) if (b.t === t) b.knob.refresh();
    this.paintStrip(); this.paintRows(); this.paintGrid(); this.paintLocks(); this.paintScreen(); this.buildStepBar();
  }

  private selectStep(s: { t: number; i: number } | null): void {
    if (!s) { this.leaveStepEdit(); this.paintAll(); return; }
    if (this.step) this.leaveStepEdit();
    this.step = s;
    if (this.sel !== s.t) {
      this.sel = s.t;
      this.strips.forEach((st, i) => { st.hidden = i !== s.t; });
      this.touched = null;
    }
    this.root.classList.add('lockmode');
    for (const b of this.bound) {
      const slot = b.t === s.t ? slotOf(b.t, b.suffix) : -1;
      if (slot < 0) continue;
      b.knob.root.classList.add('drm-lockable');
      b.knob.redirect(this.lockRedirect(b, slot));
    }
    this.paintAll();
  }

  private leaveStepEdit(): void {
    if (!this.step) return;
    this.step = null;
    this.root.classList.remove('lockmode');
    for (const b of this.bound) {
      if (!b.knob.root.classList.contains('drm-lockable')) continue;
      b.knob.root.classList.remove('drm-lockable', 'drm-locked');
      b.knob.setGhost(null);
      b.knob.redirect(null);
    }
  }

  /** While a step is held, a lockable knob reads and writes that step's lock, never the track value. */
  private lockRedirect(b: Bound, slot: number): KnobRedirect {
    const at = () => this.step ? this.tracks[this.step.t].steps[this.step.i] : null;
    const range = (v: number) => {
      const p = this.c.param(b.pid);
      return p ? clamp(v, p.minimum, p.maximum) : v;
    };
    return {
      get: () => {
        const st = at();
        return st && (st.mask >> slot) & 1 ? st.locks[slot] : this.c.getValue(b.pid);
      },
      set: (v, commit) => {
        const st = at();
        if (!st || !this.c.data) return;
        st.mask |= 1 << slot;
        st.locks[slot] = range(v);
        this.paintLockOf(b, slot); this.paintGrid(); this.paintScreen();
        if (commit) this.buildStepBar();
        this.scheduleWrite(commit);
      },
      reset: () => {
        const st = at();
        if (!st || !this.c.data) return;
        if ((st.mask >> slot) & 1) {
          st.mask &= ~(1 << slot);
          this.paintLockOf(b, slot); this.paintGrid(); this.buildStepBar();
          this.scheduleWrite(true);
        }
      },
    };
  }

  // ---- writing --------------------------------------------------------

  private scheduleWrite(now: boolean): void {
    if (now) { this.flushWrite(); return; }
    if (!this.writeTimer) this.writeTimer = window.setTimeout(() => this.flushWrite(), WRITE_MS);
  }

  private flushWrite(): void {
    clearTimeout(this.writeTimer);
    this.writeTimer = 0;
    if (!this.c.data) return;
    const value = writePattern(this.tracks);
    const json = JSON.stringify(value);
    if (json === this.written) return;
    this.written = json;
    void this.c.data.set(this.id, 'pattern', value);
  }

  // ---- painting -------------------------------------------------------

  private paintAll(): void {
    for (const b of this.bound) if (b.t === this.sel || b.t < 0 || b.suffix === 'level' || b.suffix === 'pan') b.knob.refresh();
    this.paintStrip(); this.paintRows(); this.paintPages(); this.paintGrid(); this.paintLocks(); this.paintScreen(); this.buildStepBar();
  }

  private paintStrip(): void {
    const t = this.sel, id = TRACKS[t].id;
    const mixV = Math.round(this.c.getValue(`${id}_mix`));
    this.mixSegs[t]?.forEach((b, v) => b.classList.toggle('on', v === mixV));
    // LFO preview: one bar, or one whole cycle when that is longer, at the current depth.
    const depth = this.c.getValue(`${id}_lfo_depth`), per = LFO_BEATS[Math.round(this.c.getValue(`${id}_lfo_rate`))] ?? 4;
    const win = Math.max(4, per);
    let d = '';
    for (let i = 0; i <= 48; i++) {
      const y = 15 - tri((i / 48) * win / per) * depth * 13;
      d += `${i ? 'L' : 'M'}${((i / 48) * 64).toFixed(1)} ${y.toFixed(1)}`;
    }
    this.previews[t].tri.setAttribute('d', d);
    this.paintPreviewDot();
  }

  private paintPreviewDot(): void {
    const t = this.sel, id = TRACKS[t].id, { dot } = this.previews[t];
    const playing = this.live.steps.some(s => s > 0) && this.live.beat >= 0;
    dot.style.opacity = playing ? '1' : '0';
    if (!playing) return;
    const depth = this.c.getValue(`${id}_lfo_depth`), per = LFO_BEATS[Math.round(this.c.getValue(`${id}_lfo_rate`))] ?? 4;
    const win = Math.max(4, per), x = (this.live.beat % win) / win;
    dot.setAttribute('cx', (x * 64).toFixed(1));
    dot.setAttribute('cy', (15 - tri(this.live.beat / per) * depth * 13).toFixed(1));
  }

  private paintRows(): void {
    this.rows.forEach((r, t) => {
      const id = TRACKS[t].id;
      r.row.classList.toggle('sel', t === this.sel);
      r.mute.classList.toggle('on', this.c.getValue(`${id}_mute`) >= 0.5);
      r.mute.setAttribute('aria-pressed', String(this.c.getValue(`${id}_mute`) >= 0.5));
      const depth = this.c.getValue(`${id}_lfo_depth`), dest = Math.round(this.c.getValue(`${id}_lfo_dest`));
      const active = Math.abs(depth) > 0.005;
      r.lfo.classList.toggle('act', active);
      r.lfoText.textContent = active ? DEST_SHORT[dest] ?? 'LFO' : 'LFO';
      const rate = this.c.param(`${id}_lfo_rate`)?.choices?.find(ch => ch.value === Math.round(this.c.getValue(`${id}_lfo_rate`)))?.label ?? '';
      r.lfo.title = `LFO ${rate} → ${this.c.param(`${id}_lfo_dest`)?.choices?.[dest]?.label ?? ''}, depth ${Math.round(depth * 100)}%`;
      const tr = this.tracks[t];
      r.len.textContent = String(tr.length);
      r.spd.textContent = SPEEDS[tr.speed];
    });
    this.paintLfoBars();
  }

  private paintLfoBars(): void {
    this.rows.forEach((r, t) => {
      const v = this.live.lfo[t];
      r.lfoBar.style.left = `${50 + Math.min(0, v) * 45}%`;
      r.lfoBar.style.width = `${Math.abs(v) * 45}%`;
    });
  }

  private paintPages(): void {
    const n = Math.ceil(Math.max(...this.tracks.map(x => x.length)) / PAGE);
    if (this.page >= n) this.page = n - 1;
    this.pages.forEach((b, p) => {
      b.classList.toggle('on', p === this.page);
      b.disabled = p >= n;
    });
    this.paintPageDot();
  }

  private paintPageDot(): void {
    const s = this.live.steps[this.sel];
    this.pages.forEach((b, p) => b.classList.toggle('ph', s > 0 && Math.floor((s - 1) / PAGE) === p));
  }

  private paintGrid(): void {
    this.rows.forEach((r, t) => {
      const tr = this.tracks[t], code = TRACKS[t].code;
      r.cells.forEach((cell, k) => {
        const i = this.page * PAGE + k, st = tr.steps[i], out = i >= tr.length;
        const cl = cell.classList;
        cl.toggle('out', out); cl.toggle('on', st.on); cl.toggle('acc', st.on && st.accent);
        cl.toggle('part', st.on && st.probability < 100); cl.toggle('cond', st.condition > 0);
        cl.toggle('lk', st.mask !== 0);
        cl.toggle('sel', !!this.step && this.step.t === t && this.step.i === i);
        cell.style.setProperty('--p', String(st.probability));
        const rt = cell.children[1] as HTMLElement, ck = cell.children[2] as HTMLElement, nd = cell.children[3] as HTMLElement;
        const dots = st.on && st.ratchet > 1 ? st.ratchet : 0;
        if (rt.childElementCount !== dots) rt.replaceChildren(...Array.from({ length: dots }, () => el('i')));
        ck.textContent = CONDS[st.condition].short;
        nd.style.display = st.nudge ? '' : 'none';
        if (st.nudge) nd.style.left = `calc(50% + ${(st.nudge / 100) * 11}px)`;
        cell.dataset.on = String(st.on);
        cell.title = out ? 'Beyond this track’s length'
          : `${code} ${i + 1}${st.on ? '' : ' (off)'} · prob ${st.probability}% · ×${st.ratchet} · ${CONDS[st.condition].name}${st.nudge ? ` · nudge ${st.nudge}%` : ''}`
            + ' · click: on/off, hold or Shift-click: edit, Alt-click: accent';
      });
    });
    this.paintPlayheads();
  }

  private paintPlayheads(): void {
    const now = performance.now();
    this.rows.forEach((r, t) => {
      const s = this.live.steps[t] - 1;
      r.cells.forEach((cell, k) => {
        const i = this.page * PAGE + k;
        cell.classList.toggle('play', i === s);
        cell.classList.toggle('fire', i === s && now - this.fired[t] < 110);
      });
    });
  }

  /** Lock marks on the knobs: rust while locked on the held step, a rust dot when any step locks it. */
  private paintLocks(): void {
    for (const b of this.bound) {
      if (b.t < 0) continue;
      const slot = slotOf(b.t, b.suffix);
      if (slot < 0) continue;
      if (this.step && this.step.t === b.t) this.paintLockOf(b, slot);
      else {
        const tr = this.tracks[b.t];
        b.knob.root.classList.toggle('drm-has-locks', tr.steps.some((s, i) => i < tr.length && (s.mask >> slot) & 1));
      }
    }
  }

  private paintLockOf(b: Bound, slot: number): void {
    const st = this.step ? this.tracks[this.step.t].steps[this.step.i] : null;
    const locked = !!st && ((st.mask >> slot) & 1) === 1;
    b.knob.root.classList.toggle('drm-locked', locked);
    b.knob.root.classList.remove('drm-has-locks');
    b.knob.setGhost(locked ? this.c.getValue(b.pid) : null);
    b.knob.refresh();
  }

  private paintScreen(): void {
    const tr = TRACKS[this.sel];
    const kids: HTMLElement[] = [el('b', '', tr.code), el('span', '', tr.name)];
    if (this.step) kids.push(el('span', 'rust', `· step ${this.step.i + 1} · locking`));
    let locked = false;
    const b = this.touched;
    if (b && b.knob.root.isConnected) {
      const p = this.c.param(b.pid);
      const slot = b.t >= 0 ? slotOf(b.t, b.suffix) : -1;
      locked = !!this.step && this.step.t === b.t && slot >= 0 && ((this.tracks[b.t].steps[this.step.i].mask >> slot) & 1) === 1;
      const who = b.t >= 0 ? `${TRACKS[b.t].code} ${LABEL[b.suffix] ?? b.suffix}` : p?.name ?? b.pid;
      kids.push(el('span', '', '·'), el('span', '', who),
        el('span', 'v', `${p ? knobText(p, b.knob.value()) : ''}${locked ? ' (lock)' : ''}`));
    }
    this.screen.replaceChildren(...kids);
    this.screen.classList.toggle('lk', locked);
  }

  private paintStepBarSoon(): void {
    clearTimeout(this.barTimer);
    this.barTimer = window.setTimeout(() => this.buildStepBar(), 0);
  }

  private buildStepBar(): void {
    const bar = this.stepbar;
    bar.replaceChildren();
    bar.dataset.testid = `drm-stepbar-${this.id}`;
    if (!this.step) {
      bar.append(el('div', 'drm-hint', 'Hold a step (or Shift-click / right-click) to edit it. Then turn a Voice knob, Drive, or that row’s Level/Pan to lock the value to the step.'));
      return;
    }
    const { t, i } = this.step, st = this.tracks[t].steps[i], id = this.id;
    const write = () => { this.paintGrid(); this.buildStepBar(); this.scheduleWrite(true); };
    const head = el('div', 'drm-sid', `${TRACKS[t].code} ${String(i + 1).padStart(2, '0')}`);
    head.append(el('small', '', st.on ? 'step on' : 'off (lock only)'));
    head.dataset.testid = `drm-step-id-${id}`;
    bar.append(head);
    const field = (label: string, ...kids: HTMLElement[]) => {
      const f = el('div', 'drm-f');
      f.append(el('div', 'drm-lbl', label), ...kids);
      bar.append(f);
    };
    const button = (text: string, on: boolean, testid: string, click: () => void) => {
      const b = el('button', `drm-btn ln${on ? ' on' : ''}`, text) as HTMLButtonElement;
      b.type = 'button'; b.dataset.testid = testid;
      b.addEventListener('click', click);
      return b;
    };
    field('Trig', button(st.on ? 'On' : 'Off', st.on, `drm-step-on-${id}`, () => { st.on = !st.on; write(); }));
    field(' ', button('Accent', st.accent, `drm-step-accent-${id}`, () => { st.accent = !st.accent; write(); }));
    bar.append(this.stepKnob('step_prob', 'Prob %', 0, 100, 100, '', () => st.probability, v => { st.probability = Math.round(v); }));
    const rs = el('div', 'drm-seg');
    for (let n = 1; n <= 4; n++) {
      const b = el('button', st.ratchet === n ? 'on' : '', `×${n}`) as HTMLButtonElement;
      b.type = 'button'; b.dataset.testid = `drm-step-ratchet-${id}-${n}`;
      b.addEventListener('click', () => { st.ratchet = n; write(); });
      rs.append(b);
    }
    field('Ratchet', rs);
    const cond = el('select', 'drm-dsel') as HTMLSelectElement;
    cond.dataset.testid = `drm-step-cond-${id}`;
    cond.setAttribute('aria-label', 'Condition');
    CONDS.forEach((cd, k) => {
      const o = el('option', '', cd.name) as HTMLOptionElement;
      o.value = String(k); o.selected = k === st.condition;
      cond.append(o);
    });
    cond.addEventListener('change', () => { st.condition = Number(cond.value); this.paintGrid(); this.scheduleWrite(true); });
    field('Cond', cond);
    bar.append(this.stepKnob('step_nudge', 'Nudge', -50, 50, 0, '', () => st.nudge, v => { st.nudge = Math.round(v); }));
    const chips = el('div', 'drm-chips');
    chips.dataset.testid = `drm-step-locks-${id}`;
    const slots = ['level', 'pan', 'drive', ...TRACKS[t].sound];
    slots.forEach((suffix, slot) => {
      if (!((st.mask >> slot) & 1)) return;
      const p = this.c.param(`${TRACKS[t].id}_${suffix}`);
      const chip = el('span', 'drm-chip', `${LABEL[suffix] ?? suffix} ${p ? knobText(p, st.locks[slot]) : st.locks[slot]}`);
      const x = el('button', '', '×') as HTMLButtonElement;
      x.type = 'button'; x.title = 'Clear this lock';
      x.dataset.testid = `drm-step-unlock-${id}-${suffix}`;
      x.addEventListener('click', () => { st.mask &= ~(1 << slot); this.paintLocks(); write(); });
      chip.append(x);
      chips.append(chip);
    });
    if (!st.mask) chips.append(el('span', 'drm-lbl', 'no locks yet'));
    field('Locks', chips);
    bar.append(el('span', 'drm-fill'));
    field(' ', button('Clear locks', false, `drm-step-clear-${id}`, () => { st.mask = 0; this.paintLocks(); write(); }));
    field(' ', button('Done', false, `drm-step-done-${id}`, () => this.selectStep(null)));
  }

  /** An XS knob for a step value (pattern data, so not a parameter: no mapping, no modulation). */
  private stepKnob(pid: string, name: string, min: number, max: number, def: number, unit: string,
    get: () => number, set: (v: number) => void): HTMLElement {
    const param: ModuleParam = { id: pid, name, minimum: min, maximum: max, default: def, unit, taper: 'linear', step: 1, decimals: 0, modulatable: false };
    const k = new Knob({
      param, moduleId: this.id, tier: 'XS', ticker: this.c.ticker,
      getValue: get,
      setValue: (v, commit) => {
        set(v); this.paintGrid();
        if (commit) this.scheduleWrite(true); else this.scheduleWrite(false);
      },
      getMods: () => [], describeSource: () => '', sourceValue: () => 0, cableColor: () => '',
    });
    k.root.classList.add('drm-stepknob');
    // The bar rebuilds after each change; the knob it replaces stops listening.
    const obs = new MutationObserver(() => { if (!k.root.isConnected) { k.destroy(); obs.disconnect(); } });
    obs.observe(this.stepbar, { childList: true });
    return k.root;
  }

  // ---- live -----------------------------------------------------------

  private onTelemetry(t: Telemetry): void {
    const r = t.readouts?.[this.id];
    if (!r) return;
    const now = performance.now();
    let beatWhole = 0, beatFrac = 0, any = false;
    TRACKS.forEach((tr, i) => {
      const raw = r[tr.id];
      if (typeof raw !== 'number' || !Number.isFinite(raw)) return;
      any = true;
      const v = Math.round(raw) >>> 0;
      const step = v & 127, hits = (v >>> 7) & 7, lfo = (((v >>> 10) & 255) / 127) - 1, hi = (v >>> 18) & 63;
      if (i === 0) beatWhole |= hi;
      if (i === 1) beatWhole |= hi << 6;
      if (i === 2) beatFrac = hi / 64;
      if (this.live.hits[i] >= 0 && hits !== this.live.hits[i]) {
        this.fired[i] = now;
        const led = this.rows[i].led;
        led.classList.add('hit');
        setTimeout(() => led.classList.remove('hit'), 90);
      }
      this.live.hits[i] = hits;
      this.live.steps[i] = step;
      this.live.lfo[i] = clamp(lfo, -1, 1);
    });
    if (!any) return;
    this.live.beat = beatWhole + beatFrac;
    const b = Math.floor(this.live.beat);
    const text = this.live.steps.some(s => s > 0) ? `${Math.floor(b / 4) + 1}.${(b % 4) + 1}` : '–';
    if (this.pos.textContent !== text) this.pos.textContent = text;
    this.paintPlayheads();
    this.paintLfoBars();
    this.paintPageDot();
    this.paintPreviewDot();
  }
}
