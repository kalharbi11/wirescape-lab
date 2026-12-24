// SPDX-License-Identifier: GPL-3.0-only
import { el } from '../../app/dom';
import type { PaneContext } from '../panes';
import { CanvasPane } from './canvasBase';
import './limiter.css';

const LOW = -36, HIGH = 12;      // dB span of the level bars
const GR_SPAN = 24;              // dB span of the reduction bar
const FALL = 40;                 // dB per second between two telemetry frames
const HOLD = 1;                  // seconds a peak mark and its number stay
const LEVELS = ['in_l', 'in_r', 'out_l', 'out_r'] as const;

interface Level { now: number; peak: number; at: number }
const finite = (v: unknown): number | null => (typeof v === 'number' && Number.isFinite(v) ? v : null);
const num = (db: number) => (db <= -60 ? '-inf' : db.toFixed(1));

/**
 * Limiter display: input level (after Input Gain), gain reduction, output level. The line through the level
 * bars is the ceiling; whatever the input has beyond it is drawn in rust, and the reduction bar comes down
 * from the right. Everything that moves comes from the module's readouts.
 */
export class LimiterPane {
  readonly root: HTMLElement;
  private readonly pane = new CanvasPane('limiter-canvas');
  private readonly unbind: () => void;
  private readonly levels: Level[] = LEVELS.map(() => ({ now: -60, peak: -60, at: 0 }));
  private readonly gr: Level = { now: 0, peak: 0, at: 0 };
  private ceiling: number;
  private amber = '#a87a14';
  private live = false;
  private last = -1;
  private drawn = '';

  constructor(private readonly c: PaneContext) {
    const id = c.moduleId;
    this.root = el('div', 'limiter-pane');
    this.root.dataset.testid = `limiter-${id}`;
    this.root.setAttribute('role', 'img');
    this.root.setAttribute('aria-label', 'Input level, gain reduction and output level');
    this.root.append(this.pane.root);
    this.ceiling = c.getValue('ceiling');
    this.pane.onResize = () => this.draw(true);
    this.unbind = c.ticker.bind(id, t => {
      this.ceiling = finite(t.effective[id]?.ceiling) ?? c.getValue('ceiling');
      const r = t.readouts?.[id];
      const dt = this.last < 0 || t.time < this.last ? 0 : t.time - this.last;
      this.last = t.time;
      if (r) {
        this.live = true;
        LEVELS.forEach((k, i) => this.step(this.levels[i]!, finite(r[k]) ?? -60, t.time, dt));
        this.step(this.gr, finite(r.gr) ?? 0, t.time, dt);
        this.root.dataset.gr = this.gr.now.toFixed(1);
        this.root.dataset.in = Math.max(this.levels[0]!.now, this.levels[1]!.now).toFixed(1);
        this.root.dataset.out = Math.max(this.levels[2]!.now, this.levels[3]!.now).toFixed(1);
      }
      this.draw();
    });
  }

  private step(l: Level, v: number, time: number, dt: number): void {
    l.now = Math.max(v, l.now - FALL * dt);
    if (l.now >= l.peak || time < l.at) { l.peak = l.now; l.at = time; }
    else if (time - l.at > HOLD) l.peak = Math.max(l.now, l.peak - FALL * dt);
  }

  refresh(): void { this.ceiling = this.c.getValue('ceiling'); this.draw(true); }

  private draw(force = false): void {
    const p = this.pane;
    if (!p.width) { p.resize(); if (!p.width) return; }
    const key = [...this.levels, this.gr].map(l => `${l.now.toFixed(1)},${l.peak.toFixed(1)}`).join() + this.ceiling + this.live;
    if (!force && key === this.drawn) return;
    this.drawn = key;
    const { ctx } = p, pal = p.palette();
    if (this.root.isConnected) this.amber = getComputedStyle(this.root).getPropertyValue('--accent-ochre').trim() || this.amber;
    p.clear();
    const x0 = 26, x1 = p.width - 34, w = x1 - x0;
    const X = (db: number) => x0 + (Math.min(HIGH, Math.max(LOW, db)) - LOW) / (HIGH - LOW) * w;
    ctx.font = `500 8px ${pal.mono}`;
    ctx.textBaseline = 'middle';
    const text = (s: string, x: number, y: number, align: CanvasTextAlign, color = pal.mute) => {
      ctx.textAlign = align; ctx.fillStyle = color; ctx.fillText(s, x, y);
    };
    const xc = X(this.ceiling);
    const pair = (label: string, first: number, y: number) => {
      text(label, 0, y + 6, 'left');
      let peak = -60;
      for (let i = 0; i < 2; i++) {
        const l = this.levels[first + i]!, yy = y + i * 7, x = X(l.now);
        peak = Math.max(peak, l.peak);
        ctx.fillStyle = pal.hair2; ctx.fillRect(x0, yy, w, 5);
        ctx.fillStyle = pal.ink; ctx.fillRect(x0, yy, Math.min(x, xc) - x0, 5);
        if (x > xc) { ctx.fillStyle = pal.rust; ctx.fillRect(xc, yy, x - xc, 5); }
        if (l.peak > LOW) { ctx.fillStyle = l.peak > this.ceiling + .05 ? pal.rust : pal.ink; ctx.fillRect(X(l.peak) - .5, yy, 1, 5); }
      }
      if (this.live) text(num(peak), p.width, y + 6, 'right', pal.graph);
    };
    pair('IN', 0, 4);

    // Gain reduction: 0 dB at the right edge, coming down to the left. Amber while gentle, rust past 6 dB.
    const yg = 27, hg = 9, G = (db: number) => x1 - Math.min(1, db / GR_SPAN) * w;
    text('GR', 0, yg + hg / 2, 'left');
    ctx.fillStyle = pal.hair2; ctx.fillRect(x0, yg, w, hg);
    const g = this.gr.now;
    if (g > .05) {
      const soft = Math.min(g, 6);
      ctx.fillStyle = this.amber; ctx.fillRect(G(soft), yg, x1 - G(soft), hg);
      if (g > 6) { ctx.fillStyle = pal.rust; ctx.fillRect(G(g), yg, G(6) - G(g), hg); }
    }
    ctx.fillStyle = pal.mute;
    for (const db of [3, 6, 12, 18]) ctx.fillRect(Math.round(G(db)) - .5, yg + hg - 2, 1, 2);
    if (this.gr.peak > .05) { ctx.fillStyle = this.gr.peak > 6 ? pal.rust : this.amber; ctx.fillRect(G(this.gr.peak) - .5, yg, 1, hg); }
    if (this.live) text(this.gr.peak > .05 ? `-${this.gr.peak.toFixed(1)}` : '0.0', p.width, yg + hg / 2, 'right',
      this.gr.peak > 6 ? pal.rust : this.gr.peak > .05 ? this.amber : pal.graph);

    pair('OUT', 2, 42);

    // Ceiling line through both level meters, and the dB scale.
    ctx.fillStyle = pal.graph;
    ctx.fillRect(xc - .5, 1, 1, 18); ctx.fillRect(xc - .5, 39, 1, 18);
    ctx.font = `7.5px ${pal.mono}`;
    for (const db of [-36, -24, -12, 0, 12]) {
      ctx.fillStyle = pal.hair; ctx.fillRect(X(db) - .5, 58, 1, 3);
      text(db > 0 ? `+${db}` : String(db), X(db), 67, 'center');
    }
  }

  destroy(): void { this.unbind(); this.pane.destroy(); }
}
