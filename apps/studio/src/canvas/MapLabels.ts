// SPDX-License-Identifier: GPL-3.0-only
import { deriveModulations, outputTargets, paramName, sourceName, type Mapping } from '../app/mappings';
import { el } from '../app/dom';
import type { PanelHost } from '../panels/PanelBuilder';
import { findParam, outputs } from '../modules/registry';
import type { ModuleDescriptor } from '../modules/types';
import type { Connection } from '../patch/types';
import { connKey } from '../patch/types';
import './map-labels.css';

/** Lines listed on a card before the rest fold into "+n more". */
const LINES_SHOWN = 4;
/** Pixels of drag for the whole -100..100 % of an amount. */
const DRAG_TRAVEL = 250;

export const signedPercent = (n: number): string => {
  const r = Math.round(n * 100);
  return `${r > 0 ? '+' : r < 0 ? '−' : ''}${Math.abs(r)}%`;
};

/** Every control on a card that stands for a parameter: knobs, sliders, faders, number fields, segments. */
export const controlsOf = (root: HTMLElement): HTMLElement[] =>
  [...root.querySelectorAll<HTMLElement>('[data-param]:not(.port)')];

/**
 * The mapping text on one card, for every modulation not drawn as a cable. Under each target control: a label per source with its amount (drag it to
 * change the amount, click it for the editor). At the bottom of the card: modulated parameters that have no
 * control of their own, and what this module's outputs move without a cable. Macros write their own lines.
 */
export class MapLabels {
  private readonly strip = el('div', 'map-strip');
  private readonly groups: HTMLElement[] = [];
  private readonly padded: HTMLElement[] = [];
  private drawn = '[]';
  private open = false;
  private readonly watch: MutationObserver;
  private readonly slots = new WeakMap<HTMLElement, number>();
  private slotCount = 0;

  constructor(private readonly card: HTMLElement, body: HTMLElement, private readonly host: PanelHost,
    private readonly moduleId: number, private readonly d: ModuleDescriptor | null, private readonly changed: () => void) {
    this.strip.hidden = true;
    this.strip.dataset.testid = `map-strip-${moduleId}`;
    body.append(this.strip);
    // Some controls stand for another parameter after a click (Sound Field's sliders follow the chosen cloud).
    this.watch = new MutationObserver(() => { if (this.refresh()) this.changed(); });
    this.watch.observe(card, { subtree: true, attributeFilter: ['data-param'] });
  }

  destroy(): void { this.watch.disconnect(); }

  /** Tells one control from another between two refreshes. */
  private slot(e: HTMLElement | null): number {
    if (!e) return 0;
    if (!this.slots.has(e)) this.slots.set(e, ++this.slotCount);
    return this.slots.get(e)!;
  }

  /** Returns true when a label came, went or changed its text, so the card must be measured again. */
  refresh(): boolean {
    if (!this.d || this.d.id === 'essentials.macro') return false;
    const { doc, registry } = this.host, patch = doc.view(), id = this.moduleId;
    const all = deriveModulations(patch, registry).filter(m => doc.mappingView(m.connection) === 'label');
    const into = all.filter(m => m.connection.to.module === id);
    const from = all.filter(m => m.connection.from.module === id);
    const names = new Map([...into, ...from].map(m => [m, this.describe(m)] as const));
    const control = (param: string) => this.card.querySelector<HTMLElement>(`[data-param="${CSS.escape(param)}"]:not(.port)`);
    const state = JSON.stringify([[...names].map(([m, n]) => [connKey(m.connection), n, m.amount]), this.open,
      into.map(m => this.slot(control(m.connection.to.port)))]);
    if (state === this.drawn) return false;
    this.drawn = state;

    for (const g of this.groups.splice(0)) g.remove();
    const lines: HTMLElement[] = [];
    for (const param of new Set(into.map(m => m.connection.to.port))) {
      const mine = into.filter(m => m.connection.to.port === param);
      const at = control(param);
      if (at) {
        const group = el('div', 'map-chips');
        group.dataset.testid = `map-chips-${id}-${param}`;
        group.append(...mine.map(m => this.chip(m, names.get(m)!)));
        at.append(group);
        group.classList.toggle('hung', !!at.parentElement?.matches('.panel-row:not(.slider-stack)'));
        this.groups.push(group);
      } else lines.push(...mine.map(m => this.line(m, `${paramName(patch, registry, m.connection.to)} ← ${names.get(m)!}`)));
    }
    // The first output goes without saying, as in `sourceName`; the others, and every CC or OSC row, say which they are.
    const outs = outputs(this.d).filter(p => p.kind === 'signal');
    for (const m of from) {
      const i = outs.findIndex(p => p.id === m.connection.from.port);
      const row = m.source.kind === 'mod' ? '' : sourceName(patch, registry, m.connection.from).replace(/^OSC /, '');
      lines.push(this.line(m, `${row ? row + ' ' : i > 0 ? outs[i].name + ' ' : ''}→ ${names.get(m)!}`));
    }
    const shown = this.open || lines.length <= LINES_SHOWN ? lines : lines.slice(0, LINES_SHOWN - 1);
    if (lines.length > LINES_SHOWN) {
      const more = el('button', 'map-more', this.open ? 'show less' : `+${lines.length - shown.length} more`) as HTMLButtonElement;
      more.type = 'button';
      more.addEventListener('pointerdown', e => e.stopPropagation());
      more.addEventListener('click', () => { this.open = !this.open; if (this.refresh()) this.changed(); });
      this.strip.replaceChildren(...shown, more);
    } else this.strip.replaceChildren(...shown);
    this.strip.hidden = !lines.length;
    return true;
  }

  /**
   * Rows line their knobs up at the bottom, so a label in the flow would lift its knob above the others.
   * Labels hang under the row instead, and every control on that line gets the room. Called before measuring.
   */
  layout(): void {
    for (const e of this.padded.splice(0)) e.style.marginBottom = '';
    const rows = new Map<HTMLElement, HTMLElement[]>();
    for (const g of this.groups) if (g.classList.contains('hung')) {
      const row = g.parentElement!.parentElement!;
      rows.set(row, [...rows.get(row) ?? [], g]);
    }
    const room: [HTMLElement, number][] = [];
    for (const [row, groups] of rows) {
      const bottom = (e: HTMLElement) => Math.round(e.offsetTop + e.offsetHeight);
      for (const child of row.children as Iterable<HTMLElement>) {
        const h = Math.max(0, ...groups.filter(g => Math.abs(bottom(g.parentElement!) - bottom(child)) < 4).map(g => g.offsetHeight));
        if (h) room.push([child, h + 4]);
      }
    }
    for (const [e, h] of room) { e.style.marginBottom = `${h}px`; this.padded.push(e); }
  }

  /** The other end's name: the source for a modulation coming in, "Cutoff PAD filter" for one going out. */
  private describe(m: Mapping): string {
    const { doc, registry } = this.host, patch = doc.view(), c = m.connection;
    if (c.to.module === this.moduleId) return sourceName(patch, registry, c.from);
    const t = outputTargets({ ...patch, connections: [c] }, registry, c.from)[0];
    return t ? `${t.param} ${t.module}` : c.to.port;
  }

  private chip(m: Mapping, name: string): HTMLElement {
    const b = el('button', 'map-chip') as HTMLButtonElement;
    b.type = 'button';
    b.dataset.testid = `map-chip-${this.moduleId}-${m.connection.to.port}`;
    b.append(el('span', '', name), el('b', '', signedPercent(m.amount)));
    b.title = `${name} moves this by ${signedPercent(m.amount)} of its range.\nDrag up or down to change it, click for more.`;
    attachAmountGesture(b, this.host, m.connection, () => this.host.editMappings?.(m.connection.to, b));
    return b;
  }

  private line(m: Mapping, text: string): HTMLElement {
    const b = el('button', 'map-line') as HTMLButtonElement;
    b.type = 'button';
    b.append(el('span', '', text), el('b', '', signedPercent(m.amount)));
    b.title = `${text}  ${signedPercent(m.amount)}\nDrag up or down to change it, click for more.`;
    attachAmountGesture(b, this.host, m.connection, () => this.host.editMappings?.(m.connection.to, b));
    return b;
  }
}

/** Drag up/down for the amount (Shift for fine), click to open, hover to see the cable the label stands for. */
export function attachAmountGesture(b: HTMLElement, host: PanelHost, c: Connection, click: () => void): void {
  const now = () => host.doc.connections.find(x => connKey(x) === connKey(c))?.amount ?? 0;
  b.dataset.key = connKey(c);
  b.addEventListener('pointerenter', () => host.peekCable?.(c));
  b.addEventListener('pointerleave', () => host.peekCable?.(null));
  b.addEventListener('pointerdown', e => {
    if (e.button !== 0) return;
    e.preventDefault(); e.stopPropagation();
    const y = e.clientY, start = now();
    let moved = false;
    const move = (ev: PointerEvent) => {
      if (ev.pointerId !== e.pointerId || (!moved && Math.abs(ev.clientY - y) < 4)) return;
      moved = true;
      const step = (y - ev.clientY) * (ev.shiftKey ? 0.2 : 1) * 2 / DRAG_TRAVEL;
      host.commitModAmount(c, Math.max(-1, Math.min(1, Math.round((start + step) * 100) / 100)), false);
    };
    const up = (ev: PointerEvent) => {
      if (ev.pointerId !== e.pointerId) return;
      window.removeEventListener('pointermove', move);
      window.removeEventListener('pointerup', up);
      window.removeEventListener('pointercancel', up);
      if (moved) host.commitModAmount(c, now(), true);
      else if (ev.type === 'pointerup') click();
    };
    window.addEventListener('pointermove', move);
    window.addEventListener('pointerup', up);
    window.addEventListener('pointercancel', up);
  });
  // Enter and Space click a focused button; a pointer click was handled above.
  b.addEventListener('click', e => { if (e.detail === 0) click(); });
}

/** Parameters a module can have mapped, in catalogue order, with or without a control on the card. */
export const mappableParams = (d: ModuleDescriptor) => d.parameters.filter(p => p.modulatable);
export const isMappable = (d: ModuleDescriptor | undefined, param: string): boolean =>
  !!(d && findParam(d, param)?.modulatable);
