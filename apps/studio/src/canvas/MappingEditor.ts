// SPDX-License-Identifier: GPL-3.0-only
import { deriveModulations, moduleName, paramName, replacesKnob, sourceName, sourceSpan, type Mapping, type MappingView } from '../app/mappings';
import { el } from '../app/dom';
import type { ModuleRegistry } from '../modules/registry';
import { formatValue, normToValue } from '../modules/registry';
import type { PatchDoc } from '../patch/PatchDoc';
import type { Connection, Endpoint } from '../patch/types';
import { connKey } from '../patch/types';
import { signedPercent } from './MapLabels';

export interface MappingEditorHost {
  doc: PatchDoc;
  registry: ModuleRegistry;
  commitModAmount(c: Connection, amount: number, commit: boolean): void;
  flip(c: Connection): void;
  remove(c: Connection): void;
  setView(c: Connection, view: MappingView): void;
  /** Start "Map from a source…" for this parameter. */
  addSource(to: Endpoint): void;
  peek(c: Connection | null): void;
}

/** Everything that moves one parameter, next to its knob: amount, direction, cable or label, remove. */
export class MappingEditor {
  readonly root = el('div', 'map-editor');
  private target: Endpoint | null = null;
  private keys = '';
  private rows = new Map<string, (m: Mapping) => void>();
  private note = el('div', 'map-editor-note');

  constructor(private readonly h: MappingEditorHost) {
    this.root.hidden = true;
    this.root.dataset.testid = 'map-editor';
    this.root.setAttribute('role', 'dialog');
    h.doc.on(() => { if (this.target) queueMicrotask(() => this.refresh()); });
  }

  open(target: Endpoint, anchor: HTMLElement): void {
    this.close();
    this.target = target;
    this.keys = '';
    this.root.hidden = false;
    this.refresh();
    if (!this.target) return;
    const r = anchor.getBoundingClientRect(), w = this.root.offsetWidth, h = this.root.offsetHeight;
    const below = r.bottom + 6 + h < window.innerHeight - 8;
    this.root.style.left = `${Math.max(8, Math.min(window.innerWidth - w - 8, r.left + r.width / 2 - w / 2))}px`;
    this.root.style.top = `${below ? r.bottom + 6 : Math.max(8, r.top - h - 6)}px`;
    window.addEventListener('pointerdown', this.outside, true);
    window.addEventListener('keydown', this.key, true);
    window.addEventListener('wheel', this.outside, true); // the canvas would zoom away from under it
  }

  close(): void {
    if (!this.target) return;
    this.target = null;
    this.root.hidden = true;
    this.h.peek(null);
    window.removeEventListener('pointerdown', this.outside, true);
    window.removeEventListener('keydown', this.key, true);
    window.removeEventListener('wheel', this.outside, true);
  }

  private outside = (e: Event) => { if (!this.root.contains(e.target as Node)) this.close(); };
  private key = (e: KeyboardEvent) => { if (e.key === 'Escape') { e.stopPropagation(); this.close(); } };

  private refresh(): void {
    const t = this.target;
    if (!t) return;
    const patch = this.h.doc.view(), reg = this.h.registry;
    const mods = deriveModulations(patch, reg).filter(m => m.connection.to.module === t.module && m.connection.to.port === t.port);
    if (!mods.length) { this.close(); return; }
    const keys = mods.map(m => connKey(m.connection)).join();
    if (keys !== this.keys) {
      this.keys = keys;
      this.rows.clear();
      const head = el('div', 'map-editor-head');
      head.append(el('strong', '', paramName(patch, reg, t)), ` ${moduleName(patch, reg, t.module)}`);
      const add = el('button', 'map-editor-add', 'Add a source…') as HTMLButtonElement;
      add.type = 'button'; add.dataset.testid = 'map-add-source';
      add.addEventListener('click', () => { this.close(); this.h.addSource(t); });
      this.root.replaceChildren(head, ...mods.map(m => this.row(m)), this.note, add);
    }
    for (const m of mods) this.rows.get(connKey(m.connection))?.(m);

    const p = mods[0].parameter, n = mods[0].min;
    let lo = n, hi = n;
    for (const m of mods) {
      const ends = sourceSpan(patch, reg, m.connection.from).map(s => s * m.amount);
      lo += Math.min(...ends); hi += Math.max(...ends);
    }
    const show = (x: number) => { const f = formatValue(p, normToValue(p, Math.max(0, Math.min(1, x)))); return f.text + (f.unit === '%' ? '%' : f.unit ? ' ' + f.unit : ''); };
    const lock = mods.find(replacesKnob);
    this.note.textContent = `Moves between ${show(lo)} and ${show(hi)}.` +
      (lock ? ` ${sourceName(patch, reg, lock.connection.from)} sweeps the whole range, so the knob itself is locked. Lower the amount to free it.` : '');
  }

  private row(first: Mapping): HTMLElement {
    const c = first.connection, name = sourceName(this.h.doc.view(), this.h.registry, c.from);
    const row = el('div', 'map-editor-row');
    row.dataset.testid = 'map-editor-row';
    row.addEventListener('pointerenter', () => this.h.peek(c));
    row.addEventListener('pointerleave', () => this.h.peek(null));
    const amount = el('input', 'map-amount') as HTMLInputElement;
    amount.type = 'range'; amount.min = '-100'; amount.max = '100'; amount.step = '1';
    amount.dataset.testid = 'map-amount';
    amount.setAttribute('aria-label', `Amount of ${name}`);
    amount.title = 'How far it moves the knob, and which way';
    amount.addEventListener('input', () => this.h.commitModAmount(c, Number(amount.value) / 100, false));
    amount.addEventListener('change', () => this.h.commitModAmount(c, Number(amount.value) / 100, true));
    const value = el('span', 'map-editor-value');
    const button = (cls: string, testid: string, run: () => void) => {
      const b = el('button', cls) as HTMLButtonElement;
      b.type = 'button'; b.dataset.testid = testid;
      b.addEventListener('click', run);
      return b;
    };
    const flip = button('map-editor-btn', 'map-flip', () => this.h.flip(c));
    flip.textContent = 'Flip'; flip.title = 'Turn the direction around';
    const view = button('map-editor-btn', 'map-view', () =>
      this.h.setView(c, this.h.doc.mappingView(c) === 'label' ? 'cable' : 'label'));
    view.textContent = 'Cable'; view.title = 'Draw this one as a cable';
    const remove = button('map-editor-btn', 'map-remove', () => this.h.remove(c));
    remove.textContent = 'Remove';
    const tools = el('div', 'map-editor-tools');
    tools.append(flip, view, remove);
    row.append(el('span', 'map-editor-name', name), value, amount, tools);
    this.rows.set(connKey(c), m => {
      if (document.activeElement !== amount || Math.abs(Number(amount.value) - m.amount * 100) >= 1) amount.value = String(Math.round(m.amount * 100));
      value.textContent = signedPercent(m.amount);
      flip.setAttribute('aria-pressed', String(m.amount < 0));
      view.setAttribute('aria-pressed', String(this.h.doc.mappingView(c) === 'cable'));
    });
    return row;
  }
}
