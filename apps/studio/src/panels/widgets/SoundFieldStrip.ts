// SPDX-License-Identifier: GPL-3.0-only
import { onDoubleActivate } from '../../app/touch';
import type { ModuleParam } from '../../modules/types';
import { normToValue, valueToNorm } from '../../modules/registry';
import { el } from '../../app/dom';
import { clamp } from './SoundFieldModel';

export interface StripSliderOptions {
  testid: string;
  label: string;
  text: (v: number) => string;
  /** Drags land on multiples of this (Shift: free). */
  snap?: number;
  /** The parameter it edits now; it changes with the selected cloud. */
  param: () => ModuleParam | undefined;
  who: () => string;
  get: (id: string) => number;
  set: (id: string, v: number, commit: boolean) => void;
}

/** A whole-cell horizontal slider: name and value above, track below. One element serves all clouds. */
export class StripSlider {
  readonly root = el('div', 'sf-slider');
  private readonly value = el('span', 'sf-slider-value');
  private readonly fill = el('div', 'sf-slider-fill');
  private readonly thumb = el('div', 'sf-slider-thumb');
  private readonly ghost = el('div', 'sf-slider-live');
  private painted = '';
  private ghostAt = NaN;

  constructor(private readonly o: StripSliderOptions) {
    const r = this.root;
    r.dataset.testid = o.testid;
    r.tabIndex = 0;
    r.setAttribute('role', 'slider');
    const head = el('div', 'sf-slider-head');
    head.append(el('span', 'sf-slider-name', o.label), this.value);
    const track = el('div', 'sf-slider-track');
    track.append(this.fill, this.ghost, this.thumb);
    r.append(head, track);

    r.addEventListener('pointerdown', e => {
      if (e.button !== 0) return;
      e.preventDefault(); e.stopPropagation();
      const p = o.param();
      if (!p) return;
      r.focus({ preventScroll: true });
      r.setPointerCapture(e.pointerId);
      const at = (ev: PointerEvent) => {
        const b = track.getBoundingClientRect();
        const v = normToValue(p, clamp((ev.clientX - b.left) / b.width, 0, 1));
        return o.snap && !ev.shiftKey ? clamp(Math.round(v / o.snap) * o.snap, p.minimum, p.maximum) : v;
      };
      const before = o.get(p.id);
      let moved = false;
      let last = at(e);
      o.set(p.id, last, false);
      const move = (ev: PointerEvent) => {
        if (ev.pointerId !== e.pointerId) return;
        moved ||= Math.abs(ev.clientX - e.clientX) > 8;
        last = at(ev);
        o.set(p.id, last, false);
      };
      const up = (ev: PointerEvent) => {
        if (ev.pointerId !== e.pointerId) return;
        r.removeEventListener('pointermove', move);
        r.removeEventListener('pointerup', up);
        r.removeEventListener('pointercancel', up);
        o.set(p.id, ev.type === 'pointercancel' && !moved ? before : last, true);
      };
      r.addEventListener('pointermove', move);
      r.addEventListener('pointerup', up);
      r.addEventListener('pointercancel', up);
    });
    onDoubleActivate(r, () => {
      const p = o.param();
      if (p) o.set(p.id, p.default, true);
    });
    r.addEventListener('wheel', e => {
      e.preventDefault(); e.stopPropagation();
      this.nudge(e.deltaY > 0 ? -1 : 1, e.shiftKey);
    }, { passive: false });
    r.addEventListener('keydown', e => {
      const p = o.param();
      if (!p) return;
      const dir = e.key === 'ArrowUp' || e.key === 'ArrowRight' ? 1 : e.key === 'ArrowDown' || e.key === 'ArrowLeft' ? -1 : 0;
      if (dir) this.nudge(dir, e.shiftKey);
      else if (e.key === 'Home') o.set(p.id, p.minimum, true);
      else if (e.key === 'End') o.set(p.id, p.maximum, true);
      else return;
      e.preventDefault(); e.stopPropagation();
    });
  }

  private nudge(dir: number, fine: boolean): void {
    const p = this.o.param();
    if (!p) return;
    const v = this.o.get(p.id);
    const next = this.o.snap
      ? v + dir * this.o.snap * (fine ? 0.1 : 1)
      : normToValue(p, clamp(valueToNorm(p, v) + dir * (fine ? 0.004 : 0.02), 0, 1));
    this.o.set(p.id, clamp(next, p.minimum, p.maximum), true);
  }

  refresh(): void {
    const p = this.o.param();
    if (!p) return;
    const v = this.o.get(p.id), key = `${p.id}:${v}`;
    if (key === this.painted) return;
    this.painted = key;
    const n = valueToNorm(p, v) * 100;
    const zero = p.minimum < 0 && p.maximum > 0 ? valueToNorm(p, 0) * 100 : 0;
    this.fill.style.left = `${Math.min(zero, n)}%`;
    this.fill.style.width = `${Math.abs(n - zero)}%`;
    this.thumb.style.left = `${n}%`;
    const text = this.o.text(v), r = this.root;
    this.value.textContent = text;
    r.dataset.param = p.id; // Map mode finds the parameter here.
    r.setAttribute('aria-label', `${this.o.who()} ${this.o.label.toLowerCase()}`);
    r.setAttribute('aria-valuemin', String(p.minimum));
    r.setAttribute('aria-valuemax', String(p.maximum));
    r.setAttribute('aria-valuenow', String(v));
    r.setAttribute('aria-valuetext', text);
  }

  /** The modulated value as a small mark; undefined hides it. */
  live(v: number | undefined): void {
    const p = this.o.param();
    const n = p && v !== undefined ? valueToNorm(p, v) : NaN;
    if (Object.is(n, this.ghostAt)) return;
    this.ghostAt = n;
    this.ghost.style.display = Number.isNaN(n) ? '' : 'block';
    if (!Number.isNaN(n)) this.ghost.style.left = `${n * 100}%`;
  }
}
