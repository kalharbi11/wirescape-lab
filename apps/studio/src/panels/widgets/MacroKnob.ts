// SPDX-License-Identifier: GPL-3.0-only
import type { ModuleRegistry } from '../../modules/registry';
import type { ModuleParam } from '../../modules/types';
import type { PatchDoc } from '../../patch/PatchDoc';
import type { Connection, Endpoint } from '../../patch/types';
import { macroNames, mappingSource, outputTargets, sourceName } from '../../app/mappings';
import { signedPercent } from '../../canvas/MapLabels';
import { el } from '../../app/dom';
import type { Knob } from './Knob';
import './macro-knob.css';

/** Targets listed under a knob before the rest fold into "+n more". */
const TARGETS_SHOWN = 4;

export interface MacroKnobOptions {
  /** The knob's own parameter object: its name follows the module's page (Knob 9) and custom labels. */
  param: ModuleParam;
  moduleId: number;
  doc: PatchDoc;
  registry: ModuleRegistry;
  describeSource(c: Connection): string;
  /** The text changed the cell's height outside a canvas refresh. */
  layoutChanged(): void;
  editMappings(target: Endpoint, anchor: HTMLElement): void;
  peekCable(c: Connection | null): void;
}

/** A Macros knob: the standard knob, then what moves it and every parameter it moves, in words. */
export class MacroKnob {
  readonly root = el('div', 'macro-cell');
  private readonly from = el('button', 'macro-from') as HTMLButtonElement;
  private readonly to = el('div', 'macro-to');
  private open = false;
  private drawn = '';

  constructor(private readonly knob: Knob, private readonly o: MacroKnobOptions) {
    this.from.dataset.testid = `macro-from-${o.moduleId}-${o.param.id}`;
    this.to.dataset.testid = `macro-to-${o.moduleId}-${o.param.id}`;
    this.from.type = 'button';
    this.from.addEventListener('pointerdown', e => e.stopPropagation());
    this.from.addEventListener('click', () => o.editMappings({ module: o.moduleId, port: o.param.id }, this.from));
    this.root.append(knob.root, this.from, this.to);
    this.refresh();
  }

  destroy(): void { this.knob.destroy(); }

  refresh(): void {
    const { doc, registry, moduleId, param } = this.o;
    const patch = doc.view();
    const row = Number(param.id.replace(/\D/g, ''));
    const names = macroNames(patch, moduleId), number = names.first + row - 1;
    const name = names.knobs[row - 1];
    // A named knob keeps its number, which the rail's Knob n / Out n use.
    param.name = name === `Knob ${number}` ? name : `${number} · ${name}`;
    this.knob.refresh();

    const sources = doc.modsInto(moduleId, param.id).map(c => {
      const amount = c.amount ?? 0;
      return (mappingSource(patch, c.from) ? this.o.describeSource(c) : sourceName(patch, registry, c.from)) + (amount === 1 ? '' : ` ${signedPercent(amount)}`);
    });
    const targets = outputTargets(patch, registry, { module: moduleId, port: `out${row}` });
    const amountTo = (to: Endpoint) => doc.connections.find(c => c.kind === 'modulation' && c.from.module === moduleId &&
      c.from.port === `out${row}` && c.to.module === to.module && c.to.port === to.port);
    const state = JSON.stringify([sources, targets, targets.map(t => amountTo(t.to)?.amount), this.open]);
    if (state === this.drawn) return;
    this.drawn = state;

    this.from.hidden = !sources.length;
    this.from.textContent = sources.length ? `from ${sources.join(' + ')}` : '';
    this.from.title = sources.length ? `Moved by ${sources.join(' and ')}` : '';

    const shown = this.open || targets.length <= TARGETS_SHOWN ? targets : targets.slice(0, TARGETS_SHOWN - 1);
    const lines: HTMLElement[] = shown.map(t => {
      const line = el(t.modulation ? 'button' : 'div', 'macro-target');
      line.append(el('b', '', t.param), ` ${t.module}`);
      const direct = amountTo(t.to);
      line.title = `${t.module} · ${t.param}${t.via.length ? ` (through ${t.via.join(', ')})` : ''}` +
        (direct ? `  ${signedPercent(direct.amount ?? 0)}` : '');
      if (direct && direct.amount !== 1) line.append(` ${signedPercent(direct.amount ?? 0)}`);
      if (t.modulation) {
        line.addEventListener('pointerdown', e => e.stopPropagation());
        line.addEventListener('click', () => this.o.editMappings(t.to, line));
        if (direct) {
          line.addEventListener('pointerenter', () => this.o.peekCable(direct));
          line.addEventListener('pointerleave', () => this.o.peekCable(null));
        }
      }
      return line;
    });
    if (!targets.length) lines.push(el('div', 'macro-none', 'not mapped'));
    if (targets.length > TARGETS_SHOWN) {
      const more = el('button', 'macro-more', this.open ? 'show less' : `+${targets.length - shown.length} more`) as HTMLButtonElement;
      more.type = 'button';
      more.title = targets.map(t => `${t.module} · ${t.param}`).join('\n');
      more.addEventListener('pointerdown', e => e.stopPropagation());
      more.addEventListener('click', () => { this.open = !this.open; this.refresh(); this.o.layoutChanged(); });
      lines.push(more);
    }
    this.to.replaceChildren(...lines);
  }
}
