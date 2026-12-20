// SPDX-License-Identifier: GPL-3.0-only
import { el } from '../../app/dom';
import type { Telemetry } from '../../engine/EngineClient';
import type { Pane, PaneContext } from '../panes';
import { SPEEDS } from './SequencerPane';
import './generator.css';

/** Style chips by group: [label, first style index, count] (the enum order of `style`, see the module's README). */
export const GROUPS: readonly [string, number, number][] = [
  ['House & disco', 0, 4], ['Techno', 4, 4], ['UK & breaks', 8, 5], ['Africa', 13, 4],
  ['Latin & Caribbean', 17, 7], ['Arabic & 12/8', 24, 5], ['Euclid', 29, 1],
];
const LANES = 4, CHUNK = 16, MAX_STEPS = 64, MAX_SEED = 9999;

/** One preview cell: `level` 0 rest, 1 tie, 2-4 soft/mid/loud, +3 when the step has a chance or condition. */
export interface Cell { level: number; cond: boolean; pitch: number }

/** The 16 cells of one page from the readouts `d1`..`d6` (9 bits each, packed little end first, 24 bits per readout). */
export function decodePage(words: readonly number[]): Cell[] {
  return Array.from({ length: CHUNK }, (_, i) => {
    let code = 0;
    for (let b = 0; b < 9; b++) {
      const at = i * 9 + b;
      if ((Math.round(words[Math.floor(at / 24)] ?? 0) >>> (at % 24)) & 1) code |= 1 << b;
    }
    const raw = code & 7;
    return { level: raw >= 5 ? raw - 3 : raw, cond: raw >= 5, pitch: code >> 3 };
  });
}

/** The page header: lane and chunk, lane length, speed index and generation. */
export function decodeHead(v: number): { lane: number; chunk: number; length: number; speed: number; gen: number } {
  const n = Math.round(v);
  return { lane: (n >> 2) & 3, chunk: n & 3, length: ((n >> 4) & 63) + 1, speed: (n >> 10) & 7, gen: (n >> 13) & 0x7ff };
}

/** Each lane's current step from `play`, or null for every lane while stopped (all bits set). */
export function decodePlay(v: number): number[] | null {
  const n = Math.round(v);
  if (n === 0xffffff) return null;
  return Array.from({ length: LANES }, (_, l) => (n >> (6 * l)) & 63);
}

/**
 * Pattern Generator (`essentials.pattern_generator`): style chips by family, the main knobs, Roll and a
 * four-lane preview of the pattern it is sending. Everything it shows comes from the module's readouts;
 * parameters are written through the normal param path, so presets, automation and Undo work as for any knob.
 */
export class GeneratorPane implements Pane {
  readonly root = el('div', 'gen-pane');
  private readonly id: number;
  private readonly chips: HTMLButtonElement[] = [];
  private readonly nameEl = el('span', 'gen-name');
  private readonly seedEl = el('span', 'gen-seed');
  private readonly lanes: { len: number; speed: number; cells: Cell[]; seen: boolean }[] =
    Array.from({ length: LANES }, () => ({ len: 16, speed: 1, cells: Array.from({ length: MAX_STEPS }, () => ({ level: 0, cond: false, pitch: 0 })), seen: false }));
  private readonly rows: { label: HTMLElement; meta: HTMLElement; cells: HTMLElement[] }[] = [];
  private head = [-1, -1, -1, -1];
  private gen = -1;
  private dirty = true;
  private readonly off: () => void;

  constructor(private readonly c: PaneContext) {
    const id = this.id = c.moduleId;
    this.root.dataset.testid = `gen-pane-${id}`;

    // Style chips.
    const choices = c.param('style')?.choices ?? [];
    const label = (i: number) => choices.find(ch => ch.value === i)?.label ?? `Style ${i + 1}`;
    const styles = el('div', 'gen-styles');
    for (const [name, from, count] of GROUPS) {
      const g = el('div', 'gen-group');
      g.append(el('span', 'gen-lab', name));
      const row = el('div', 'gen-chips');
      for (let i = from; i < from + count; i++) {
        const b = el('button', 'gen-chip', label(i));
        b.dataset.testid = `gen-style-${id}-${i}`;
        b.dataset.style = String(i);
        b.addEventListener('click', () => c.setValue('style', i, true));
        this.chips[i] = b;
        row.append(b);
      }
      g.append(row);
      styles.append(g);
    }

    // Name line, Roll and the main knobs.
    const roll = el('button', 'gen-btn', 'Roll');
    roll.title = 'A new random seed (a different pattern, same style)';
    roll.dataset.testid = `gen-roll-${id}`;
    roll.addEventListener('click', () => c.setValue('seed', Math.floor(Math.random() * (MAX_SEED + 1)), true));
    this.nameEl.dataset.testid = `gen-name-${id}`;
    this.seedEl.dataset.testid = `gen-seed-${id}`;
    const top = el('div', 'gen-top');
    top.append(this.nameEl, el('span', 'gen-fill'), el('span', 'gen-lab', 'Seed'), this.seedEl, roll);

    const knobs = el('div', 'gen-knobs');
    for (const pid of ['density', 'mutate', 'evolve', 'fills', 'shuffle']) {
      const k = c.knob(pid, 'M');
      if (k) knobs.append(k.root);
    }

    // Preview.
    const grid = el('div', 'gen-grid');
    grid.dataset.testid = `gen-preview-${id}`;
    for (let l = 0; l < LANES; l++) {
      const row = el('div', 'gen-row');
      row.dataset.lane = String(l + 1);
      const lab = el('span', 'gen-tlabel', `T${l + 1}`);
      const meta = el('span', 'gen-meta');
      const cellsEl = el('div', 'gen-cells');
      const cells: HTMLElement[] = [];
      for (let i = 0; i < MAX_STEPS; i++) {
        const b = el('span', 'gen-cell');
        b.dataset.testid = `gen-cell-${id}-${l + 1}-${i}`;
        b.append(el('span', 'gen-bar'));
        cells.push(b);
        cellsEl.append(b);
      }
      row.append(lab, cellsEl, meta);
      this.rows[l] = { label: lab, meta, cells };
      grid.append(row);
    }

    this.root.append(styles, top, knobs, grid);
    this.off = c.ticker.bind(id, t => this.tick(t));
    this.refresh();
  }

  destroy(): void { this.off(); }

  refresh(): void {
    const style = Math.round(this.c.getValue('style'));
    this.chips.forEach((b, i) => b.setAttribute('aria-pressed', String(i === style)));
    this.nameEl.textContent = this.c.param('style')?.choices?.find(ch => ch.value === style)?.label ?? `Style ${style + 1}`;
    this.seedEl.textContent = String(Math.round(this.c.getValue('seed')));
    const lane4 = Math.round(this.c.getValue('lane4'));
    this.rows[3]!.label.title = lane4 === 1 ? 'Chord stabs' : 'Bass line';
    this.paint();
  }

  private tick(t: Telemetry): void {
    const eff = t.effective[this.id];
    const r = t.readouts?.[this.id];
    if (eff && typeof eff.style === 'number' && Number.isFinite(eff.style)) {
      const s = Math.round(eff.style);
      if (this.chips[s]?.getAttribute('aria-pressed') !== 'true') {
        this.chips.forEach((b, i) => b.setAttribute('aria-pressed', String(i === s)));
        this.nameEl.textContent = this.c.param('style')?.choices?.find(ch => ch.value === s)?.label ?? this.nameEl.textContent;
      }
    }
    if (!r) return;
    if (typeof r.page === 'number' && Number.isFinite(r.page)) {
      const h = decodeHead(r.page);
      const lane = this.lanes[h.lane]!;
      const words = [r.d1, r.d2, r.d3, r.d4, r.d5, r.d6].map(w => (typeof w === 'number' && Number.isFinite(w) ? w : 0));
      if (lane.len !== h.length || lane.speed !== h.speed || !lane.seen) { lane.len = h.length; lane.speed = h.speed; this.dirty = true; }
      lane.seen = true;
      const page = decodePage(words);
      const from = h.chunk * CHUNK;
      page.forEach((cell, i) => {
        const old = lane.cells[from + i]!;
        if (old.level !== cell.level || old.cond !== cell.cond || old.pitch !== cell.pitch) { lane.cells[from + i] = cell; this.dirty = true; }
      });
      this.gen = h.gen;
    }
    if (typeof r.play === 'number' && Number.isFinite(r.play)) {
      const p = decodePlay(r.play) ?? [-1, -1, -1, -1];
      if (p.some((v, i) => v !== this.head[i])) { this.head = p; this.dirty = true; }
    }
    if (this.dirty) this.paint();
  }

  private paint(): void {
    this.dirty = false;
    this.root.dataset.gen = String(this.gen);
    const lane4 = Math.round(this.c.getValue('lane4')) === 1 ? 'Chords' : 'Bass';
    this.lanes.forEach((lane, l) => {
      const row = this.rows[l]!;
      row.meta.textContent = lane.seen ? `${lane.len} · ${SPEEDS[lane.speed] ?? ''}` : '';
      const group = lane.len % 12 === 0 && lane.len % 16 !== 0 ? 3 : 4;
      row.cells.forEach((b, i) => {
        b.hidden = i >= lane.len;
        if (b.hidden) return;
        const cell = lane.cells[i]!;
        const alt = l < 3 && cell.level >= 2 && cell.pitch === 1;
        b.dataset.level = String(cell.level);
        b.classList.toggle('beat', i % group === 0);
        b.classList.toggle('accent', cell.level === 4);
        b.classList.toggle('alt', alt);
        b.classList.toggle('cond', cell.cond);
        b.classList.toggle('play', i === this.head[l]);
        (b.firstChild as HTMLElement).style.height = cell.level === 2 ? '38%' : cell.level === 3 ? '68%' : cell.level === 4 ? '100%' : '0';
        b.title = cell.level >= 2 ? `T${l + 1} step ${i + 1}${alt ? ' · alternate sound' : ''}${l === 3 ? ` · ${lane4} +${cell.pitch}` : ''}` : '';
      });
    });
  }
}
