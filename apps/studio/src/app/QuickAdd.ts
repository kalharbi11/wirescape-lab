// SPDX-License-Identifier: GPL-3.0-only
import type { ModuleRegistry } from '../modules/registry';
import { groupByCategory, inputs, outputs } from '../modules/registry';
import type { SearchMatch } from '../modules/registry';
import type { PortDirection } from '../modules/types';
import { el } from './dom';

export interface QuickAddRequest {
  /** Client coordinates to open at. */
  at: { x: number; y: number };
  /** When set, only modules with a matching free port are offered. */
  need: { direction: PortDirection; kind: string } | null;
  choose(type: string): void;
  cancel(): void;
}

/** The double-click / cable-drop search palette. */
export class QuickAdd {
  readonly root: HTMLElement;
  private input: HTMLInputElement;
  private list: HTMLElement;
  private req: QuickAddRequest | null = null;
  private items: string[] = [];
  private active = 0;

  constructor(private readonly registry: ModuleRegistry) {
    this.root = el('div', 'quick-add');
    this.root.dataset.testid = 'quick-add';
    this.root.style.display = 'none';
    this.root.setAttribute('role', 'dialog');
    this.root.setAttribute('aria-label', 'Add a module');

    this.input = el('input', 'quick-input') as HTMLInputElement;
    this.input.type = 'search';
    this.input.placeholder = 'Add a module…';
    this.input.dataset.testid = 'quick-add-input';
    this.list = el('div', 'quick-list');
    this.root.append(this.input, this.list);

    this.input.addEventListener('input', () => this.render());
    this.input.addEventListener('keydown', e => {
      if (e.key === 'Escape') { e.preventDefault(); this.close(true); }
      if (e.key === 'ArrowDown') { e.preventDefault(); this.move(1); }
      if (e.key === 'ArrowUp') { e.preventDefault(); this.move(-1); }
      if (e.key === 'Enter') {
        e.preventDefault();
        const t = this.items[this.active];
        if (t) this.pick(t);
      }
    });
    document.addEventListener('pointerdown', e => {
      if (this.req && !this.root.contains(e.target as Node)) this.close(true);
    });
    window.visualViewport?.addEventListener('resize', () => { if (this.req) this.fitList(); });
  }

  /** Docked, the list takes what the keyboard leaves. */
  private fitList(): void {
    const height = window.visualViewport?.height ?? window.innerHeight;
    this.root.style.setProperty('--quick-room', `${Math.round(height)}px`);
  }

  open(req: QuickAddRequest): void {
    this.req = req;
    this.root.style.display = '';
    // Phones: docked at the top, so the on-screen keyboard does not cover the list.
    const docked = matchMedia('(max-width: 760px), (max-height: 500px) and (pointer: coarse)').matches;
    this.root.classList.toggle('docked', docked);
    this.root.style.left = docked ? '' : `${Math.max(12, Math.min(window.innerWidth - 332, req.at.x))}px`;
    this.root.style.top = docked ? '' : `${Math.max(12, Math.min(window.innerHeight - 330, req.at.y))}px`;
    this.fitList();
    this.input.value = '';
    this.active = 0;
    this.render();
    this.input.focus();
  }

  close(cancelled = false): void {
    if (cancelled) this.req?.cancel();
    this.req = null;
    this.root.style.display = 'none';
  }

  get isOpen(): boolean { return this.req !== null }

  private candidates(): SearchMatch[] {
    const need = this.req?.need;
    let list = this.registry.searchRanked(this.input.value);
    if (need) {
      list = list.filter(({ module: m }) => {
        const ports = need.direction === 'input' ? inputs(m) : outputs(m);
        return ports.some(p => p.kind === need.kind);
      });
    }
    return list;
  }

  /** Empty query: category headers in CATEGORY_ORDER (not selectable), modules A-Z inside. Else the ranked list. */
  private render(): void {
    const found = this.candidates();
    const grouped = !this.input.value.trim();
    const groups = grouped
      ? groupByCategory(found.map(r => r.module)).map(g => ({
        name: g.name, rows: g.modules.map(m => found.find(r => r.module === m)!) }))
      : [{ name: '', rows: found }];
    const ordered = groups.flatMap(g => g.rows);
    this.items = ordered.map(r => r.module.id);
    if (this.active >= this.items.length) this.active = 0;
    this.list.replaceChildren();
    if (!this.items.length) {
      this.list.append(el('div', 'quick-empty',
        this.req?.need ? 'No module has a matching port.' : 'No module matches that.'));
      return;
    }
    let i = 0;
    for (const g of groups) {
      if (grouped) {
        const head = el('div', 'quick-group', g.name.toUpperCase());
        head.dataset.testid = `quick-group-${g.name}`;
        this.list.append(head);
      }
      for (const r of g.rows) this.list.append(this.row(r, i++));
    }
  }

  private row(r: SearchMatch, i: number): HTMLElement {
    const m = r.module;
    const btn = el('button', `quick-row${i === this.active ? ' active' : ''}`) as HTMLButtonElement;
    btn.type = 'button';
    btn.dataset.testid = `quick-add-${m.id}`;
    const name = el('span', 'quick-name', m.name);
    if (r.keywords.length) {
      const kw = el('span', 'quick-kw', ` \u00b7 ${r.keywords.join(' \u00b7 ')}`);
      kw.dataset.testid = `quick-kw-${m.id}`;
      name.append(kw);
    }
    btn.append(name, el('span', 'quick-cat', m.category));
    btn.addEventListener('click', () => this.pick(m.id));
    btn.addEventListener('pointerenter', () => { this.active = i; this.paintActive(); });
    return btn;
  }

  private paintActive(): void {
    this.list.querySelectorAll('.quick-row').forEach((c, i) => c.classList.toggle('active', i === this.active));
  }

  private move(d: number): void {
    if (!this.items.length) return;
    this.active = (this.active + d + this.items.length) % this.items.length;
    this.paintActive();
    this.list.querySelectorAll('.quick-row')[this.active]?.scrollIntoView({ block: 'nearest' });
  }

  private pick(type: string): void {
    const req = this.req;
    this.req = null;
    this.root.style.display = 'none';
    req?.choose(type);
  }
}
