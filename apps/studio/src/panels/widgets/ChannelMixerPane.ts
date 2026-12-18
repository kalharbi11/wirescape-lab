// SPDX-License-Identifier: GPL-3.0-only
import { el } from '../../app/dom';
import type { PaneContext } from '../panes';
import type { Knob } from './Knob';
import { Slider } from './Slider';
import './channel-mixer.css';

const CHANNELS = 8, SMALLEST = 4;
const FLOOR_DB = -60, TOP_DB = 6;
/** The level taper's curve; `kFaderCurve` in `app/modules/channel_mixer/dsp.h`. */
const CURVE = -1.5;
const PEAK_HOLD = 1; // seconds
const clamp01 = (n: number) => (n < 0 ? 0 : n > 1 ? 1 : n);

/** dB to fader position and back. The meters use the same scale, so 0 dB lines up on both. */
const toNorm = (db: number) => Math.log1p(clamp01((db - FLOOR_DB) / (TOP_DB - FLOOR_DB)) * Math.expm1(CURVE)) / CURVE;
const toDb = (n: number) => FLOOR_DB + (TOP_DB - FLOOR_DB) * (Math.expm1(CURVE * clamp01(n)) / Math.expm1(CURVE));

interface Bar { cover: HTMLElement; hold: HTMLElement; level: number; held: number; heldAt: number }
interface Strip { root: HTMLElement; name: HTMLElement; level: Slider; pan: Knob | null }

/**
 * Channel Mixer (`essentials.channel_mixer`): one strip per channel with its source's name, a level fader over a
 * stereo meter, and pan; then the master and the − / + that sets how many strips show (parameter `channels`, so it
 * saves and undoes). The card hides strips and lines its jacks up with them (`data-rail-group`). Meters and the rust
 * fader tick come only from received readouts: m0..m5 pack three 8-bit levels, f0 and f1 four 6-bit fader positions.
 */
export class ChannelMixerPane {
  readonly root = el('div', 'cmix');
  private readonly strips: Strip[] = [];
  private readonly master: Slider;
  private readonly bars: Bar[] = [];
  private readonly count = el('span', 'cmix-count');
  private readonly less = this.button('−', 'Remove the last channel', -1);
  private readonly more = this.button('+', 'Add a channel', 1);
  private readonly unbind: () => void;
  private shown = 0;
  private names = '';

  constructor(private readonly c: PaneContext) {
    const id = c.moduleId;
    this.root.dataset.testid = `cmix-${id}`;
    for (let n = 1; n <= CHANNELS; n++) {
      const root = el('div', 'cmix-strip');
      root.dataset.railGroup = String(n - 1);
      root.dataset.testid = `cmix-strip-${id}-${n}`;
      const name = el('span', 'cmix-name');
      const head = el('div', 'cmix-head');
      head.append(el('span', 'cmix-number', String(n)), name);
      const level = this.slider(`level${n}`, `Level ${n}`, t => {
        const codes = t.readouts?.[id]?.[n <= 4 ? 'f0' : 'f1'];
        if (typeof codes !== 'number' || !this.moving(n)) return undefined;
        return toDb((Math.floor(codes / 64 ** ((n - 1) % 4)) % 64) / 63);
      });
      const main = el('div', 'cmix-main');
      main.append(head, this.target(`level${n}`, level), this.meter());
      const pan = c.knob(`pan${n}`, 'S', 'Pan');
      root.append(main);
      if (pan) root.append(pan.root);
      this.strips.push({ root, name, level, pan });
      this.root.append(root);
    }
    this.master = this.slider('master', 'Master');
    const out = el('div', 'cmix-main cmix-out');
    out.append(el('div', 'cmix-head', 'Out'), this.target('master', this.master), this.meter());
    this.count.dataset.testid = `cmix-count-${id}`;
    const step = el('div', 'cmix-step');
    step.append(this.less, this.more, this.count);
    const foot = el('div', 'cmix-foot');
    foot.append(out, step);
    this.root.append(foot);

    this.unbind = c.ticker.bind(id, t => {
      this.label();
      const r = t.readouts?.[id];
      if (!r) return;
      this.bars.forEach((bar, i) => {
        const pack = r[`m${Math.floor(i / 3)}`];
        if (typeof pack === 'number' && Number.isFinite(pack)) this.paint(bar, Math.floor(pack / 256 ** (i % 3)) % 256, t.time);
      });
    });
    this.refresh();
  }

  private button(text: string, title: string, by: number): HTMLButtonElement {
    const b = el('button', 'cmix-btn', text) as HTMLButtonElement;
    b.type = 'button';
    b.title = title;
    b.setAttribute('aria-label', title);
    b.addEventListener('pointerdown', e => e.stopPropagation());
    b.addEventListener('click', () => {
      this.c.setValue('channels', Math.min(CHANNELS, Math.max(SMALLEST, this.visible() + by)));
      this.refresh();
    });
    return b;
  }

  private slider(pid: string, name: string, liveValue?: ConstructorParameters<typeof Slider>[0]['liveValue']): Slider {
    const c = this.c;
    return new Slider({
      param: { ...c.param(pid)!, name }, moduleId: c.moduleId, ticker: c.ticker, liveValue,
      travel: { toNorm, toValue: toDb },
      getValue: () => c.getValue(pid), setValue: (v, commit) => c.setValue(pid, v, commit),
    });
  }

  /** The canvas takes cable drops, Map and MIDI Learn on anything marked up like a knob. */
  private target(pid: string, slider: Slider): HTMLElement {
    const box = el('div', 'knob-unit cmix-level');
    box.dataset.param = pid;
    box.dataset.modulatable = 'true';
    box.dataset.testid = `knob-${this.c.moduleId}-${pid}`;
    box.append(slider.root);
    return box;
  }

  private meter(): HTMLElement {
    const root = el('div', 'cmix-meter');
    root.style.setProperty('--zero', `${(toNorm(0) * 100).toFixed(1)}%`);
    root.style.setProperty('--warm', `${(toNorm(-6) * 100).toFixed(1)}%`);
    for (let i = 0; i < 2; i++) {
      const track = el('div', 'cmix-bar');
      track.dataset.testid = `cmix-bar-${this.c.moduleId}-${this.bars.length}`;
      const bar: Bar = { cover: el('i', 'cmix-cover'), hold: el('i', 'cmix-hold'), level: -1, held: 0, heldAt: 0 };
      track.append(bar.cover, bar.hold);
      this.bars.push(bar);
      root.append(track);
    }
    return root;
  }

  private paint(bar: Bar, code: number, time: number): void {
    const level = code === 0 ? 0 : toNorm(-60 + (code / 255) * 72);
    if (level !== bar.level) {
      bar.level = level;
      bar.cover.style.transform = `translateX(${(level * 100).toFixed(1)}%)`;
      bar.cover.parentElement!.dataset.level = level.toFixed(3);
    }
    if (level >= bar.held || time < bar.heldAt) { bar.held = level; bar.heldAt = time; }
    else if (time - bar.heldAt > PEAK_HOLD) bar.held = Math.max(level, bar.held - 0.02);
    else return;
    bar.hold.style.transform = `translateX(${(bar.held * 100).toFixed(1)}%)`;
    bar.hold.style.opacity = bar.held > 0.01 ? '1' : '0';
  }

  /** Something other than the hand moves channel n's level: its level input or a modulation. */
  private moving(n: number): boolean {
    return this.c.doc.connections.some(k => k.to.module === this.c.moduleId
      && (k.to.port === `level${n}_cv` || k.to.port === `level${n}`));
  }

  /** Highest channel with any cable; the card keeps showing it whatever `channels` says. */
  private patched(): number {
    let n = 0;
    for (const k of this.c.doc.connections) {
      const at = k.to.module === this.c.moduleId && /^(?:in|level|pan)(\d)/.exec(k.to.port);
      if (at) n = Math.max(n, Number(at[1]));
    }
    return n;
  }
  private visible(): number { return Math.max(this.patched(), Math.round(this.c.getValue('channels'))); }

  /** Name each strip after what is plugged into it, and keep − / + honest. */
  private label(): void {
    const doc = this.c.doc, names = Array<string>(CHANNELS).fill('');
    for (const k of doc.connections) {
      const at = k.to.module === this.c.moduleId && /^in(\d)_[lr]$/.exec(k.to.port);
      if (!at) continue;
      const type = doc.modules.get(k.from.module)?.module ?? '';
      names[Number(at[1]) - 1] ||= doc.label(k.from.module) ?? (type.split('.').pop() ?? '').replace(/_/g, ' ');
    }
    const patched = this.patched(), shown = this.visible(), key = `${names.join('|')}|${patched}|${shown}`;
    if (key === this.names) return;
    this.names = key;
    this.strips.forEach((s, i) => {
      s.name.textContent = s.name.title = names[i]!;
      s.root.classList.toggle('empty', !names[i]);
    });
    this.count.textContent = `${shown} of ${CHANNELS}`;
    this.more.disabled = shown >= CHANNELS;
    this.less.disabled = shown <= SMALLEST || patched >= shown;
    this.less.title = patched >= shown && shown > SMALLEST ? `Unplug channel ${shown} to remove it` : 'Remove the last channel';
  }

  refresh(): void {
    for (const s of this.strips) { s.level.refresh(); s.pan?.refresh(); }
    this.master.refresh();
    this.label();
    const shown = this.visible();
    if (shown !== this.shown) { this.shown = shown; this.c.layoutChanged?.(); }
  }

  destroy(): void {
    this.unbind();
    for (const s of this.strips) { s.level.destroy(); s.pan?.destroy(); }
    this.master.destroy();
  }
}
