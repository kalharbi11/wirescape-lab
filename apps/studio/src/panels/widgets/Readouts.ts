// SPDX-License-Identifier: GPL-3.0-only
import type { ModuleDescriptor } from '../../modules/types';
import type { Telemetry } from '../../engine/EngineClient';
import { readoutWatch } from '../../engine/EngineClient';
import type { Ticker } from '../../runtime/Ticker';
import { el } from '../../app/dom';
import './readouts.css';

/** A readout the catalogue declares (0029 §2). Hints: 0 number, 1 bar, 2 count, 3 on/off. */
export interface ReadoutDecl {
  id: string; name: string; unit: string;
  minimum: number; maximum: number; hint: number; decimals: number;
}

export const readoutsOf = (d: ModuleDescriptor): ReadoutDecl[] => {
  const r = (d as ModuleDescriptor & { readouts?: unknown }).readouts;
  return Array.isArray(r) ? r.filter((x): x is ReadoutDecl => !!x && typeof x.id === 'string') : [];
};

/** Panes whose module is mounted. The subscription is derived from these and what is on screen. */
const mounted = new Map<number, ReadoutsPane>();

function syncWatch(): void {
  const ids: number[] = [];
  for (const [id, pane] of mounted) {
    if (pane.onScreen()) ids.push(id);
  }
  readoutWatch.set(ids);
}
let watchQueued = false;
function syncWatchSoon(): void {
  if (watchQueued) return;
  watchQueued = true;
  queueMicrotask(() => { watchQueued = false; syncWatch(); });
}

/**
 * Readout rows for one module. A row exists only after a value for it has arrived:
 * absent means "not available" and nothing is invented. Values are display only,
 * never written to the document.
 */
export class ReadoutsPane {
  readonly root = el('div', 'readouts-pane');
  private rows = new Map<string, { row: HTMLElement; set(v: number): void }>();
  private offTicker: () => void;
  private offGlobal: () => void;

  constructor(private readonly moduleId: number, private readonly decls: ReadoutDecl[], ticker: Ticker,
    private readonly host: HTMLElement, private readonly showRows = true) {
    this.root.dataset.testid = `readouts-${moduleId}`;
    mounted.set(moduleId, this);
    this.offTicker = ticker.bind(moduleId, t => this.apply(t));
    // Runs every drawn frame, so a card scrolled off screen leaves the subscription.
    this.offGlobal = ticker.bindGlobal(syncWatchSoon.bind(null));
    syncWatch();
  }

  onScreen(): boolean {
    return this.host.isConnected && !this.host.closest('.offscreen');
  }

  apply(t: Telemetry): void {
    const values = this.showRows ? t.readouts?.[this.moduleId] : undefined;
    if (!values) return;
    for (const d of this.decls) {
      const v = values[d.id];
      if (typeof v !== 'number' || !Number.isFinite(v)) continue; // keep the last state
      this.show(d, v);
    }
  }

  private show(d: ReadoutDecl, v: number): void {
    let r = this.rows.get(d.id);
    if (!r) {
      r = this.makeRow(d);
      this.rows.set(d.id, r);
      // Keep catalogue order even though rows appear as values arrive.
      const after = this.decls.slice(this.decls.indexOf(d) + 1).map(x => this.rows.get(x.id)?.row).find(Boolean);
      if (after) this.root.insertBefore(r.row, after); else this.root.append(r.row);
      if (this.root.parentElement !== this.host) this.host.append(this.root);
    }
    r.set(v);
  }

  private makeRow(d: ReadoutDecl): { row: HTMLElement; set(v: number): void } {
    const row = el('div', 'readout-row');
    row.dataset.testid = `readout-row-${this.moduleId}-${d.id}`;
    row.dataset.hint = String(d.hint);
    row.append(el('span', 'readout-name', d.name));
    const text = (v: number, decimals: number) =>
      d.unit ? `${v.toFixed(decimals)} ${d.unit}` : v.toFixed(decimals);
    if (d.hint === 1) {
      const bar = el('div', 'readout-bar');
      const fill = el('div', 'readout-bar-fill');
      bar.append(fill);
      const val = el('span', 'readout-value');
      row.append(bar, val);
      return { row, set: v => {
        const span = d.maximum - d.minimum;
        const f = span > 0 ? Math.min(1, Math.max(0, (v - d.minimum) / span)) : 0;
        fill.style.width = `${(f * 100).toFixed(1)}%`;
        val.textContent = text(v, d.decimals);
        row.dataset.value = String(v);
      } };
    }
    if (d.hint === 3) {
      const dot = el('span', 'readout-dot');
      row.append(dot);
      return { row, set: v => {
        const on = v >= 0.5;
        dot.dataset.on = String(on);
        row.dataset.value = on ? 'on' : 'off';
        row.setAttribute('aria-label', `${d.name} ${on ? 'on' : 'off'}`);
      } };
    }
    const val = el('span', 'readout-value');
    row.append(val);
    return { row, set: v => {
      val.textContent = d.hint === 2 ? text(Math.round(v), 0) : text(v, Math.max(0, d.decimals | 0));
      row.dataset.value = val.textContent;
    } };
  }

  destroy(): void {
    this.offTicker(); this.offGlobal();
    if (mounted.get(this.moduleId) === this) mounted.delete(this.moduleId);
    this.root.remove();
    syncWatch();
  }
}
