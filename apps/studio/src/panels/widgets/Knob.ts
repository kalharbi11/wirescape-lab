// SPDX-License-Identifier: GPL-3.0-only
import { onDoubleActivate } from '../../app/touch';
import type { ModuleParam } from '../../modules/types';
import type { Connection } from '../../patch/types';
import type { Ticker } from '../../runtime/Ticker';
import type { KnobTier } from '../layouts';
import { formatValue, formatRange, normToValue, valueToNorm, parseTyped, displayValue, quantize } from '../../modules/registry';
import { C0_HZ, G9_HZ, noteAndCents, midiToHz, formatHz, formatBaseHz, formatVcoTune, parseVcoTune } from '../../modules/musicalPitch';
import { el, svgEl } from '../../app/dom';
import { attachParamInfo, type InfoSource } from './InfoBox';

/** Sweep: -135deg (minimum) to +135deg (maximum). DESIGN §4.1. */
const SWEEP = 270;
const START = -135;

/** Tier geometry, from the kit's `TIERS` (DESIGN §4.1). */
interface TierGeom {
  sz: number; r: number; cap: number; mod: number; tk0: number;
  mn: number; mj: number; lab: number; live: number; w: number;
}
const TIERS: Record<KnobTier, TierGeom> = {
  L: { sz: 144, r: 46, cap: 30, mod: 41.5, tk0: 49.5, mn: 3, mj: 6.5, lab: 62, live: 2.8, w: 2.4 },
  M: { sz: 76, r: 26, cap: 17, mod: 22.6, tk0: 28.8, mn: 0, mj: 3.4, lab: 0, live: 2.3, w: 2 },
  S: { sz: 38, r: 14, cap: 9, mod: 11.6, tk0: 0, mn: 0, mj: 0, lab: 0, live: 1.9, w: 2.4 },
  /** Dense strips (Drum Machine globals and mixer rows): wire cap like S. */
  XS: { sz: 30, r: 11, cap: 7, mod: 9, tk0: 0, mn: 0, mj: 0, lab: 0, live: 1.6, w: 2 },
};

/** A tier drawn at another size (a pane's own M), every length scaled from the tier's. */
function geometry(tier: KnobTier, size?: number): TierGeom {
  const g = TIERS[tier];
  if (!size || size === g.sz) return g;
  const k = size / g.sz;
  return { sz: size, r: g.r * k, cap: g.cap * k, mod: g.mod * k, tk0: g.tk0 * k, mn: g.mn * k, mj: g.mj * k,
    lab: g.lab * k, live: g.live, w: g.w };
}

/** Where a knob reads and writes instead of its parameter (a pane's step lock). */
export interface KnobRedirect {
  get(): number;
  set(v: number, commit: boolean): void;
  /** Double-click: clear instead of resetting to the default. */
  reset?(): void;
}

export interface KnobOptions {
  param: ModuleParam;
  moduleId: number;
  tier: KnobTier;
  getValue(): number;
  /** `commit` is false during a drag and true when the gesture ends. */
  setValue(v: number, commit: boolean): void;
  getMods(): Connection[];
  describeSource(c: Connection): string;
  /** The lowest and highest value this source sends: -1..1, or 0..1 for a macro or an envelope. */
  sourceSpan?(c: Connection): [number, number];
  /** The source's current value (-1..1), for the info box sparkline. */
  sourceValue(c: Connection): number;
  /** The colour the user picked for this cable. */
  cableColor(c: Connection): string;
  ticker: Ticker;
  /** Visual-only: never changes the native descriptor or the saved parameter. */
  musical?: 'vco' | 'macro-coarse';
  pitchConnected?(): boolean;
  /** Draw at this size instead of the tier's (a pane-local tier size); geometry scales with it. */
  size?: number;
  /** No label or readout under the dial (a column header names it). */
  bare?: boolean;
}

/**
 * Knob in three tiers (L hero, M standard, S trim). The cap and pointer
 * show the value you set; one rust arc inside the track shows the combined
 * modulation range, and a rust dot on the track shows the live value
 * (DESIGN §4.1, §5). Per frame it writes one transform.
 */
export class Knob {
  readonly root: HTMLElement;
  private readonly dial: HTMLButtonElement;
  private readonly rotor: SVGGElement;
  private readonly marker: SVGGElement;
  private readonly valArc: SVGPathElement;
  private readonly modArc: SVGPathElement;
  private readonly readout: HTMLButtonElement;
  private readonly labelEl: HTMLElement;
  private readonly travel: ModuleParam;
  private pitchWasConnected = false;
  private readonly liveEl: HTMLElement;
  private readonly pitchValue: HTMLElement | null;
  private unbind: () => void;
  private info: { destroy(): void };
  private live: number;
  private mods: Connection[] = [];
  private lastText = 0;
  private readonly ghost: SVGLineElement;
  /** While set, the dial shows and edits this instead of the parameter (e.g. a step lock). */
  private redirectTo: KnobRedirect | null = null;
  /** Called after every user change (drag, wheel, keys, typed, reset), with the value written. */
  onTouch?: (value: number) => void;

  constructor(private readonly o: KnobOptions) {
    const p = o.param;
    this.travel = o.musical === 'vco'
      ? { ...p, taper: 'log', minimum: C0_HZ, maximum: G9_HZ } : p;
    this.pitchWasConnected = !!o.pitchConnected?.();
    const travel = this.travel;
    const g = geometry(o.tier, o.size);
    this.live = o.getValue();

    this.root = el('div', `knob-unit tier-${o.tier}${o.bare ? ' bare' : ''}`);
    this.root.dataset.param = p.id;
    this.root.dataset.modulatable = String(p.modulatable);
    this.root.dataset.testid = `knob-${o.moduleId}-${p.id}`;

    const wrap = el('div', 'dial-wrap');
    wrap.style.width = wrap.style.height = `${g.sz}px`;
    const c = g.sz / 2;
    const svg = svgEl('svg', {
      class: 'knob-svg', width: String(g.sz), height: String(g.sz),
      viewBox: `0 0 ${g.sz} ${g.sz}`, 'aria-hidden': 'true',
    });
    const og = `transform-origin:${c}px ${c}px`;

    // Ticks and scale labels (L: minor + major + labels; M: major only).
    const marks = scaleMarks(travel, o.tier);
    if (g.mn) {
      let d = '';
      for (let i = 0; i <= 50; i++) d += radial(c, g.tk0, g.tk0 + g.mn, ang(i / 50));
      svg.append(svgEl('path', { d, class: 'tk' }));
    }
    if (g.mj) {
      let d = '';
      for (const n of marks) d += radial(c, g.tk0, g.tk0 + g.mj, ang(n));
      svg.append(svgEl('path', { d, class: 'tk mj' }));
    }
    if (g.lab) {
      for (const n of marks) {
        const [x, y] = pol(c, g.lab, ang(n));
        const t = svgEl('text', { x: x.toFixed(1), y: y.toFixed(1), class: 'tl' });
        t.textContent = o.musical === 'vco' && (n === 0 || n === 1)
          ? (n === 0 ? 'C0' : 'G9') : shortLabel(travel, normToValue(travel, n));
        svg.append(t);
      }
    }
    svg.append(svgEl('path', { d: arcPath(c, g.r, START, START + SWEEP), class: 'trk' }));
    this.valArc = svgEl('path', {
      d: arcPath(c, g.r, START, START + SWEEP), class: 'val', pathLength: '100', 'stroke-width': String(g.w),
    });
    this.modArc = svgEl('path', { d: arcPath(c, g.mod, START, START + SWEEP), class: 'mod', pathLength: '100' });
    svg.append(this.valArc, this.modArc, svgEl('circle', { cx: String(c), cy: String(c), r: String(g.r + 6), class: 'tring' }));
    // Ghost pointer: where the parameter sits while the dial shows something else (a lock). Hidden by CSS otherwise.
    this.ghost = svgEl('line', { x1: String(c), y1: String(c), x2: String(c), y2: String(c - g.r), class: 'ghost', style: og });
    this.ghost.style.display = 'none';
    svg.append(this.ghost);

    // Cap + pointer: graphite for L/M, wire for S and XS.
    this.rotor = svgEl('g', { class: 'rotor', style: og });
    if (o.tier === 'S' || o.tier === 'XS') {
      this.rotor.append(
        svgEl('circle', { cx: String(c), cy: String(c), r: String(g.cap), class: 'cap-wire' }),
        svgEl('circle', { cx: String(c), cy: String(c), r: '1.1', class: 'cap-hub' }),
        svgEl('line', { x1: String(c), y1: String(c), x2: String(c), y2: String(c - g.r + 1.5), class: 'ptr-wire' }),
      );
    } else {
      svg.append(svgEl('circle', { cx: String(c), cy: String(c + 1), r: String(g.cap), class: 'cap-shadow' }));
      this.rotor.append(
        svgEl('circle', { cx: String(c), cy: String(c), r: String(g.cap), class: 'cap' }),
        svgEl('line', {
          x1: String(c), y1: (c - g.cap * 0.25).toFixed(2), x2: String(c), y2: String(c - g.cap + 3),
          class: 'ptr', 'stroke-width': o.tier === 'L' ? '2' : '1.6',
        }),
      );
    }
    this.marker = svgEl('g', { class: 'live-marker', style: og });
    this.marker.append(svgEl('circle', { cx: String(c), cy: String(c - g.r), r: String(g.live), class: 'live' }));
    svg.append(this.rotor, this.marker);

    // The focusable control sits over the drawing; it is what you drag.
    this.dial = el('button', 'knob') as HTMLButtonElement;
    this.dial.type = 'button';
    this.dial.setAttribute('role', 'slider');
    this.dial.setAttribute('aria-label', p.name);
    this.dial.setAttribute('aria-valuemin', String(travel.minimum));
    this.dial.setAttribute('aria-valuemax', String(travel.maximum));
    if (o.musical === 'vco') {
      this.dial.setAttribute('aria-description',
        'Dial travel is C0 to G9. Saved values outside the dial stay unchanged; ' +
        'activate the value readout to type any value from 0.01 to 20,000 Hz.');
    }
    wrap.append(svg, this.dial);

    // Readout: name, value (the value you set), live value. The card adds the source labels (MapLabels).
    const labels = el('div', 'knob-labels');
    this.labelEl = el('div', 'control-label', p.name);
    labels.append(this.labelEl);
    this.readout = el('button', 'control-readout') as HTMLButtonElement;
    this.readout.type = 'button';
    this.readout.dataset.testid = `readout-${o.moduleId}-${p.id}`;
    this.readout.title = 'Click to type a value';
    this.liveEl = el('div', 'knob-live');
    labels.append(this.readout, this.liveEl);
    this.pitchValue = o.musical ? el('div', 'knob-pitch-value', '—') : null;
    if (this.pitchValue) {
      this.pitchValue.dataset.testid = `pitch-${o.moduleId}`;
      labels.append(el('div', 'knob-pitch-caption', 'NOMINAL BASE · FM NOT SHOWN'), this.pitchValue);
    }
    this.root.append(wrap, labels);

    this.attachDrag();
    this.attachKeys();
    this.attachWheel();
    onDoubleActivate(this.dial, () => {
      if (this.redirectTo?.reset) this.redirectTo.reset();
      else this.set(p.default, true);
      this.refresh();
      this.onTouch?.(this.get());
    });
    this.readout.addEventListener('click', () => this.promptValue());

    this.info = attachParamInfo(this.root, {
      sources: () => this.mods.map((m): InfoSource => ({
        name: this.o.describeSource(m),
        color: this.o.cableColor(m),
        sample: () => this.o.sourceValue(m),
        contribution: () => pct((m.amount ?? 0) * this.o.sourceValue(m)),
      })),
      sum: () => pct(valueToNorm(this.travel, this.live) - valueToNorm(this.travel, this.get())),
      result: () => this.shown(this.live),
    }, o.ticker, `info-${o.moduleId}-${p.id}`);

    this.refresh();
    this.unbind = o.ticker.bind(o.moduleId, t => {
      // An engine observation is independent of the selected knob value.
      if (this.pitchValue) {
        const midi = t.effective_pitch?.[o.moduleId];
        const shown = typeof midi === 'number' && Number.isFinite(midi)
          ? `${noteAndCents(midi)} · ${formatHz(midiToHz(midi))}` : '—';
        if (this.pitchValue.textContent !== shown) this.pitchValue.textContent = shown;
      }
      // Connections can change without a parameter write; refresh the Tune label.
      if (o.pitchConnected && o.pitchConnected() !== this.pitchWasConnected) this.refresh();
      const effective = t.effective[o.moduleId]?.[p.id];
      const v = effective ?? this.get();
      if (v === this.live) return;
      this.live = v;
      if (effective === undefined) this.lastText = 0; // clear stale live text in this tick
      this.paintLive();
    });
  }

  destroy(): void { this.unbind(); this.info.destroy(); }

  /** Show and edit `r` instead of the parameter (null: back to the parameter). Repaints. */
  redirect(r: KnobRedirect | null): void {
    this.redirectTo = r;
    this.refresh();
  }

  /** Draw the dashed ghost pointer at a parameter value, or hide it (null). */
  setGhost(value: number | null): void {
    if (value === null) { this.ghost.style.display = 'none'; return; }
    this.ghost.style.display = '';
    this.ghost.style.transform = `rotate(${ang(valueToNorm(this.travel, value))}deg)`;
  }

  /** The value the dial shows: the redirect's while one is set, else the parameter's. */
  value(): number { return this.get(); }

  private get(): number { return this.redirectTo ? this.redirectTo.get() : this.o.getValue(); }
  private set(v: number, commit: boolean): void {
    if (this.redirectTo) this.redirectTo.set(v, commit); else this.o.setValue(v, commit);
  }

  /** Re-read base value and modulation and repaint everything. */
  refresh(): void {
    const p = this.travel;
    this.pitchWasConnected = !!this.o.pitchConnected?.();
    const name = this.o.musical === 'vco' && this.pitchWasConnected ? 'Tune' : this.o.param.name;
    this.labelEl.textContent = name;
    this.dial.setAttribute('aria-label', name);
    const base = this.get();
    const n = valueToNorm(p, base);

    // Value arc from the natural origin (12 o'clock for bipolar) to the set value.
    const origin = p.minimum < 0 && p.maximum > 0 ? valueToNorm(p, 0) : 0;
    const a = Math.min(origin, n) * 100, l = Math.abs(n - origin) * 100;
    this.valArc.style.strokeDasharray = `0 ${a.toFixed(2)} ${l.toFixed(2)} 200`;
    this.rotor.style.transform = `rotate(${ang(n)}deg)`;

    // One combined modulation range: n ± Σ|amount| (DESIGN §5), only one way from n for a 0..1 source.
    this.mods = this.o.getMods();
    let down = 0, up = 0;
    for (const m of this.mods) {
      const ends = (this.o.sourceSpan?.(m) ?? [-1, 1]).map(s => s * (m.amount ?? 0));
      down += Math.min(...ends); up += Math.max(...ends);
    }
    const lo = clamp01(n + down), hi = clamp01(n + up);
    this.modArc.style.strokeDasharray = `0 ${(lo * 100).toFixed(2)} ${((hi - lo) * 100).toFixed(2)} 200`;
    const modded = this.mods.length > 0;
    this.root.classList.toggle('has-mod', modded);
    this.root.dataset.modCount = String(this.mods.length);
    if (!modded) { this.liveEl.textContent = ''; delete this.root.dataset.live; }

    this.live = base;
    this.paintBase(base);
    this.paintLive();
    this.updateTooltip(base);
  }

  /** Per-frame path: one transform; the live text at most ~14 Hz (Pi rules 1, 5). */
  private paintLive(): void {
    if (!this.mods.length) return;
    this.marker.style.transform = `rotate(${ang(valueToNorm(this.travel, this.live))}deg)`;
    this.root.dataset.live = String(round(this.live));
    const now = performance.now();
    if (now - this.lastText > 70) {
      this.lastText = now;
      this.liveEl.textContent = `→ ${this.shown(this.live)}`;
    }
  }

  private paintBase(base: number): void {
    this.readout.textContent = this.shown(base);
    // ARIA's numeric value must stay within dial travel; valuetext retains the
    // actual selected Hz (or Tune), including saved values beyond the dial.
    const ariaNow = this.o.musical === 'vco'
      ? Math.min(this.travel.maximum, Math.max(this.travel.minimum, base)) : round(base);
    this.dial.setAttribute('aria-valuenow', String(ariaNow));
    this.dial.setAttribute('aria-valuetext', this.readout.textContent);
  }

  private updateTooltip(base: number): void {
    const p = this.o.param;
    const name = this.labelEl.textContent;
    const range = this.o.musical === 'vco'
      ? 'Dial C0–G9 (log); saved/typed values beyond the dial remain unchanged'
      : `Range ${formatRange(p)}`;
    const lines = [`${name}  ${this.shown(base)}`, range];
    if (this.mods.length) {
      lines.push(`Modulated by ${this.mods.map(c => `${this.o.describeSource(c)} (${pct(c.amount ?? 0)})`).join(', ')}`);
    } else if (p.modulatable) {
      lines.push('Drop a cable here to modulate');
    }
    lines.push('Drag to change · shift for fine · double-click resets');
    this.dial.title = lines.join('\n');
  }

  private shown(value: number): string {
    if (this.o.musical === 'vco') {
      return this.pitchWasConnected ? formatVcoTune(value) : formatBaseHz(value);
    }
    if (this.o.musical === 'macro-coarse') return noteAndCents(60 + value);
    return text(this.o.param, value);
  }

  // ---- gestures ---------------------------------------------------------

  private attachDrag(): void {
    const p = this.travel;
    this.dial.addEventListener('pointerdown', e => {
      if (e.button !== 0) return;
      e.preventDefault(); e.stopPropagation();
      this.dial.setPointerCapture(e.pointerId);
      this.dial.focus({ preventScroll: true });
      let startY = e.clientY;
      const startNorm = valueToNorm(p, this.get());
      this.root.classList.add('dragging');
      let turned = false;

      const move = (ev: PointerEvent) => {
        if (ev.pointerId !== e.pointerId) return;
        // A finger's first pixels are jitter or a long press: they write nothing, and the turn starts
        // from where it passed them.
        if (!turned && Math.abs(ev.clientY - startY) > 8) {
          turned = true;
          if (ev.pointerType === 'touch') startY = ev.clientY;
        }
        if (!turned && ev.pointerType === 'touch') return;
        // 180 px of travel covers the full range; shift is ~4.6x finer (≈830 px).
        const scale = (ev.shiftKey ? 0.217 : 1) / 180;
        const n = clamp01(startNorm + (startY - ev.clientY) * scale);
        this.set(normToValue(p, n), false);
        this.refresh();
        this.onTouch?.(this.get());
      };
      const up = (end: PointerEvent) => {
        this.dial.removeEventListener('pointermove', move);
        this.dial.removeEventListener('pointerup', up);
        this.dial.removeEventListener('pointercancel', up);
        this.root.classList.remove('dragging');
        // A press taken over before it turned anything (long press, pinch) writes nothing.
        if (end.type === 'pointercancel' && !turned) return;
        this.set(this.get(), true);
      };
      this.dial.addEventListener('pointermove', move);
      this.dial.addEventListener('pointerup', up);
      this.dial.addEventListener('pointercancel', up);
    });
  }

  private attachKeys(): void {
    const p = this.travel;
    this.dial.addEventListener('keydown', e => {
      const keys = ['ArrowUp', 'ArrowRight', 'ArrowDown', 'ArrowLeft', 'Home', 'End', 'PageUp', 'PageDown'];
      if (!keys.includes(e.key)) return;
      e.preventDefault();
      const n = valueToNorm(p, this.get());
      const fine = e.shiftKey ? 0.002 : 0.01;
      let next = n;
      switch (e.key) {
        case 'ArrowUp': case 'ArrowRight': next = n + fine; break;
        case 'ArrowDown': case 'ArrowLeft': next = n - fine; break;
        case 'PageUp': next = n + 0.1; break;
        case 'PageDown': next = n - 0.1; break;
        case 'Home': next = 0; break;
        case 'End': next = 1; break;
      }
      this.set(normToValue(p, clamp01(next)), true);
      this.refresh();
      this.onTouch?.(this.get());
    });
  }

  private attachWheel(): void {
    const p = this.travel;
    this.dial.addEventListener('wheel', e => {
      e.preventDefault(); e.stopPropagation();
      const n = valueToNorm(p, this.get());
      const delta = (e.deltaY > 0 ? -1 : 1) * (e.shiftKey ? 0.004 : 0.02);
      this.set(normToValue(p, clamp01(n + delta)), true);
      this.refresh();
      this.onTouch?.(this.get());
    }, { passive: false });
  }

  private promptValue(): void {
    const p = this.o.param;
    const input = el('input', 'readout-input') as HTMLInputElement;
    input.value = this.o.musical === 'vco' && this.pitchWasConnected
      ? formatVcoTune(this.get()) : displayValue(p, this.get());
    input.dataset.testid = `readout-input-${this.o.moduleId}-${p.id}`;
    input.setAttribute('aria-label', `${p.name} value`);
    this.readout.replaceWith(input);
    input.focus(); input.select();
    let done = false;
    const finish = (apply: boolean) => {
      if (done) return;
      done = true;
      if (apply) {
        const tuned = this.o.musical === 'vco' && this.pitchWasConnected ? parseVcoTune(input.value) : null;
        const v = tuned === null ? parseTyped(p, input.value, this.get()) : quantize(p, tuned);
        if (v !== null) { this.set(v, true); this.onTouch?.(v); }
      }
      input.replaceWith(this.readout);
      this.refresh();
    };
    input.addEventListener('keydown', e => {
      if (e.key === 'Enter') { e.preventDefault(); finish(true); }
      if (e.key === 'Escape') { e.preventDefault(); finish(false); }
    });
    input.addEventListener('blur', () => finish(true));
  }
}

/* ---- geometry and labels ----------------------------------------------- */

const ang = (n: number) => START + clamp01(n) * SWEEP;

function pol(c: number, r: number, deg: number): [number, number] {
  const a = ((deg - 90) * Math.PI) / 180;
  return [c + r * Math.cos(a), c + r * Math.sin(a)];
}

function arcPath(c: number, r: number, a0: number, a1: number): string {
  const [x0, y0] = pol(c, r, a0), [x1, y1] = pol(c, r, a1);
  return `M${x0.toFixed(2)} ${y0.toFixed(2)}A${r} ${r} 0 ${a1 - a0 > 180 ? 1 : 0} 1 ${x1.toFixed(2)} ${y1.toFixed(2)}`;
}

function radial(c: number, r0: number, r1: number, a: number): string {
  const [x0, y0] = pol(c, r0, a), [x1, y1] = pol(c, r1, a);
  return `M${x0.toFixed(2)} ${y0.toFixed(2)}L${x1.toFixed(2)} ${y1.toFixed(2)}`;
}

/** Major marks, in travel 0..1: decades for log Hz, otherwise ends + centre (L: tenths). */
function scaleMarks(p: ModuleParam, tier: KnobTier): number[] {
  if (p.taper === 'log' && p.minimum > 0) {
    const out = [0];
    for (let d = Math.pow(10, Math.ceil(Math.log10(p.minimum))); d < p.maximum; d *= 10) {
      const n = valueToNorm(p, d);
      if (n > 0.04 && n < 0.96) out.push(n);
    }
    out.push(1);
    return out;
  }
  if (tier === 'L') return [0, 0.25, 0.5, 0.75, 1];
  return [0, 0.5, 1];
}

/** Value text as a knob shows it (for a pane's display line). */
export function knobText(p: ModuleParam, v: number): string { return text(p, v); }

/** Tidy scale label: 20, 100, 1k, 20k. */
function shortLabel(p: ModuleParam, raw: number): string {
  const v = Math.abs(raw) >= 10 ? Math.round(raw) : raw;
  const a = Math.abs(v);
  if (p.unit === 'Hz' && a >= 1000) return `${+(v / 1000).toFixed(a >= 10000 ? 0 : 1)}k`;
  if (p.unit === '' && p.maximum <= 2 && p.minimum >= -1) return String(Math.round(v * 100));
  if (p.unit === 's' && a < 1) return `${Math.round(v * 1000)}m`;
  return String(+v.toFixed(a < 10 ? 1 : 0));
}

function text(p: ModuleParam, v: number): string {
  const f = formatValue(p, v);
  return f.unit === "%" ? `${f.text}%` : f.unit ? `${f.text} ${f.unit}` : f.text;
}

const clamp01 = (n: number) => (n < 0 ? 0 : n > 1 ? 1 : n);
const round = (n: number) => Math.round(n * 1e6) / 1e6;
const pct = (n: number) => {
  const r = Math.round(n * 100);
  return r === 0 ? '0%' : `${r > 0 ? '+' : '−'}${Math.abs(r)}%`;
};
