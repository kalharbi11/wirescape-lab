// SPDX-License-Identifier: GPL-3.0-only
import { el } from '../../app/dom';
import type { PaneContext } from '../panes';
import { CanvasPane, dotGrid } from './canvasBase';
import {
  SHAPE_NAMES, decodePattern, glyphPath, isRandomShape, patternValue, rateLabel, shapeValue, snapLevel,
  RANDOM_STEPS,
} from './shapeLfo';
import './shape-lfo.css';

const SVG = 'http://www.w3.org/2000/svg';
const INSET = 4;
/** Top band kept free for the rate label. */
const TOP = 17;
const BOTTOM = 7;

const finite = (v: unknown): number | null => (typeof v === 'number' && Number.isFinite(v) ? v : null);
const clamp = (v: number, lo: number, hi: number) => (v < lo ? lo : v > hi ? hi : v);

/**
 * Shape LFO (`essentials.shape_lfo`) display and shape strip.
 *
 * The wave is one cycle computed from the parameters (a mirror of the DSP's
 * `shape_value`); shapes 5-6 draw the pattern decoded from the `pat0..pat3`
 * readouts. The playhead and the current step come only from received
 * readouts (`phase`, `pos`): no local clock invents motion (the WavePreview
 * rule). Before the first readout there is no playhead.
 */
export class ShapeLfoPane {
  readonly root: HTMLElement;
  private readonly pane = new CanvasPane('slfo-canvas');
  private readonly label = el('span', 'slfo-label', '');
  private readonly buttons: HTMLButtonElement[] = [];
  private readonly dice: HTMLButtonElement;
  private readonly unbind: () => void;
  private grid: HTMLCanvasElement | null = null;
  private gridKey = '';
  private phase: number | null = null;
  private pos: number | null = null;
  private cycleS: number | null = null;
  private pattern: number[] | null = null;
  private patWords = '';
  private lastLabel = '';

  constructor(private readonly c: PaneContext) {
    const id = c.moduleId;
    this.root = el('div', 'slfo-pane');
    this.root.dataset.testid = `slfo-${id}`;
    this.pane.onResize = () => { this.grid = null; this.draw(); };
    this.pane.root.append(this.label);
    this.label.dataset.testid = `slfo-label-${id}`;

    const strip = el('div', 'slfo-strip');
    const group = el('div', 'slfo-shapes');
    group.setAttribute('role', 'radiogroup');
    group.setAttribute('aria-label', c.param('shape')?.name ?? 'Shape');
    SHAPE_NAMES.forEach((name, i) => {
      const b = el('button', 'slfo-shape') as HTMLButtonElement;
      b.type = 'button';
      b.title = name;
      b.dataset.testid = `slfo-shape-${id}-${i}`;
      b.dataset.value = String(i);
      b.setAttribute('role', 'radio');
      b.setAttribute('aria-label', name);
      const svg = document.createElementNS(SVG, 'svg');
      svg.setAttribute('viewBox', '0 0 20 12');
      svg.setAttribute('aria-hidden', 'true');
      const path = document.createElementNS(SVG, 'path');
      path.setAttribute('d', glyphPath(i));
      svg.append(path);
      b.append(svg);
      b.addEventListener('click', () => this.pick(i));
      b.addEventListener('keydown', e => {
        const step = e.key === 'ArrowLeft' || e.key === 'ArrowUp' ? -1
          : e.key === 'ArrowRight' || e.key === 'ArrowDown' ? 1 : 0;
        if (!step) return;
        e.preventDefault(); e.stopPropagation();
        const next = clamp(this.shape() + step, 0, SHAPE_NAMES.length - 1);
        this.pick(next);
        this.buttons[next]?.focus();
      });
      this.buttons.push(b);
      group.append(b);
    });

    this.dice = el('button', 'slfo-dice') as HTMLButtonElement;
    this.dice.type = 'button';
    this.dice.title = 'New pattern (new seed)';
    this.dice.dataset.testid = `slfo-dice-${id}`;
    this.dice.setAttribute('aria-label', 'New pattern');
    this.dice.innerHTML = '<svg viewBox="0 0 13 13" aria-hidden="true"><rect x=".75" y=".75" width="11.5" height="11.5" rx="2.5"/>'
      + '<circle cx="4" cy="4" r="1.1"/><circle cx="6.5" cy="6.5" r="1.1"/><circle cx="9" cy="9" r="1.1"/></svg>';
    this.dice.addEventListener('click', () => this.roll());

    strip.append(group, this.dice);
    this.root.append(this.pane.root, strip);

    this.unbind = c.ticker.bind(id, t => {
      const r = t.readouts?.[id];
      if (!r) return;
      let changed = false;
      const ph = finite(r.phase);
      if (ph !== null && ph !== this.phase) { this.phase = clamp(ph, 0, 1); changed = true; }
      const pos = finite(r.pos);
      if (pos !== null && pos !== this.pos) { this.pos = Math.round(pos); changed = true; }
      const cs = finite(r.cycle_s);
      if (cs !== null && cs !== this.cycleS) { this.cycleS = cs; changed = true; }
      const w = [r.pat0, r.pat1, r.pat2, r.pat3].map(finite);
      if (w.every(x => x !== null)) {
        const key = w.join(',');
        if (key !== this.patWords) {
          this.patWords = key;
          this.pattern = decodePattern(w[0]!, w[1]!, w[2]!, w[3]!);
          changed = true;
        }
      }
      if (!changed) return;
      this.root.dataset.phase = this.phase === null ? '' : String(this.phase);
      if (this.pos !== null) this.root.dataset.pos = String(this.pos);
      if (this.pattern) this.root.dataset.pattern = 'live';
      this.draw();
    });
    this.refresh();
  }

  private shape(): number { return clamp(Math.round(this.c.getValue('shape')), 0, SHAPE_NAMES.length - 1); }

  private pick(shape: number): void {
    if (shape !== this.shape()) this.c.setValue('shape', shape);
    this.refresh();
  }

  /** "New pattern": one seed write, so one undo step. 0 (per-instance seed) is never chosen. */
  private roll(): void {
    const current = Math.round(this.c.getValue('seed'));
    let seed = current;
    while (seed === current) seed = 1 + Math.floor(Math.random() * 65535);
    this.c.setValue('seed', seed, true);
  }

  /** Repaint from the document after a change made outside the pane (undo, automation, preset). */
  refresh(): void {
    const shape = this.shape();
    this.buttons.forEach((b, i) => {
      const on = i === shape;
      b.setAttribute('aria-checked', String(on));
      b.tabIndex = on ? 0 : -1;
    });
    this.dice.hidden = !isRandomShape(shape);
    this.root.dataset.shape = String(shape);
    this.draw();
  }

  private draw(): void {
    const g = (pid: string) => this.c.getValue(pid);
    const sync = g('sync');
    const label = rateLabel({ sync, division: g('division'), rate: g('rate'), slow: g('slow'), cycleS: sync >= 0.5 ? this.cycleS : null });
    if (label !== this.lastLabel) { this.lastLabel = label; this.label.textContent = label; }

    const p = this.pane;
    if (!p.width) { p.resize(); if (!p.width) return; }
    const { ctx } = p, w = p.width, h = p.height, pal = p.palette();
    const key = `${w}x${h}:${p.dpr}`;
    if (!this.grid || key !== this.gridKey) { this.grid = dotGrid(w, h, p.dpr, pal.mute); this.gridKey = key; }
    p.clear();
    ctx.drawImage(this.grid, 0, 0, w, h);

    const shape = this.shape();
    const depth = g('depth'), offset = g('offset'), skew = g('skew');
    const x0 = INSET, x1 = w - INSET, top = TOP, bot = h - BOTTOM;
    const cy = (top + bot) / 2, A = (bot - top) / 2;
    const X = (u: number) => x0 + u * (x1 - x0);
    const Y = (v: number) => cy - clamp(v, -1, 1) * A;
    const out = (v: number) => clamp(v * depth + offset, -1, 1);

    // The full -1..1 frame and the centre line.
    ctx.strokeStyle = pal.hair;
    ctx.lineWidth = 0.5;
    ctx.beginPath();
    ctx.moveTo(x0, Math.round(Y(1)) + 0.5); ctx.lineTo(x1, Math.round(Y(1)) + 0.5);
    ctx.moveTo(x0, Math.round(Y(-1)) - 0.5); ctx.lineTo(x1, Math.round(Y(-1)) - 0.5);
    ctx.stroke();
    ctx.setLineDash([2, 3]);
    ctx.beginPath();
    ctx.moveTo(x0, Math.round(cy) + 0.5); ctx.lineTo(x1, Math.round(cy) + 0.5);
    ctx.stroke();
    ctx.setLineDash([]);

    const random = isRandomShape(shape);
    const steps = clamp(Math.round(g('steps')) || 1, 1, 16);
    // The packed pattern is already snapped; snapping again only matters if `levels` moved since.
    const levels = g('levels');
    const values = this.pattern?.map(v => snapLevel(v, levels)) ?? null;

    if (random) {
      // The playing step: live, so rust. Only from a received `pos`.
      if (this.pos !== null && this.pos >= 0 && this.pos < steps) {
        ctx.fillStyle = pal.rust2;
        ctx.fillRect(X(this.pos / steps), top - 3, X((this.pos + 1) / steps) - X(this.pos / steps), bot - top + 6);
      }
      ctx.strokeStyle = pal.hair2;
      ctx.lineWidth = 0.5;
      ctx.beginPath();
      for (let i = 1; i < steps; i++) {
        const x = Math.round(X(i / steps)) + 0.5;
        ctx.moveTo(x, top); ctx.lineTo(x, bot);
      }
      ctx.stroke();
    }

    const valueAt = (u: number): number | null => {
      if (!random) return shapeValue(shape, u, skew);
      return values ? patternValue(shape, u, values, steps) : null;
    };

    if (random && !values) {
      // No pattern yet: a hairline at 0 per step.
      ctx.strokeStyle = pal.graph;
      ctx.lineWidth = 0.5;
      ctx.beginPath();
      for (let i = 0; i < steps; i++) {
        const y = Math.round(Y(out(0))) + 0.5;
        ctx.moveTo(X(i / steps) + 2, y); ctx.lineTo(X((i + 1) / steps) - 2, y);
      }
      ctx.stroke();
    } else {
      // Held shapes draw vertical edges at their jumps; the rest join sample to sample.
      const held = shape === RANDOM_STEPS || shape === 4;
      ctx.beginPath();
      let prev = NaN;
      for (let x = x0; x <= x1; x++) {
        const u = Math.min((x - x0) / (x1 - x0), 1 - 1e-9);
        const y = Y(out(valueAt(u) ?? 0));
        if (x === x0) ctx.moveTo(x, y);
        else { if (held) ctx.lineTo(x, prev); ctx.lineTo(x, y); }
        prev = y;
      }
      ctx.strokeStyle = pal.ink;
      ctx.lineWidth = 1.2;
      ctx.lineJoin = 'round';
      ctx.stroke();
      if (random && values) {
        // A dot at each step value, at the step start (Smooth random passes through it there).
        ctx.fillStyle = pal.graph;
        for (let i = 0; i < steps; i++) {
          ctx.beginPath();
          ctx.arc(X(i / steps), Y(out(values[i] ?? 0)), 1.8, 0, Math.PI * 2);
          ctx.fill();
        }
      }
    }

    // Playhead: the received phase only.
    const ph = this.phase;
    if (ph !== null) {
      const v = valueAt(Math.min(ph, 1 - 1e-9));
      const px = Math.round(X(ph)) + 0.5;
      ctx.strokeStyle = pal.rust;
      ctx.globalAlpha = 0.55;
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(px, top - 5); ctx.lineTo(px, bot + 3);
      ctx.stroke();
      ctx.globalAlpha = 1;
      ctx.beginPath();
      ctx.arc(px, Y(out(v ?? 0)), 3, 0, Math.PI * 2);
      ctx.fillStyle = pal.rust;
      ctx.fill();
    }
  }

  destroy(): void { this.unbind(); this.pane.destroy(); }
}

