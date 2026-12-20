// SPDX-License-Identifier: GPL-3.0-only
import { el } from './dom';
import { usingTouch } from './touch';
import type { Selection } from '../canvas/PatchCanvas';

export interface SelectionActions {
  duplicate(): void;
  copy(): void;
  cut(): void;
  paste(): void;
  remove(): void;
  selectAll(): void;
  deselect(): void;
  /** "Select more": taps add modules to the selection. */
  setAdditive(on: boolean): void;
  canPaste(): boolean;
}

/**
 * What the keyboard does to a selection, for fingers: a small bar along the bottom of the canvas.
 * It appears only on touch, and only when asked for: a finger held on a module. A plain tap that
 * selects a module shows nothing; a mouse user never sees it.
 */
export class SelectionBar {
  /** A zero-height slot in the main column; the bar floats above it. */
  readonly root = el('div', 'selection-anchor');
  private bar = el('div', 'selection-bar');
  private count = el('span', 'selection-count');
  private more: HTMLButtonElement;
  private moduleOnly: HTMLButtonElement[] = [];
  private pasteBtn: HTMLButtonElement;
  private removeBtn: HTMLButtonElement;
  private selection: Selection = { kind: 'none' };
  /** The bar stays out of the way until a finger is held on a module. */
  private requested = false;

  constructor(private readonly actions: SelectionActions) {
    const button = (label: string, id: string, act: () => void) => {
      const b = el('button', '', label);
      b.type = 'button';
      b.dataset.testid = `selection-${id}`;
      b.addEventListener('click', () => { act(); this.refresh(); });
      return b;
    };
    this.bar.dataset.testid = 'selection-bar';
    this.bar.setAttribute('role', 'toolbar');
    this.bar.setAttribute('aria-label', 'Selection');
    this.more = button('Select more', 'more', () => this.setMore(this.more.getAttribute('aria-pressed') !== 'true'));
    this.more.setAttribute('aria-pressed', 'false');
    const all = button('All', 'all', () => actions.selectAll());
    const duplicate = button('Duplicate', 'duplicate', () => actions.duplicate());
    const copy = button('Copy', 'copy', () => actions.copy());
    const cut = button('Cut', 'cut', () => actions.cut());
    this.pasteBtn = button('Paste', 'paste', () => actions.paste());
    this.removeBtn = button('Delete', 'delete', () => actions.remove());
    const done = button('✕', 'done', () => { this.setMore(false); actions.deselect(); });
    done.setAttribute('aria-label', 'Deselect');
    this.moduleOnly = [this.more, all, duplicate, copy, cut];
    this.bar.append(this.count, this.more, all, duplicate, copy, cut, this.pasteBtn, this.removeBtn, done);
    // The bar is not part of the canvas: its taps must not deselect or pan.
    this.bar.addEventListener('pointerdown', e => e.stopPropagation());
    this.bar.hidden = true;
    this.root.append(this.bar);
  }

  private setMore(on: boolean): void {
    this.more.setAttribute('aria-pressed', String(on));
    this.actions.setAdditive(on);
  }

  /** A finger was held on a module. */
  request(): void {
    this.requested = true;
    this.refresh();
  }

  update(s: Selection): void {
    this.selection = s;
    if (s.kind === 'none') this.requested = false;
    this.refresh();
  }

  private refresh(): void {
    const s = this.selection;
    if (s.kind !== 'modules') this.setMore(false);
    this.bar.hidden = s.kind === 'none' || !this.requested || !usingTouch();
    if (s.kind === 'none') return;
    const modules = s.kind === 'modules';
    this.count.textContent = modules ? `${s.ids.length} selected` : 'Cable';
    for (const b of this.moduleOnly) b.hidden = !modules;
    this.pasteBtn.hidden = !modules || !this.actions.canPaste();
    this.removeBtn.textContent = modules ? 'Delete' : 'Remove cable';
  }
}
