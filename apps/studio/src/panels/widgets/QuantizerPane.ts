// SPDX-License-Identifier: GPL-3.0-only
import type { PaneContext, Pane } from '../panes';
import { el } from '../../app/dom';
import { PC_NAMES } from '../../groove/chords';
import { SCALE_NAMES, CUSTOM, absMask } from '../../theory/scales';
import './quantizer.css';

const GROUPS: { label: string; scales: number[] }[] = [
  { label: 'Major & minor', scales: [1, 2, 3] },
  { label: 'Modes', scales: [4, 5, 6, 7, 8] },
  { label: 'Other', scales: [9, 10, 11, 12, 0, 13] },
];
const NOTE_IDS = Array.from({ length: 12 }, (_, k) => `n${k}`);
const RING = 148, DOT = 24;

const signed = (n: number) => (n > 0 ? '+' : n < 0 ? '\u2212' : '') + Math.abs(n);

/** Midi note to a name with its octave (middle C = C4). */
export function noteLabel(midi: number): string {
  return PC_NAMES[((midi % 12) + 12) % 12] + (Math.floor(midi / 12) - 1);
}

/** Quantizer card: a 12-note ring, root chips, scale name picker and shift/octave steppers. */
export class QuantizerPane implements Pane {
  readonly root = el('div', 'qnt-pane');
  private readonly title = el('div', 'qnt-title');
  private readonly live = el('div', 'qnt-live', '\u2014');
  private readonly dots: HTMLButtonElement[] = [];
  private readonly chips: HTMLButtonElement[] = [];
  private readonly scaleBtn = el('button', 'qnt-scale') as HTMLButtonElement;
  private readonly steppers = new Map<string, HTMLElement>();
  private popover: HTMLElement | null = null;
  private offTicker: () => void;
  private lastMask = 0;
  private offDoc = () => {};

  constructor(private readonly c: PaneContext) {
    const ring = el('div', 'qnt-ring');
    ring.style.width = ring.style.height = RING + 'px';
    for (let p = 0; p < 12; p++) {
      const a = (p / 12) * 2 * Math.PI;
      const r = (RING - DOT) / 2;
      const d = el('button', 'qnt-dot', PC_NAMES[p]) as HTMLButtonElement;
      d.type = 'button';
      d.dataset.testid = `qnt-note-${p}`;
      d.style.left = RING / 2 + Math.sin(a) * r - DOT / 2 + 'px';
      d.style.top = RING / 2 - Math.cos(a) * r - DOT / 2 + 'px';
      d.addEventListener('click', () => this.toggleNote(p));
      this.dots.push(d);
      ring.append(d);
    }
    const centre = el('div', 'qnt-centre');
    this.title.dataset.testid = 'qnt-title';
    centre.append(this.title, this.live);
    this.live.dataset.testid = 'qnt-live';
    ring.append(centre);

    const chipRows = el('div', 'qnt-chips');
    for (let p = 0; p < 12; p++) {
      const b = el('button', 'qnt-chip', PC_NAMES[p]) as HTMLButtonElement;
      b.type = 'button';
      b.dataset.testid = `qnt-root-${p}`;
      b.addEventListener('click', () => this.c.setValue('root', p, true));
      this.chips.push(b);
      chipRows.append(b);
    }

    const picker = el('div', 'qnt-picker');
    const prev = el('button', 'qnt-arrow', '\u2039') as HTMLButtonElement;
    const next = el('button', 'qnt-arrow', '\u203a') as HTMLButtonElement;
    for (const [b, n, label] of [[prev, 'prev', 'Previous scale'], [next, 'next', 'Next scale']] as const) {
      b.type = 'button'; b.dataset.testid = `qnt-scale-${n}`; b.setAttribute('aria-label', label);
    }
    prev.addEventListener('click', () => this.stepScale(-1));
    next.addEventListener('click', () => this.stepScale(1));
    this.scaleBtn.type = 'button';
    this.scaleBtn.dataset.testid = 'qnt-scale';
    this.scaleBtn.addEventListener('click', () => (this.popover ? this.closePopover() : this.openPopover()));
    picker.append(prev, this.scaleBtn, next);

    const steps = el('div', 'qnt-steps');
    steps.append(this.stepper('shift', -7, 7, v => signed(v) + '\u00b0'), this.stepper('octave', -3, 3, v => signed(v) + ' oct'));

    this.root.append(ring, chipRows, picker, steps);
    this.offTicker = c.ticker.bind(c.moduleId, t => this.onTelemetry(t.readouts?.[c.moduleId]));
    this.refresh();
  }

  private num(id: string): number { return Math.round(this.c.getValue(id)); }

  private customMask(): number {
    let m = 0;
    NOTE_IDS.forEach((id, k) => { if (this.num(id)) m |= 1 << k; });
    return m;
  }

  private toggleNote(p: number): void {
    const scale = this.num('scale');
    if (scale === CUSTOM) {
      this.c.setValue(NOTE_IDS[p], this.num(NOTE_IDS[p]) ? 0 : 1, true);
      return;
    }
    // Convert to Custom: copy the shown notes, flip the clicked one, then switch the scale (the only commit).
    const mask = absMask(scale, this.num('root')) ^ (1 << p);
    NOTE_IDS.forEach((id, k) => this.c.setValue(id, (mask >> k) & 1, false));
    this.c.setValue('scale', CUSTOM, true);
  }

  private stepScale(d: number): void {
    const n = SCALE_NAMES.length;
    this.c.setValue('scale', (this.num('scale') + d + n) % n, true);
  }

  private stepper(id: string, lo: number, hi: number, fmt: (v: number) => string): HTMLElement {
    const box = el('div', 'qnt-step');
    box.dataset.testid = `qnt-${id}`;
    const dec = el('button', 'qnt-arrow', '\u2039') as HTMLButtonElement;
    const inc = el('button', 'qnt-arrow', '\u203a') as HTMLButtonElement;
    const val = el('span', 'qnt-step-val');
    val.dataset.testid = `qnt-${id}-value`;
    for (const b of [dec, inc]) b.type = 'button';
    const clamp = (v: number) => Math.max(lo, Math.min(hi, v));
    dec.addEventListener('click', () => this.c.setValue(id, clamp(this.num(id) - 1), true));
    inc.addEventListener('click', () => this.c.setValue(id, clamp(this.num(id) + 1), true));
    // Dragging the value vertically: up raises it, one step per 10 px.
    val.addEventListener('pointerdown', e => {
      val.setPointerCapture(e.pointerId);
      const y0 = e.clientY, v0 = this.num(id);
      let last = v0, moved = false;
      const move = (m: PointerEvent) => {
        const v = clamp(v0 + Math.round((y0 - m.clientY) / 10));
        if (v !== last) { last = v; moved = true; this.c.setValue(id, v, false); this.refresh(); }
      };
      const up = () => {
        val.removeEventListener('pointermove', move);
        val.removeEventListener('pointerup', up);
        val.removeEventListener('pointercancel', up);
        if (moved) this.c.setValue(id, last, true);
      };
      val.addEventListener('pointermove', move);
      val.addEventListener('pointerup', up);
      val.addEventListener('pointercancel', up);
    });
    box.append(dec, val, inc);
    this.steppers.set(id, val);
    (val as HTMLElement & { fmt?: (v: number) => string }).fmt = fmt;
    return box;
  }

  private openPopover(): void {
    const pop = el('div', 'qnt-popover');
    pop.dataset.testid = 'qnt-popover';
    const cur = this.num('scale');
    for (const g of GROUPS) {
      pop.append(el('div', 'qnt-pop-label', g.label));
      for (const s of g.scales) {
        const b = el('button', 'qnt-pop-item' + (s === cur ? ' on' : ''), SCALE_NAMES[s]) as HTMLButtonElement;
        b.type = 'button';
        b.dataset.testid = `qnt-scale-${s}`;
        b.addEventListener('click', () => { this.c.setValue('scale', s, true); this.closePopover(); });
        pop.append(b);
      }
    }
    document.body.append(pop);
    const r = this.scaleBtn.getBoundingClientRect();
    const h = pop.offsetHeight;
    pop.style.left = Math.max(4, Math.min(window.innerWidth - pop.offsetWidth - 4, r.left)) + 'px';
    pop.style.top = (r.bottom + h + 8 > window.innerHeight ? Math.max(4, r.top - h - 4) : r.bottom + 4) + 'px';
    this.popover = pop;
    const away = (e: Event) => { if (!pop.contains(e.target as Node) && e.target !== this.scaleBtn) this.closePopover(); };
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') this.closePopover(); };
    setTimeout(() => {
      document.addEventListener('pointerdown', away, true);
      document.addEventListener('keydown', key, true);
    });
    this.offDoc = () => {
      document.removeEventListener('pointerdown', away, true);
      document.removeEventListener('keydown', key, true);
    };
  }

  private closePopover(): void {
    this.popover?.remove();
    this.popover = null;
    this.offDoc();
    this.offDoc = () => {};
  }

  private onTelemetry(v: Record<string, number> | undefined): void {
    const note = v?.note, mask = v?.mask;
    if (note === undefined || mask === undefined || note < 0) {
      this.live.textContent = '\u2014';
      this.live.classList.remove('on');
      this.paintSounding(0);
      return;
    }
    this.live.textContent = '\u2192 ' + noteLabel(Math.round(note));
    this.live.classList.add('on');
    this.paintSounding(Math.round(mask));
  }

  private paintSounding(mask: number): void {
    this.dots.forEach((d, p) => {
      const on = (mask >> p) & 1;
      const was = (this.lastMask >> p) & 1;
      d.classList.toggle('sounding', !!on);
      if (on && !was) {
        d.classList.remove('flash');
        void d.offsetWidth; // restart the 240 ms flash
        d.classList.add('flash');
      }
    });
    this.lastMask = mask;
  }

  refresh(): void {
    const scale = this.num('scale'), root = this.num('root');
    const custom = scale === CUSTOM;
    const mask = custom ? this.customMask() : absMask(scale, root);
    this.title.replaceChildren();
    if (custom) this.title.append(el('span', 'qnt-name', 'Custom'));
    else this.title.append(el('span', 'qnt-root', PC_NAMES[root]), ' ', el('span', 'qnt-name', SCALE_NAMES[scale]));
    this.dots.forEach((d, p) => {
      const inScale = (mask >> p) & 1;
      d.classList.toggle('in', !!inScale);
      d.classList.toggle('is-root', !custom && p === root);
      d.setAttribute('aria-pressed', inScale ? 'true' : 'false');
      d.setAttribute('aria-label', PC_NAMES[p] + (inScale ? ' in scale' : ' out of scale'));
    });
    this.chips.forEach((b, p) => b.classList.toggle('on', p === root));
    this.root.classList.toggle('custom', custom);
    this.scaleBtn.textContent = SCALE_NAMES[scale] + ' \u25be';
    for (const [id, val] of this.steppers) {
      const f = (val as HTMLElement & { fmt?: (v: number) => string }).fmt!;
      val.textContent = f(this.num(id));
    }
  }

  destroy(): void {
    this.offTicker();
    this.closePopover();
  }
}
