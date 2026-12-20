// SPDX-License-Identifier: GPL-3.0-only
import { el } from '../../app/dom';
import type { Telemetry } from '../../engine/EngineClient';
import { PC_NAMES, QUALITIES } from '../../groove/chords';
import { SCALE_NAMES } from '../../theory/scales';
import {
  CHORD_SCALES, MODE_CHORDS, MODE_SCALE, MODE_SHIFTS, PICKER, VOICINGS,
  chipLabel, chordLabel, fillChords, intervalLabel, readParams, type ChordParams,
} from '../../theory/chordVoicing';
import type { Pane, PaneContext } from '../panes';
import './chord.css';

const HISTORY = 8;
/** White keys of one octave (pitch classes) and the black keys with the white key they follow. */
const WHITE = [0, 2, 4, 5, 7, 9, 11];
const BLACK: readonly (readonly [number, number])[] = [[1, 0], [3, 1], [6, 3], [8, 4], [10, 5]];
const isBlack = (p: number) => BLACK.some(([b]) => b === p);
const pcOf = (k: number) => ((k % 12) + 12) % 12;

interface Seg { root: HTMLElement; set(v: number): void }

/**
 * Chord card, variant B "Keys" (chord-ui): now playing and the mode switch, the progression
 * strip, a two-octave "what you hear" keyboard, a one-octave input strip with a chord chip per
 * key, then key and scale, then inversion, voicing and octave (Shifts rows in mode 0).
 * Live state comes from Chord's readouts (`root`, `quality`, `held`, `count`) and the `notes`
 * event activity; the chord itself is rebuilt from the parameters (theory/chordVoicing.ts).
 */
export class ChordPane implements Pane {
  readonly root = el('div', 'chd-pane');
  private p: ChordParams;
  private live = { root: -1, quality: 0, held: 0, count: -1 };
  private readonly off: () => void;
  private activity = 0;

  private readonly nameEl = el('span', 'chd-name');
  private readonly numeralEl = el('span', 'chd-numeral');
  private readonly actEl = el('span', 'chd-act');
  private readonly notesEl = el('div', 'chd-notes');
  private readonly nowEl = el('div', 'chd-now');
  private readonly progEl = el('div', 'chd-prog');
  private readonly mini = el('div', 'chd-mini');
  private readonly miniKeys: HTMLElement[] = [];
  private readonly miniLabels: HTMLElement[] = [];
  private miniBase = 48;
  private readonly strip = el('div', 'chd-strip');
  private readonly stripKeys: HTMLElement[] = [];
  private readonly chips: HTMLButtonElement[] = [];
  private readonly keyBlock = el('div', 'chd-keyblock');
  private readonly scaleRow = el('div', 'chd-row chd-scale-row');
  private readonly voiceRow = el('div', 'chd-row chd-voice-row');
  private readonly shiftsEl = el('div', 'chd-shifts');
  private readonly keySel = el('select', 'chd-select');
  private readonly scaleSel = el('select', 'chd-select chd-scale-select');
  private readonly fillBtn = el('button', 'chd-btn chd-fill', 'Fill');
  private readonly fill7Btn = el('button', 'chd-btn chd-fill7', 'Fill 7ths');
  private readonly modeSeg: Seg;
  private readonly sizeSeg: Seg;
  private readonly invSeg: Seg;
  private readonly voiceSeg: Seg;
  private readonly octaveVal = el('span', 'chd-step-val');
  private readonly shiftRows: { dot: HTMLButtonElement; label: HTMLElement }[] = [];
  private pop?: HTMLElement;
  private readonly closeOnOutside = (e: Event) => {
    if (this.pop && !this.pop.contains(e.target as Node)) this.closePop();
  };
  private readonly closeOnEscape = (e: KeyboardEvent) => { if (e.key === 'Escape') this.closePop(); };

  constructor(private readonly c: PaneContext) {
    const id = c.moduleId;
    this.root.dataset.testid = `chord-pane-${id}`;
    this.p = readParams(pid => c.getValue(pid));

    // Now playing (top left) and the mode switch (top right).
    const head = el('div', 'chd-head');
    this.nameEl.dataset.testid = `chord-name-${id}`;
    this.numeralEl.dataset.testid = `chord-numeral-${id}`;
    this.notesEl.dataset.testid = `chord-notes-${id}`;
    const title = el('div', 'chd-title');
    title.append(this.nameEl, this.numeralEl, this.actEl);
    this.nowEl.append(title, this.notesEl);
    this.modeSeg = this.seg('mode', [[MODE_SCALE, 'SCALE'], [MODE_CHORDS, 'CHORDS'], [MODE_SHIFTS, 'SHIFTS']], 'chd-mode');
    head.append(this.nowEl, this.modeSeg.root);

    // Progression strip: the last chords played, oldest on the left. View only, never saved.
    this.progEl.dataset.testid = `chord-prog-${id}`;
    this.progEl.setAttribute('aria-label', 'Recent chords');

    // "What you hear": two octaves with a dot on every sounding note.
    this.mini.dataset.testid = `chord-hear-${id}`;
    this.mini.setAttribute('aria-hidden', 'true');
    for (let o = 0; o < 2; o++) {
      WHITE.forEach((p, w) => {
        const k = el('div', 'chd-mk w');
        k.style.left = `${((o * 7 + w) * 100) / 14}%`;
        k.style.width = `${100 / 14}%`;
        if (p === 0) { const lab = el('span', 'chd-mk-lab'); k.append(lab); this.miniLabels.push(lab); }
        this.miniKeys[o * 12 + p] = k;
        this.mini.append(k);
      });
    }
    for (let o = 0; o < 2; o++) {
      for (const [p, w] of BLACK) {
        const k = el('div', 'chd-mk b');
        k.style.left = `calc(${((o * 7 + w + 1) * 100) / 14}% - 4px)`;
        this.miniKeys[o * 12 + p] = k;
        this.mini.append(k);
      }
    }

    // The incoming note: one octave, with the chord each key makes on a chip under it.
    this.strip.setAttribute('aria-hidden', 'true');
    WHITE.forEach((p, w) => {
      const k = el('div', 'chd-sk w');
      k.style.left = `${(w * 100) / 7}%`;
      k.style.width = `${100 / 7}%`;
      this.stripKeys[p] = k;
      this.strip.append(k);
    });
    for (const [p, w] of BLACK) {
      const k = el('div', 'chd-sk b');
      k.style.left = `calc(${((w + 1) * 100) / 7}% - 12px)`;
      this.stripKeys[p] = k;
      this.strip.append(k);
    }
    for (const k of this.stripKeys) k.dataset.testid = `chord-key-${id}-${this.stripKeys.indexOf(k)}`;
    const blackChips = el('div', 'chd-chips b'), whiteChips = el('div', 'chd-chips w');
    for (let p = 0; p < 12; p++) {
      const chip = el('button', 'chd-chip');
      chip.type = 'button';
      chip.dataset.testid = `chord-chip-${id}-${p}`;
      if (isBlack(p)) {
        const w = BLACK.find(([b]) => b === p)![1];
        chip.style.left = `calc(${((w + 1) * 100) / 7}% - 19px)`;
        blackChips.append(chip);
      } else {
        const w = WHITE.indexOf(p);
        chip.style.left = `calc(${(w * 100) / 7}% + 1px)`;
        whiteChips.append(chip);
      }
      chip.addEventListener('click', e => { e.stopPropagation(); this.openPicker(p); });
      this.chips[p] = chip;
    }
    this.keyBlock.append(this.strip, blackChips, whiteChips);

    // Key and scale (modes 1 and 2), Triads/7ths (mode 2) or Fill (mode 1).
    this.keySel.dataset.testid = `chord-keysel-${id}`;
    this.keySel.setAttribute('aria-label', 'Key');
    PC_NAMES.forEach((n, i) => this.keySel.append(new Option(n, String(i))));
    this.keySel.addEventListener('change', () => this.set('key', Number(this.keySel.value)));
    this.scaleSel.dataset.testid = `chord-scalesel-${id}`;
    this.scaleSel.setAttribute('aria-label', 'Scale');
    SCALE_NAMES.slice(0, CHORD_SCALES).forEach((n, i) => this.scaleSel.append(new Option(n, String(i))));
    this.scaleSel.addEventListener('change', () => this.set('scale', Number(this.scaleSel.value)));
    this.sizeSeg = this.seg('size', [[0, 'Triads'], [1, '7ths']], 'chd-size');
    this.fillBtn.type = 'button';
    this.fillBtn.dataset.testid = `chord-fill-${id}`;
    this.fillBtn.title = 'Give every scale note its diatonic triad (Shift+click: sevenths)';
    this.fillBtn.addEventListener('click', e => this.fill(e.shiftKey));
    // Fingers have no Shift: a second button, shown in the touch profile beside Fill.
    this.fill7Btn.type = 'button';
    this.fill7Btn.dataset.testid = `chord-fill7-${id}`;
    this.fill7Btn.title = 'Give every scale note its diatonic seventh chord';
    this.fill7Btn.addEventListener('click', () => this.fill(true));
    this.scaleRow.append(this.keySel, this.scaleSel, this.sizeSeg.root, this.fillBtn, this.fill7Btn);

    // Inversion, voicing and octave on one row.
    this.invSeg = this.seg('inversion', [[0, 'R'], [1, '1'], [2, '2'], [3, '3']], 'chd-inv');
    this.voiceSeg = this.seg('voicing', VOICINGS.map((n, i) => [i, n] as const), 'chd-voicing');
    const octave = el('div', 'chd-stepper');
    octave.setAttribute('aria-label', 'Octave');
    this.octaveVal.dataset.testid = `chord-octave-${id}`;
    octave.append(this.stepBtn('‹', 'Octave down', () => this.bump('octave', -1, -2, 2)), this.octaveVal,
      this.stepBtn('›', 'Octave up', () => this.bump('octave', 1, -2, 2)));
    this.voiceRow.append(this.labelled('Inv', this.invSeg.root), this.labelled('Voicing', this.voiceSeg.root),
      this.labelled('Oct', octave));

    // Shifts (mode 0): today's four voices.
    for (let i = 1; i <= 4; i++) {
      const row = el('div', 'chd-shift');
      const dot = el('button', 'chd-dot');
      dot.type = 'button';
      dot.dataset.testid = `chord-enable-${id}-${i}`;
      dot.setAttribute('aria-label', `Voice ${i} on`);
      dot.addEventListener('click', () => this.set(`enable${i}`, this.c.getValue(`enable${i}`) >= 0.5 ? 0 : 1));
      const label = el('span', 'chd-step-val chd-shift-val');
      label.dataset.testid = `chord-shift-${id}-${i}`;
      const stepper = el('div', 'chd-stepper');
      stepper.append(this.stepBtn('‹', `Voice ${i} down`, () => this.bump(`shift${i}`, -1, -24, 24)), label,
        this.stepBtn('›', `Voice ${i} up`, () => this.bump(`shift${i}`, 1, -24, 24)));
      row.append(el('span', 'chd-lab', `Voice ${i}`), dot, stepper);
      this.shiftRows.push({ dot, label });
      this.shiftsEl.append(row);
    }

    this.root.append(head, this.progEl, this.mini, this.keyBlock, this.scaleRow, this.voiceRow, this.shiftsEl);
    this.root.addEventListener('keydown', e => { if (e.key === 'Escape') this.closePop(); });
    this.off = c.ticker.bind(id, t => this.tick(t));
    this.refresh();
  }

  /** Repaint every control from the document values (undo, presets, automation). */
  refresh(): void {
    this.p = readParams(pid => this.c.getValue(pid));
    const p = this.p;
    this.root.dataset.mode = String(p.mode);
    this.modeSeg.set(p.mode);
    this.sizeSeg.set(p.size);
    this.invSeg.set(p.inversion);
    this.voiceSeg.set(p.voicing);
    this.keySel.value = String(p.key);
    this.scaleSel.value = String(p.scale);
    this.octaveVal.textContent = p.octave > 0 ? `+${p.octave}` : p.octave < 0 ? `−${-p.octave}` : '0';
    this.scaleRow.hidden = p.mode === MODE_SHIFTS;
    this.voiceRow.hidden = p.mode === MODE_SHIFTS;
    this.shiftsEl.hidden = p.mode !== MODE_SHIFTS;
    this.sizeSeg.root.hidden = p.mode !== MODE_SCALE;
    this.fillBtn.hidden = this.fill7Btn.hidden = p.mode !== MODE_CHORDS;
    p.shifts.forEach((s, i) => {
      const row = this.shiftRows[i]!;
      row.dot.setAttribute('aria-pressed', String(s.on));
      row.label.textContent = intervalLabel(s.st);
      row.label.classList.toggle('off', !s.on);
    });
    for (let pc = 0; pc < 12; pc++) {
      const chip = this.chips[pc]!, info = chipLabel(pc, p);
      chip.textContent = info.name;
      chip.title = p.mode === MODE_CHORDS ? `${PC_NAMES[pc]}: pick a chord` : info.name;
      chip.classList.toggle('out', !info.inScale);
      chip.classList.toggle('single', info.single);
      chip.disabled = p.mode !== MODE_CHORDS;
      chip.setAttribute('aria-label', `${PC_NAMES[pc]} plays ${info.name}`);
    }
    if (p.mode !== MODE_CHORDS) this.closePop();
    this.paintNow();
  }

  destroy(): void {
    this.off();
    this.closePop();
  }

  private tick(t: Telemetry): void {
    const act = t.eventActivity[`${this.c.moduleId}:notes`] ?? 0;
    if (Math.abs(act - this.activity) > 0.02 || (act === 0 && this.activity !== 0)) {
      this.activity = act;
      this.actEl.style.opacity = String(Math.min(1, act));
    }
    const r = t.readouts?.[this.c.moduleId];
    if (!r) return;
    const num = (v: unknown, fb: number) => (typeof v === 'number' && Number.isFinite(v) ? Math.round(v) : fb);
    const next = {
      root: num(r.root, this.live.root), quality: num(r.quality, this.live.quality),
      held: num(r.held, this.live.held), count: num(r.count, this.live.count),
    };
    const prev = this.live;
    if (next.root === prev.root && next.quality === prev.quality && next.held === prev.held && next.count === prev.count) return;
    this.live = next;
    if (next.count !== prev.count && next.count > 0 && next.root >= 0) this.pushHistory();
    this.paintNow();
  }

  private label() {
    return this.live.root >= 0 ? chordLabel(this.live.root, this.p, this.live.quality) : undefined;
  }

  private pushHistory(): void {
    const label = this.label();
    if (!label) return;
    const chip = el('span', 'chd-pchip enter', label.name);
    chip.addEventListener('animationend', () => chip.classList.remove('enter'), { once: true });
    this.progEl.append(chip);
    while (this.progEl.children.length > HISTORY) this.progEl.firstElementChild!.remove();
  }

  /** Now playing, the newest progression chip, the hear keyboard and the played key. */
  private paintNow(): void {
    const label = this.label();
    const held = this.live.held > 0;
    this.nowEl.dataset.state = !label ? 'idle' : held ? 'live' : 'after';
    this.nameEl.textContent = label ? label.name : '—';
    this.numeralEl.textContent = label?.numeral ?? '';
    this.notesEl.replaceChildren(...(label?.keys ?? []).map(k => {
      const n = el('span', 'chd-note', PC_NAMES[pcOf(k)]);
      n.append(el('span', 'chd-oct', String(Math.floor(k / 12) - 1)));
      return n;
    }));
    const newest = this.progEl.lastElementChild as HTMLElement | null;
    for (const c of Array.from(this.progEl.children)) c.classList.toggle('live', held && c === newest);

    const keys = label?.keys ?? [];
    if (keys.length) {
      let base = 12 * Math.floor(Math.min(...keys) / 12);
      const top = Math.max(...keys);
      if (top >= base + 24) base = Math.max(base, 12 * Math.floor(top / 12) - 12);
      this.miniBase = Math.max(0, Math.min(base, 96));
    }
    this.miniLabels.forEach((lab, o) => { lab.textContent = `C${this.miniBase / 12 - 1 + o}`; });
    this.miniKeys.forEach((k, i) => {
      const on = keys.includes(this.miniBase + i);
      k.classList.toggle('on', on);
      k.classList.toggle('live', on && held);
    });
    const played = label ? pcOf(this.live.root) : -1;
    this.stripKeys.forEach((k, pc) => k.classList.toggle('live', held && pc === played));
    this.chips.forEach((c, pc) => c.classList.toggle('live', held && pc === played));
  }

  private set(id: string, v: number, commit = true): void {
    this.c.setValue(id, v, commit);
    this.refresh();
  }

  private bump(id: string, d: number, lo: number, hi: number): void {
    const v = Math.min(hi, Math.max(lo, Math.round(this.c.getValue(id)) + d));
    if (v !== Math.round(this.c.getValue(id))) this.set(id, v);
  }

  /** Writes c0..c11 from the key and scale; only the last write commits, so Fill is one undo step. */
  private fill(sevenths: boolean): void {
    const values = fillChords(this.p.key, this.p.scale, sevenths);
    values.forEach((v, i) => this.c.setValue(`c${i}`, v, i === 11));
    this.refresh();
  }

  private seg(param: string, options: readonly (readonly [number, string])[], cls: string): Seg {
    const root = el('div', `chd-seg ${cls}`);
    root.setAttribute('role', 'radiogroup');
    root.setAttribute('aria-label', this.c.param(param)?.name ?? param);
    const buttons = options.map(([v, text]) => {
      const b = el('button', 'chd-seg-b', text);
      b.type = 'button';
      b.dataset.testid = `chord-${param}-${this.c.moduleId}-${v}`;
      b.setAttribute('role', 'radio');
      b.addEventListener('click', () => { if (Math.round(this.c.getValue(param)) !== v) this.set(param, v); });
      root.append(b);
      return [v, b] as const;
    });
    return {
      root,
      set: v => { for (const [bv, b] of buttons) b.setAttribute('aria-checked', String(bv === v)); },
    };
  }

  private stepBtn(text: string, label: string, on: () => void): HTMLButtonElement {
    const b = el('button', 'chd-step', text);
    b.type = 'button';
    b.setAttribute('aria-label', label);
    b.addEventListener('click', on);
    return b;
  }

  private labelled(text: string, control: HTMLElement): HTMLElement {
    const box = el('div', 'chd-field');
    box.append(el('span', 'chd-lab', text), control);
    return box;
  }

  /** Mode 1: the Groove chord picker for one input pitch class, each option named on that note. */
  private openPicker(pc: number): void {
    if (this.p.mode !== MODE_CHORDS) return;
    const reopen = this.pop?.dataset.pc === String(pc);
    this.closePop();
    if (reopen) return;
    const current = this.p.c[pc] ?? 0;
    const pop = el('div', 'chd-pop');
    pop.dataset.testid = `chord-pop-${this.c.moduleId}`;
    pop.dataset.pc = String(pc);
    const option = (q: number, text: string, title: string) => {
      const b = el('button', 'chd-opt', text);
      b.type = 'button';
      b.title = title;
      b.dataset.testid = `chord-opt-${this.c.moduleId}-${q}`;
      b.setAttribute('aria-pressed', String(q === current));
      b.addEventListener('click', e => {
        e.stopPropagation();
        this.closePop();
        this.set(`c${pc}`, q);
      });
      pop.append(b);
    };
    pop.append(el('div', 'chd-ph', `On ${PC_NAMES[pc]}`));
    for (const [group, values] of PICKER) {
      pop.append(el('div', 'chd-ph', group));
      for (const q of values) option(q, PC_NAMES[pc] + QUALITIES[q - 1]![1], QUALITIES[q - 1]![0]);
    }
    pop.append(el('div', 'chd-ph', 'One note'));
    option(0, '—', 'Single note');
    pop.addEventListener('pointerdown', e => e.stopPropagation());
    this.keyBlock.append(pop);
    this.pop = pop;
    this.c.layoutChanged?.();
    document.addEventListener('pointerdown', this.closeOnOutside, true);
    document.addEventListener('keydown', this.closeOnEscape);
  }

  private closePop(): void {
    if (!this.pop) return;
    this.pop.remove();
    this.pop = undefined;
    this.c.layoutChanged?.();
    document.removeEventListener('pointerdown', this.closeOnOutside, true);
    document.removeEventListener('keydown', this.closeOnEscape);
  }
}
