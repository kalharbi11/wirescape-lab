// SPDX-License-Identifier: GPL-3.0-only
import { el } from '../../app/dom';
import type { PaneContext } from '../panes';
import { CanvasPane } from './canvasBase';
import './tape.css';

const finite = (v: unknown): number | null => (typeof v === 'number' && Number.isFinite(v) ? v : null);
const TRACE = 180;
const MAX_BEHIND = 8;

/**
 * Tape (`essentials.tape`) display: two reels, and between them a trace of how far the play head has fallen
 * behind (top = with you, down = pulled back). Everything that moves comes from received readouts
 * (`reel`, `behind`, `tape_speed`, `worn`); no local clock invents motion.
 *
 * Press and hold the display to hold the tape back (the Hold parameter); let go and it catches up.
 */
export class TapePane {
  readonly root: HTMLElement;
  private readonly pane = new CanvasPane('tape-canvas');
  private readonly label = el('span', 'tape-label', '');
  private readonly unbind: () => void;
  private readonly trace: { behind: number; worn: number }[] = [];
  private reel: number | null = null;
  private behind: number | null = null;
  private speed: number | null = null;
  private pressed = false;

  constructor(private readonly c: PaneContext) {
    const id = c.moduleId;
    this.root = el('div', 'tape-pane');
    this.root.dataset.testid = `tape-${id}`;
    this.root.tabIndex = 0;
    this.root.setAttribute('role', 'button');
    this.root.setAttribute('aria-label', 'Hold the tape back');
    this.root.title = 'Press and hold to pull the tape back';
    this.label.dataset.testid = `tape-label-${id}`;
    this.pane.onResize = () => this.draw();
    this.pane.root.append(this.label);
    this.root.append(this.pane.root);

    this.root.addEventListener('pointerdown', e => {
      if (e.button !== 0) return;
      e.preventDefault(); e.stopPropagation();
      this.root.focus({ preventScroll: true });
      this.root.setPointerCapture(e.pointerId);
      this.press(true);
    });
    for (const type of ['pointerup', 'pointercancel', 'lostpointercapture'])
      this.root.addEventListener(type, () => this.press(false));
    this.root.addEventListener('keydown', e => {
      if (e.key !== ' ' && e.key !== 'Enter') return;
      e.preventDefault(); e.stopPropagation();
      if (!e.repeat) this.press(true);
    });
    this.root.addEventListener('keyup', e => {
      if (e.key !== ' ' && e.key !== 'Enter') return;
      e.preventDefault(); e.stopPropagation();
      this.press(false);
    });
    this.root.addEventListener('blur', () => this.press(false));

    this.unbind = c.ticker.bind(id, t => {
      const r = t.readouts?.[id];
      if (!r) return;
      this.reel = finite(r.reel) ?? this.reel;
      this.behind = finite(r.behind) ?? this.behind;
      this.speed = finite(r.tape_speed) ?? this.speed;
      if (this.behind === null) return;
      this.trace.push({ behind: this.behind, worn: finite(r.worn) ?? 0 });
      if (this.trace.length > TRACE) this.trace.shift();
      this.root.dataset.behind = this.behind.toFixed(2);
      this.draw();
    });
    this.refresh();
  }

  private press(on: boolean): void {
    if (on === this.pressed) return;
    this.pressed = on;
    this.c.setValue('hold', on ? 1 : 0, !on);
    this.refresh();
  }

  refresh(): void {
    this.root.setAttribute('aria-pressed', String(this.c.getValue('hold') >= 0.5));
    this.draw();
  }

  private draw(): void {
    const away = this.behind !== null && this.behind > 0.02;
    const text = this.speed === null ? ''
      : away ? `${this.speed.toFixed(1)}x · ${this.behind!.toFixed(1)} s behind` : '1x';
    if (this.label.textContent !== text) this.label.textContent = text;

    const p = this.pane;
    if (!p.width) { p.resize(); if (!p.width) return; }
    const { ctx } = p, w = p.width, h = p.height, pal = p.palette();
    p.clear();
    const R = 25, cy = h / 2 + 5, lx = R + 4, rx = w - R - 4;
    const x0 = lx + R + 12, x1 = rx - R - 12, top = cy - R, bot = cy + R;
    const Y = (s: number) => top + Math.sqrt(Math.min(1, Math.max(0, s) / MAX_BEHIND)) * (bot - top);

    // The tape path over the reels, with the trace as its middle.
    ctx.lineJoin = 'round';
    ctx.lineCap = 'round';
    ctx.strokeStyle = pal.hair;
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.moveTo(lx, top); ctx.lineTo(rx, top);
    ctx.stroke();
    const turn = (this.reel ?? 0) * Math.PI * 2;
    for (const x of [lx, rx]) {
      ctx.strokeStyle = pal.graph;
      ctx.beginPath(); ctx.arc(x, cy, R, 0, Math.PI * 2); ctx.stroke();
      ctx.strokeStyle = pal.ink;
      ctx.beginPath(); ctx.arc(x, cy, 4, 0, Math.PI * 2);
      for (let i = 0; i < 3; i++) {
        const a = turn + (i * Math.PI * 2) / 3;
        ctx.moveTo(x + Math.cos(a) * 8, cy + Math.sin(a) * 8);
        ctx.lineTo(x + Math.cos(a) * (R - 5), cy + Math.sin(a) * (R - 5));
      }
      ctx.stroke();
    }
    if (!this.trace.length || x1 <= x0) return;
    const n = this.trace.length, X = (i: number) => x1 - ((n - 1 - i) * (x1 - x0)) / (TRACE - 1);
    for (let i = 1; i < n; i++) {
      const a = this.trace[i - 1]!, b = this.trace[i]!;
      ctx.strokeStyle = pal.ink;
      ctx.globalAlpha = 1 - 0.75 * b.worn; // worn spots fade, as they do on the tape
      ctx.lineWidth = 1.3;
      ctx.beginPath(); ctx.moveTo(X(i - 1), Y(a.behind)); ctx.lineTo(X(i), Y(b.behind)); ctx.stroke();
    }
    ctx.globalAlpha = 1;
    ctx.fillStyle = away ? pal.rust : pal.ink;
    ctx.beginPath(); ctx.arc(x1, Y(this.trace[n - 1]!.behind), 3, 0, Math.PI * 2); ctx.fill();
  }

  destroy(): void { this.press(false); this.unbind(); this.pane.destroy(); }
}
