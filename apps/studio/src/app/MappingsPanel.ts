// SPDX-License-Identifier: GPL-3.0-only
import type { ModuleRegistry } from '../modules/registry';
import { normToValue } from '../modules/registry';
import type { PatchDoc } from '../patch/PatchDoc';
import type { Connection } from '../patch/types';
import { connKey } from '../patch/types';
import { el } from './dom';
import { deriveMappings, nodeBudget, type Mapping } from './mappings';

export interface MappingsPanelHost {
  doc: PatchDoc;
  registry: ModuleRegistry;
  editRange(c: Connection, end: 'min' | 'max', normalized: number): Promise<void>;
  removeMapping(c: Connection): Promise<void>;
  addPage(): Promise<void>;
  selectModule(id: number): void;
  setShowMappings(on: boolean): void;
  fail(err: unknown): void;
}

/** The docked Mappings panel (0024 3.6): list, ranges, invert, remove, nodes n/64. */
export class MappingsPanel {
  readonly root = el('aside', 'mappings-panel');
  private list = el('div', 'mappings-list');
  private budget = el('div', 'mappings-budget');
  private filter = el('input', 'mappings-filter') as HTMLInputElement;
  private open = false;
  private selected: string | null = null;

  constructor(private readonly h: MappingsPanelHost) {
    this.root.dataset.testid = 'mappings-panel';
    this.root.hidden = true;
    const head = el('div', 'mappings-head');
    head.append(el('strong', '', 'Mappings'));
    const close = el('button', 'mappings-close', '×') as HTMLButtonElement;
    close.type = 'button'; close.setAttribute('aria-label', 'Close mappings');
    close.addEventListener('click', () => this.toggle(false));
    head.append(close);
    this.filter.type = 'search'; this.filter.placeholder = 'Filter'; this.filter.setAttribute('aria-label', 'Filter mappings');
    this.filter.addEventListener('input', () => this.render());
    const show = el('label', 'mappings-show');
    const box = el('input') as HTMLInputElement;
    box.type = 'checkbox'; box.dataset.testid = 'show-mappings';
    box.addEventListener('change', () => h.setShowMappings(box.checked));
    show.append(box, ' Show mappings');
    const add = el('button', 'mappings-add', 'Add Macro page') as HTMLButtonElement;
    add.type = 'button'; add.dataset.testid = 'mappings-add-page';
    add.addEventListener('click', () => void h.addPage().catch(e => h.fail(e)));
    this.budget.dataset.testid = 'mappings-budget';
    this.root.append(head, this.filter, show, this.list, add, this.budget);
    h.doc.on(() => { if (this.open) this.render(); });
  }

  isOpen(): boolean { return this.open; }
  toggle(on = !this.open): boolean {
    this.open = on;
    this.root.hidden = !on;
    document.body.classList.toggle('mappings-open', on);
    if (on) this.render();
    return on;
  }

  /** Map mode: clicking an owned parameter selects its row (0024 §3.7). */
  selectRow(key: string): void {
    this.selected = key;
    this.render();
    this.list.querySelector<HTMLElement>('[aria-selected="true"]')?.scrollIntoView({ block: 'nearest' });
  }

  private render(): void {
    const patch = this.h.doc.toJSON();
    const q = this.filter.value.trim().toLowerCase();
    const rows = deriveMappings(patch, this.h.registry);
    this.list.replaceChildren();
    for (const m of rows) {
      const target = this.targetLabel(m);
      if (q && !(m.source.label + ' ' + target).toLowerCase().includes(q)) continue;
      this.list.append(this.row(m, target));
    }
    const b = nodeBudget(patch);
    this.budget.textContent = `nodes ${b.used}/${b.cap}`;
  }

  private targetLabel(m: Mapping): string {
    const id = m.connection.to.module;
    const mod = this.h.doc.modules.get(id);
    const d = mod && this.h.registry.get(mod.module);
    return (this.h.doc.label(id) ?? d?.name ?? mod?.module ?? '#' + id) + ' · ' + m.parameter.name;
  }

  private row(m: Mapping, target: string): HTMLElement {
    const row = el('div', 'mapping-row');
    row.dataset.testid = 'mapping-row';
    const src = el('span', 'mapping-source', m.source.label);
    const tgt = el('button', 'mapping-target', target) as HTMLButtonElement;
    tgt.type = 'button';
    tgt.addEventListener('click', () => this.h.selectModule(m.connection.to.module));
    const end = (which: 'min' | 'max') => {
      const i = el('input', 'mapping-' + which) as HTMLInputElement;
      i.type = 'number'; i.min = '0'; i.max = '100'; i.step = '1';
      i.title = which + ' (% of the parameter range); ' + this.plain(m, which === 'min' ? m.min : m.max);
      i.setAttribute('aria-label', m.parameter.name + ' ' + which + ' percent');
      i.value = String(Math.round((which === 'min' ? m.min : m.max) * 100));
      const commit = () => {
        const n = Number(i.value);
        if (i.value === '' || !Number.isFinite(n)) { this.render(); return; }
        void this.h.editRange(m.connection, which, Math.max(0, Math.min(100, n)) / 100)
          .catch(e => { this.h.fail(e); this.render(); });
      };
      i.addEventListener('change', commit);
      i.addEventListener('keydown', e => { if (e.key === 'Enter') commit(); });
      return i;
    };
    const invert = el('button', 'mapping-invert', '⇅') as HTMLButtonElement;
    invert.type = 'button'; invert.title = 'Invert range'; invert.setAttribute('aria-label', 'Invert range');
    invert.setAttribute('aria-pressed', String(m.inverted));
    invert.addEventListener('click', () => {
      // Swapping the ends is one live edit: min takes the old max and the amount follows.
      void this.h.editRange(m.connection, 'min', m.max).catch(e => this.h.fail(e));
    });
    const rm = el('button', 'mapping-remove', '×') as HTMLButtonElement;
    rm.type = 'button'; rm.dataset.testid = 'mapping-remove'; rm.setAttribute('aria-label', 'Remove mapping');
    rm.addEventListener('click', () => void this.h.removeMapping(m.connection).catch(e => this.h.fail(e)));
    row.append(src, tgt, end('min'), end('max'), invert, rm);
    row.dataset.key = connKey(m.connection);
    if (row.dataset.key === this.selected) row.setAttribute('aria-selected', 'true');
    return row;
  }

  private plain(m: Mapping, norm: number): string {
    const v = normToValue(m.parameter, norm);
    return +v.toFixed(m.parameter.decimals ?? 2) + (m.parameter.unit ? ' ' + m.parameter.unit : '');
  }
}
