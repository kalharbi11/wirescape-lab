// SPDX-License-Identifier: GPL-3.0-only
import type { Telemetry } from '../../engine/EngineClient';
import type { Pane, PaneContext } from '../panes';
import { el, motionOff, type TouchSurface } from '../../app/dom';
import { CanvasPane, makeLayer } from './canvasBase';
import {
  CLOUDS, CONTROLS, TILES, TILE_H, TILE_W, clamp, gripDistance, gripRadius, readRecordings, round4, unpack,
  type Recording,
} from './SoundFieldModel';
import { StripSlider } from './SoundFieldStrip';
import './sound-field.css';

const LIVE = 1;
const HANDLE = 10;
/** The grip sits down and to the right of the handle. */
const DIAGONAL = Math.SQRT1_2;
const TAP_MS = 350;
const WHEEL_HOLD_MS = 400;
/** A position older than this is no longer "now": fall back to the parameters. */
const STALE_MS = 1000;
const MAX_GRAINS = 48;

interface Colors {
  ink: string; graph: string; mute: string; hair: string; card: string; card2: string; dot: string;
  rust: string; sans: string; cloud: string[];
}
interface Hit { kind: 'move' | 'ring' | 'grip' | 'tile'; i: number }
interface Gesture {
  kind: Hit['kind'] | 'pinch' | 'done';
  i: number;
  /** Pointer position in field px, at the start and now. */
  x0: number; y0: number; x: number; y: number;
  /** Values at the start; `r` is the reach in px. */
  vx: number; vy: number; r: number;
  clientX: number; clientY: number;
  moved: boolean;
  /** Pinch: the two fingers' distance at the start, and the other finger. */
  spread: number; partner: number;
}
interface Grain { x: number; y: number; at: number; life: number }

/**
 * Sound Field display: recordings as tiles on a 3:2 surface, clouds of grains over them, and one
 * strip of controls for whatever is selected.
 *
 * Positions are ordinary parameters, so a gesture is a run of `setValue` calls and `History`
 * closes one undo step when the pointer lifts. Grains and the clouds' drifting bodies come only
 * from the module's packed readouts (`g1..g4`, `p1..p4`): without them a cloud sits at its
 * parameters and no grain is drawn. Tiles and waveforms live in one cached layer.
 */
export class SoundFieldPane implements Pane {
  readonly root = el('div', 'sf-pane');
  private readonly field: TouchSurface = el('div', 'sf-field');
  private readonly cv = new CanvasPane('sf-canvas', 3);
  private readonly recordings: Recording[];
  private readonly cloudEls: HTMLButtonElement[] = [];
  private readonly tileEls: HTMLButtonElement[] = [];
  private readonly chips: HTMLButtonElement[] = [];
  private readonly add = el('button', 'sf-add', '+ Tile');
  private readonly sliders: StripSlider[] = [];
  private readonly controls = el('div', 'sf-controls');
  private readonly picker = el('div', 'sf-picker');
  private readonly caption = el('span', 'sf-caption');
  private readonly offTicker: () => void;

  private cloud = 0;
  private tile: number | null = null;
  private readonly lastLevel: number[] = Array(CLOUDS).fill(0.7);
  private readonly gestures = new Map<number, Gesture>();
  private hover = -1;
  private tap = { key: '', at: -1e9 };
  private wheel = { cloud: -1, at: -1e9 };
  private writing = false;

  private colors: Colors | null = null;
  private theme = '';
  private layer: HTMLCanvasElement | null = null;
  private layerKey = '';
  private sprites: HTMLCanvasElement[] = [];
  /** Width of each tile's drawn name, for grabbing a tile by it. */
  private readonly tagW: number[] = Array(TILES).fill(0);

  private telemetry: Telemetry | null = null;
  private readonly grainWord: (number | null)[] = Array(CLOUDS).fill(null);
  private readonly grains: Grain[][] = Array.from({ length: CLOUDS }, () => []);
  private spawned = 0;
  /** Where each cloud really is, from `p1..p4`. */
  private readonly now: ({ x: number; y: number } | null)[] = Array(CLOUDS).fill(null);
  private nowAt = -1e9;
  private effective: Record<string, number> | undefined;
  private live = { recording: false, holds: false, head: 0 };

  constructor(private readonly c: PaneContext) {
    const id = c.moduleId;
    this.recordings = readRecordings(c.options.recordings);
    this.root.dataset.testid = `sf-${id}`;
    this.field.dataset.testid = `sf-field-${id}`;
    this.field.dataset.ownTouch = '';
    this.field.setAttribute('role', 'group');
    this.field.setAttribute('aria-label', 'Sound field');
    this.field.append(this.cv.root);
    this.cv.canvas.setAttribute('aria-hidden', 'true');
    this.cv.onResize = () => { this.layer = null; this.draw(); };

    const spot = (cls: string, name: string) => {
      const b = el('button', cls);
      b.type = 'button';
      b.dataset.testid = `sf-${name}`;
      this.field.append(b);
      return b;
    };
    for (let i = 0; i < TILES; i++) {
      const b = spot('sf-spot sf-spot-tile', `tile-${id}-${i + 1}`);
      b.addEventListener('click', () => {
        this.select(null, i);
        this.picker.querySelector<HTMLElement>('[aria-checked="true"]')?.focus();
      });
      b.addEventListener('keydown', e => this.tileKey(e, i));
      this.tileEls.push(b);
    }
    for (let i = 0; i < CLOUDS; i++) {
      const b = spot('sf-spot sf-spot-cloud', `cloud-${id}-${i + 1}`);
      b.addEventListener('focus', () => this.select(i, null));
      b.addEventListener('click', () => this.toggle(i));
      b.addEventListener('keydown', e => this.cloudKey(e, i));
      this.cloudEls.push(b);
    }

    const bar = el('div', 'sf-bar'), chips = el('div', 'sf-chips');
    chips.setAttribute('role', 'group');
    chips.setAttribute('aria-label', 'Clouds');
    for (let i = 0; i < CLOUDS; i++) {
      const b = el('button', 'sf-chip', String(i + 1));
      b.type = 'button';
      b.title = `Cloud ${i + 1}. Double-click to switch it on or off`;
      b.dataset.testid = `sf-chip-${id}-${i + 1}`;
      b.style.setProperty('--sf-cloud', `var(--sf-cloud-${i + 1})`);
      b.addEventListener('click', e => {
        this.select(i, null);
        if (this.tapped(`chip${i}`, e.timeStamp)) this.toggle(i);
      });
      this.chips.push(b);
      chips.append(b);
    }
    this.add.type = 'button';
    this.add.title = 'Put an empty tile back on the field';
    this.add.setAttribute('aria-label', 'Add a tile');
    this.add.dataset.testid = `sf-add-${id}`;
    this.add.addEventListener('click', () => this.addTile());
    bar.append(chips, this.caption, this.add);

    for (const k of CONTROLS) {
      const s = new StripSlider({
        testid: `sf-${k.key}-${id}`, label: k.label, text: k.text, snap: k.snap,
        param: () => c.param(cloudId(this.cloud, k.key)),
        who: () => `Cloud ${this.cloud + 1}`,
        get: pid => c.getValue(pid),
        set: (pid, v, commit) => this.write({ [pid]: v }, commit),
      });
      this.sliders.push(s);
      this.controls.append(s.root);
    }
    this.controls.dataset.testid = `sf-controls-${id}`;
    this.picker.dataset.testid = `sf-picker-${id}`;
    this.picker.setAttribute('role', 'radiogroup');
    const strip = el('div', 'sf-strip');
    strip.append(this.controls, this.picker);
    this.root.append(this.field, bar, strip);

    this.field.ownsTouch = e => {
      if (this.gestures.size) return true;
      const p = this.point(e);
      return !!this.hit(p.x, p.y, true, p.scale);
    };
    this.field.addEventListener('pointerdown', e => this.down(e));
    this.field.addEventListener('pointermove', e => this.move(e));
    this.field.addEventListener('pointerup', e => this.up(e));
    this.field.addEventListener('pointercancel', e => this.up(e));
    this.field.addEventListener('pointerleave', () => { if (!this.gestures.size) this.setHover(null); });
    this.field.addEventListener('wheel', e => this.onWheel(e), { passive: false });

    // The canvas already shows what a pointer chose; only keyboard use needs the focus ring.
    for (const type of ['keydown', 'focusout'])
      this.root.addEventListener(type, () => this.root.classList.remove('by-pointer'), true);

    this.offTicker = c.ticker.bind(id, t => this.tick(t), true); // grains fade between telemetry frames
    this.refresh();
  }

  // ---- parameters -------------------------------------------------------

  private cloudValue(i: number, key: string): number { return this.c.getValue(cloudId(i, key)); }
  private tileValue(i: number, key: string): number { return this.c.getValue(tileId(i, key)); }
  private source(i: number): number { return Math.round(this.tileValue(i, 'source')); }

  /** Several parameters at once; the pane repaints once, not once per parameter. */
  private write(values: Record<string, number>, commit: boolean): void {
    this.writing = true;
    try {
      for (const [id, v] of Object.entries(values)) {
        const p = this.c.param(id);
        if (p) this.c.setValue(id, clamp(round4(v), p.minimum, p.maximum), commit);
      }
    } finally { this.writing = false; }
    this.refresh();
  }

  private sourceName(s: number): string {
    if (s === 0) return 'Empty';
    if (s === LIVE) return 'Live';
    return this.recordings[s - 2]?.name
      ?? this.c.param('t1_source')?.choices?.find(c => c.value === s)?.label ?? `Recording ${s - 1}`;
  }

  // ---- selection --------------------------------------------------------

  /** A tile, or (tile null) a cloud; both null goes back to the last cloud. */
  private select(cloud: number | null, tile: number | null): void {
    const next = cloud ?? this.cloud;
    if (next === this.cloud && tile === this.tile) return;
    this.cloud = next;
    this.tile = tile;
    this.refresh();
  }

  private toggle(i: number): void {
    const v = this.cloudValue(i, 'level');
    if (v > 0) this.lastLevel[i] = v;
    this.write({ [cloudId(i, 'level')]: v > 0 ? 0 : this.lastLevel[i]! }, true);
  }

  /** True on the second tap of a pair on the same thing. */
  private tapped(key: string, at: number): boolean {
    const twice = this.tap.key === key && at - this.tap.at < TAP_MS;
    this.tap = twice ? { key: '', at: -1e9 } : { key, at };
    return twice;
  }

  /** Brings back the first empty tile where it was, with a recording that is not on the field yet. */
  private addTile(): void {
    const used = this.tileEls.map((_, k) => this.source(k));
    const i = used.indexOf(0);
    if (i < 0) return;
    const max = this.c.param(tileId(i, 'source'))?.maximum ?? 1;
    const free = Array.from({ length: max }, (_, k) => (k + 2 <= max ? k + 2 : LIVE)).find(s => !used.includes(s));
    this.tile = i;
    this.write({ [tileId(i, 'source')]: free ?? Math.min(2, max) }, true);
  }

  // ---- keyboard ---------------------------------------------------------

  private arrows(e: KeyboardEvent, idX: string, idY: string): boolean {
    const dx = e.key === 'ArrowRight' ? 1 : e.key === 'ArrowLeft' ? -1 : 0;
    const dy = e.key === 'ArrowDown' ? 1 : e.key === 'ArrowUp' ? -1 : 0;
    if ((!dx && !dy) || e.ctrlKey || e.metaKey || e.altKey) return false;
    const step = e.shiftKey ? 0.002 : 0.01, id = dx ? idX : idY;
    this.write({ [id]: this.c.getValue(id) + (dx || dy * 1.5) * step }, true);
    return true;
  }

  private cloudKey(e: KeyboardEvent, i: number): void {
    const grow = e.ctrlKey || e.metaKey ? 0 : e.key === '+' || e.key === '=' ? 1.08 : e.key === '-' ? 1 / 1.08 : 0;
    if (grow) this.write({ [cloudId(i, 'reach')]: this.cloudValue(i, 'reach') * grow }, true);
    else if (!this.arrows(e, cloudId(i, 'x'), cloudId(i, 'y'))) return;
    e.preventDefault(); e.stopPropagation();
  }

  private tileKey(e: KeyboardEvent, i: number): void {
    if (!this.arrows(e, tileId(i, 'x'), tileId(i, 'y'))) return;
    e.preventDefault(); e.stopPropagation();
  }

  // ---- pointers ---------------------------------------------------------

  /** Pointer position in field px. The card sits in a zoomed world, so go through the screen rect. */
  private point(e: { clientX: number; clientY: number }): { x: number; y: number; scale: number } {
    const b = this.field.getBoundingClientRect();
    const scale = this.cv.width && b.width ? this.cv.width / b.width : 1;
    return { x: (e.clientX - b.left) * scale, y: (e.clientY - b.top) * scale, scale };
  }

  /** What is under a point. `scale` is field px per screen px, so touch targets keep their size on screen. */
  private hit(x: number, y: number, touch: boolean, scale: number): Hit | null {
    const W = this.cv.width, H = this.cv.height;
    if (!W) return null;
    const near = touch ? 22 * scale : Math.max(HANDLE + 3, 9 * scale);
    const band = touch ? 12 * scale : Math.max(5, 5 * scale);
    let best: Hit | null = null, bestD = near;
    const clouds = range(CLOUDS).map(i => {
      const cx = this.cloudValue(i, 'x') * W, cy = this.cloudValue(i, 'y') * H;
      return { i, cx, cy, r: this.cloudValue(i, 'reach') * W, d: Math.hypot(x - cx, y - cy) };
    });
    for (const k of clouds) if (k.d <= bestD) { bestD = k.d; best = { kind: 'move', i: k.i }; }
    if (this.tile === null) {
      const k = clouds[this.cloud]!, g = gripDistance(k.r) * DIAGONAL;
      if (Math.hypot(x - k.cx - g, y - k.cy - g) <= bestD) best = { kind: 'grip', i: k.i };
    }
    if (best) return best;
    bestD = band;
    for (const k of clouds) {
      const d = Math.abs(k.d - k.r) - (k.i === this.cloud ? 1 : 0);
      if (d <= bestD) { bestD = d; best = { kind: 'ring', i: k.i }; }
    }
    if (best) return best;
    // A tile's name is always a way to grab it, even under a wide cloud.
    const tiles = this.tileOrder().reverse().map(i => ({
      i, l: (this.tileValue(i, 'x') - TILE_W / 2) * W, t: (this.tileValue(i, 'y') - TILE_H / 2) * H,
    }));
    const inside = (k: { l: number; t: number }, w: number, h: number) => x >= k.l && y >= k.t && x <= k.l + w && y <= k.t + h;
    const tag = tiles.find(k => inside(k, this.tagW[k.i]! + 16, 20));
    if (tag) return { kind: 'tile', i: tag.i };
    const over = clouds.filter(k => k.d < k.r).sort((a, b) => a.r - b.r)[0];
    if (over) return { kind: 'move', i: over.i };
    const tile = tiles.find(k => inside(k, TILE_W * W, TILE_H * H));
    return tile ? { kind: 'tile', i: tile.i } : null;
  }

  private down(e: PointerEvent): void {
    if (e.button !== 0) return;
    const p = this.point(e);
    const hit = this.hit(p.x, p.y, e.pointerType === 'touch', p.scale);
    const onCloud = hit !== null && hit.kind !== 'tile';
    const taken = onCloud && [...this.gestures.values()].some(g => g.kind !== 'tile' && g.i === hit.i);
    const held = [...this.gestures].find(([, g]) =>
      (g.kind === 'move' || g.kind === 'ring' || g.kind === 'grip') && (!onCloud || g.i === hit.i));
    if (held && (!onCloud || taken)) {
      // A second finger beside a held cloud pinches it; the first finger stops moving it.
      const [otherId, other] = held;
      const r = this.cloudValue(other.i, 'reach') * this.cv.width;
      const d = Math.hypot(p.x - other.x, p.y - other.y);
      if (!hit || onCloud || d < Math.max(r * 1.5, 90 * p.scale)) {
        e.preventDefault(); e.stopPropagation();
        this.field.setPointerCapture(e.pointerId);
        const pinch: Gesture = { ...other, kind: 'pinch', r, spread: Math.max(d, 10), moved: true };
        this.gestures.set(otherId, { ...pinch, partner: e.pointerId });
        this.gestures.set(e.pointerId, { ...pinch, x: p.x, y: p.y, partner: otherId });
        return;
      }
    }
    if (!hit || taken) {
      // Empty field: an ordinary click on the card (it selects the module) that closes the picker.
      if (!this.gestures.size) this.select(null, null);
      return;
    }
    e.preventDefault(); e.stopPropagation();
    this.field.setPointerCapture(e.pointerId);
    const { i } = hit;
    this.select(onCloud ? i : null, onCloud ? null : i);
    (onCloud ? this.cloudEls : this.tileEls)[i]!.focus({ preventScroll: true });
    const value = (key: string) => (onCloud ? this.cloudValue(i, key) : this.tileValue(i, key));
    this.gestures.set(e.pointerId, {
      kind: hit.kind, i, x0: p.x, y0: p.y, x: p.x, y: p.y, vx: value('x'), vy: value('y'),
      r: onCloud ? value('reach') * this.cv.width : 0,
      clientX: e.clientX, clientY: e.clientY, moved: false, spread: 0, partner: -1,
    });
    this.root.classList.add('dragging', 'by-pointer');
  }

  private move(e: PointerEvent): void {
    const g = this.gestures.get(e.pointerId);
    const p = this.point(e);
    if (!g) {
      if (e.pointerType !== 'touch' && !this.gestures.size) this.setHover(this.hit(p.x, p.y, false, p.scale));
      return;
    }
    e.stopPropagation();
    g.x = p.x; g.y = p.y;
    if (g.kind === 'done') return;
    // A few px of slack, so a tap never nudges anything.
    if (!g.moved && Math.hypot(e.clientX - g.clientX, e.clientY - g.clientY) < (e.pointerType === 'touch' ? 6 : 3)) return;
    g.moved = true;
    this.write(this.valuesFor(g), false);
  }

  private valuesFor(g: Gesture): Record<string, number> {
    const W = this.cv.width, H = this.cv.height;
    const x = g.vx + (g.x - g.x0) / W, y = g.vy + (g.y - g.y0) / H;
    if (g.kind === 'tile') return {
      [tileId(g.i, 'x')]: clamp(x, TILE_W / 2, 1 - TILE_W / 2), [tileId(g.i, 'y')]: clamp(y, TILE_H / 2, 1 - TILE_H / 2),
    };
    if (g.kind === 'move') return { [cloudId(g.i, 'x')]: x, [cloudId(g.i, 'y')]: y };
    const id = cloudId(g.i, 'reach');
    if (g.kind === 'pinch') {
      const o = this.gestures.get(g.partner);
      return o ? { [id]: g.r * Math.hypot(g.x - o.x, g.y - o.y) / g.spread / W } : {};
    }
    const cx = g.vx * W, cy = g.vy * H;
    const d0 = Math.hypot(g.x0 - cx, g.y0 - cy), d = Math.hypot(g.x - cx, g.y - cy);
    return { [id]: (g.kind === 'grip' ? gripRadius(d + gripDistance(g.r) - d0) : g.r + d - d0) / W };
  }

  private up(e: PointerEvent): void {
    const g = this.gestures.get(e.pointerId);
    if (!g) return;
    e.stopPropagation();
    if (g.moved && g.kind !== 'done') {
      const values = this.valuesFor(g);
      // The finger left on the glass after a pinch does nothing more until it lifts.
      const other = g.kind === 'pinch' ? this.gestures.get(g.partner) : undefined;
      if (other) other.kind = 'done';
      this.write(values, true);
    }
    this.gestures.delete(e.pointerId);
    if (!this.gestures.size) this.root.classList.remove('dragging');
    if (!g.moved && e.type === 'pointerup' && g.kind !== 'tile' && this.tapped(`cloud${g.i}`, e.timeStamp)) this.toggle(g.i);
  }

  private setHover(h: Hit | null): void {
    this.field.style.cursor = !h ? '' : h.kind === 'ring' || h.kind === 'grip' ? 'nwse-resize' : 'grab';
    const i = h && h.kind !== 'tile' ? h.i : -1;
    if (i === this.hover) return;
    this.hover = i;
    this.draw();
  }

  /** The wheel over a cloud changes its reach; anywhere else it still zooms the canvas. */
  private onWheel(e: WheelEvent): void {
    const p = this.point(e);
    const hit = this.hit(p.x, p.y, false, p.scale);
    // Stay with the cloud while the wheel turns, even after it shrinks away from the pointer.
    const i = e.timeStamp - this.wheel.at < WHEEL_HOLD_MS ? this.wheel.cloud : hit && hit.kind !== 'tile' ? hit.i : -1;
    if (i < 0) return;
    e.preventDefault(); e.stopPropagation();
    this.wheel = { cloud: i, at: e.timeStamp };
    this.select(i, null);
    const factor = Math.exp(-clamp(e.deltaY, -200, 200) * (e.ctrlKey ? 0.01 : 0.001));
    this.write({ [cloudId(i, 'reach')]: this.cloudValue(i, 'reach') * factor }, true);
  }

  // ---- telemetry --------------------------------------------------------

  private tick(t: Telemetry): void {
    const now = performance.now();
    let dirty = (document.documentElement.dataset.theme ?? '') !== this.theme;
    if (t !== this.telemetry) {
      this.telemetry = t;
      const r = t.readouts?.[this.c.moduleId];
      if (r && this.readouts(r, now)) dirty = true;
      const effective = t.effective?.[this.c.moduleId];
      if (effective || this.effective) {
        this.effective = effective;
        this.markLive();
        dirty = true;
      }
    }
    if (this.now[0] && now - this.nowAt > STALE_MS) {
      this.now.fill(null);
      this.live = { recording: false, holds: false, head: 0 };
      dirty = true;
    }
    if (dirty || this.grains.some(g => g.length)) this.draw();
  }

  private markLive(): void {
    CONTROLS.forEach((k, i) => this.sliders[i]!.live(this.effective?.[cloudId(this.cloud, k.key)]));
  }

  private readouts(r: Record<string, number>, now: number): boolean {
    let changed = false;
    for (let i = 0; i < CLOUDS; i++) {
      const word = r[`g${i + 1}`], g = unpack(word);
      if (!g) continue;
      // The first word only says where the count stands: that grain may be long gone.
      if (this.grainWord[i] !== null && this.grainWord[i] !== word) {
        const size = this.effective?.[cloudId(i, 'size')] ?? this.cloudValue(i, 'size');
        const list = this.grains[i]!;
        list.push({ x: g.x, y: g.y, at: now, life: Math.max(160, size * 1000) });
        if (list.length > MAX_GRAINS) list.shift();
        this.root.dataset.grains = String(++this.spawned);
        changed = true;
      }
      this.grainWord[i] = word!;
    }
    const [a, b, c, d] = range(CLOUDS).map(i => unpack(r[`p${i + 1}`]));
    if (!a || !b || !c || !d) return changed;
    this.nowAt = now;
    [a, b, c, d].forEach((q, i) => {
      const was = this.now[i];
      if (was && was.x === q.x && was.y === q.y) return;
      this.now[i] = { x: q.x, y: q.y };
      changed = true;
    });
    const live = { recording: !!(a.extra & 1), holds: !!(a.extra & 2), head: (b.extra | c.extra << 2 | d.extra << 4) / 63 };
    if (live.recording !== this.live.recording || live.holds !== this.live.holds || live.head !== this.live.head) {
      this.live = live;
      this.root.dataset.live = live.recording ? 'recording' : live.holds ? 'holds' : 'empty';
      changed = true;
    }
    return changed;
  }

  // ---- DOM --------------------------------------------------------------

  refresh(): void {
    if (this.writing) return;
    const percent = (v: number) => `${Math.round(v * 100)}%`;
    if (this.tile !== null && this.source(this.tile) === 0) this.tile = null;
    for (let i = 0; i < CLOUDS; i++) {
      const x = this.cloudValue(i, 'x'), y = this.cloudValue(i, 'y'), level = this.cloudValue(i, 'level'), on = level > 0;
      if (on) this.lastLevel[i] = level;
      place(this.cloudEls[i]!, x, y);
      label(this.cloudEls[i]!, `Cloud ${i + 1}, ${on ? 'on' : 'off'}, ${percent(x)} across, ${percent(y)} down`);
      const chip = this.chips[i]!;
      chip.classList.toggle('audible', on);
      chip.setAttribute('aria-pressed', String(this.tile === null && i === this.cloud));
      label(chip, `Cloud ${i + 1}, ${on ? 'on' : 'off'}`);
    }
    for (let i = 0; i < TILES; i++) {
      const s = this.source(i), x = this.tileValue(i, 'x'), y = this.tileValue(i, 'y');
      this.tileEls[i]!.hidden = s === 0;
      place(this.tileEls[i]!, x, y);
      label(this.tileEls[i]!, `Tile ${i + 1}, ${this.sourceName(s)}, ${percent(x)} across, ${percent(y)} down`);
    }
    this.add.hidden = this.tileEls.every(b => !b.hidden);
    this.controls.hidden = this.tile !== null;
    this.picker.hidden = this.tile === null;
    const caption = this.tile === null ? `Cloud ${this.cloud + 1}` : 'Choose a sound for this tile';
    if (this.caption.textContent !== caption) this.caption.textContent = caption;
    for (const s of this.sliders) s.refresh();
    this.markLive();
    this.paintPicker();
    this.root.dataset.cloud = String(this.cloud + 1);
    this.root.dataset.tile = this.tile === null ? '' : String(this.tile + 1);
    this.draw();
  }

  private paintPicker(): void {
    const max = this.c.param('t1_source')?.maximum ?? 1;
    if (!this.picker.childElementCount) {
      const sources = [...range(Math.max(0, max - 1)).map(k => k + 2), LIVE, 0];
      this.picker.append(...sources.map(s => {
        const b = el('button', 'sf-option', this.sourceName(s));
        b.type = 'button';
        b.title = this.sourceName(s);
        b.dataset.value = String(s);
        b.dataset.testid = `sf-source-${this.c.moduleId}-${s}`;
        b.setAttribute('role', 'radio');
        b.addEventListener('click', () => { if (this.tile !== null) this.write({ [tileId(this.tile, 'source')]: s }, true); });
        b.addEventListener('keydown', e => {
          const step = e.key === 'ArrowRight' || e.key === 'ArrowDown' ? 1 : e.key === 'ArrowLeft' || e.key === 'ArrowUp' ? -1 : 0;
          if (!step) return;
          e.preventDefault(); e.stopPropagation();
          const all = [...this.picker.children] as HTMLElement[];
          all[(all.indexOf(b) + step + all.length) % all.length]!.focus();
        });
        return b;
      }));
    }
    if (this.tile === null) return;
    this.picker.setAttribute('aria-label', `Sound for tile ${this.tile + 1}`);
    const chosen = String(this.source(this.tile));
    for (const b of this.picker.children) b.setAttribute('aria-checked', String((b as HTMLElement).dataset.value === chosen));
  }

  // ---- painting ---------------------------------------------------------

  private readColors(): Colors | null {
    const theme = document.documentElement.dataset.theme ?? '';
    if (this.colors && theme === this.theme) return this.colors;
    if (!this.root.isConnected) return null;
    const cs = getComputedStyle(this.root), g = (n: string) => cs.getPropertyValue(`--${n}`).trim();
    this.theme = theme;
    this.layer = null;
    this.colors = {
      ink: g('ink'), graph: g('graph'), mute: g('mute'), hair: g('hair'), card: g('card'), card2: g('card2'),
      dot: g('dot'), rust: g('rust'), sans: g('sans'), cloud: range(CLOUDS).map(i => g(`sf-cloud-${i + 1}`)),
    };
    // One soft round stamp per cloud colour, scaled for grains and bodies: no gradients per frame.
    this.sprites = this.colors.cloud.map(color => {
      const { cv, ctx } = makeLayer(128, 128, 1);
      const fade = ctx.createRadialGradient(64, 64, 0, 64, 64, 64);
      for (const [at, a] of [[0, 1], [0.35, 0.72], [0.7, 0.24], [1, 0]] as const) fade.addColorStop(at, alpha(color, a));
      ctx.fillStyle = fade;
      ctx.fillRect(0, 0, 128, 128);
      return cv;
    });
    return this.colors;
  }

  /** Tiles on the field, bottom first; the selected one is on top. */
  private tileOrder(): number[] {
    const on = range(TILES).filter(i => this.source(i) !== 0);
    return this.tile === null ? on : [...on.filter(i => i !== this.tile), this.tile];
  }

  private drawLayer(pal: Colors): HTMLCanvasElement {
    const W = this.cv.width, H = this.cv.height, order = this.tileOrder();
    const key = `${W}:${this.cv.dpr}:${this.tile}:`
      + order.map(i => [i, this.source(i), this.tileValue(i, 'x'), this.tileValue(i, 'y')].join()).join(';');
    if (this.layer && key === this.layerKey) return this.layer;
    this.layerKey = key;
    const { cv, ctx } = makeLayer(W, H, this.cv.dpr);
    this.layer = cv;
    ctx.fillStyle = pal.card2;
    ctx.fillRect(0, 0, W, H);
    ctx.fillStyle = pal.dot;
    for (let x = 14; x < W; x += 14) for (let y = 14; y < H; y += 14) ctx.fillRect(x, y, 1, 1);
    const w = TILE_W * W, h = TILE_H * H;
    for (const i of order) {
      const s = this.source(i), selected = i === this.tile;
      const x = this.tileValue(i, 'x') * W - w / 2, y = this.tileValue(i, 'y') * H - h / 2;
      ctx.beginPath();
      ctx.roundRect(x, y, w, h, 9);
      ctx.globalAlpha = 0.9;
      ctx.fillStyle = pal.card;
      ctx.fill();
      ctx.globalAlpha = 1;
      if (s === LIVE && !selected) ctx.setLineDash([4, 4]);
      ctx.strokeStyle = selected ? pal.ink : s === LIVE ? pal.mute : pal.hair;
      ctx.lineWidth = selected ? 1.5 : 1;
      ctx.stroke();
      ctx.setLineDash([]);

      const peaks = this.recordings[s - 2]?.peaks, mid = y + h * 0.56;
      if (peaks) {
        // The drawing fades where the sound does, towards the left and right edges.
        const fade = ctx.createLinearGradient(x, 0, x + w, 0);
        for (const [at, a] of [[0, 0.12], [0.08, 1], [0.92, 1], [1, 0.12]] as const) fade.addColorStop(at, alpha(pal.graph, a));
        const step = (w - 10) / peaks.length, bar = Math.max(0.6, step * 0.62);
        ctx.fillStyle = fade;
        ctx.globalAlpha = 0.62;
        ctx.beginPath();
        peaks.forEach((v, k) => {
          const a = Math.max(0.5, v * h * 0.34);
          ctx.rect(x + 5 + k * step + (step - bar) / 2, mid - a, bar, a * 2);
        });
        ctx.fill();
        ctx.globalAlpha = 1;
      } else if (s !== LIVE) {
        ctx.fillStyle = pal.hair;
        ctx.fillRect(x + 8, mid, w - 16, 1);
      }
      ctx.font = `500 10.5px ${pal.sans}`;
      ctx.textBaseline = 'middle';
      const name = fit(ctx, this.sourceName(s), w - 18);
      this.tagW[i] = ctx.measureText(name).width;
      ctx.fillStyle = selected ? pal.ink : pal.graph;
      ctx.fillText(name, x + 9, y + 12);
    }
    return cv;
  }

  /** What the live tile holds. It has no waveform: the engine reports only the record head. */
  private drawLive(ctx: CanvasRenderingContext2D, pal: Colors): void {
    const W = this.cv.width, H = this.cv.height, w = TILE_W * W, h = TILE_H * H;
    const { recording, holds, head } = this.live;
    ctx.font = `400 10.5px ${pal.sans}`;
    ctx.textBaseline = 'middle';
    for (const i of this.tileOrder()) {
      if (this.source(i) !== LIVE) continue;
      const x = this.tileValue(i, 'x') * W - w / 2, y = this.tileValue(i, 'y') * H - h / 2, mid = y + h * 0.56;
      ctx.fillStyle = recording ? pal.rust : pal.mute;
      if (!recording && !holds) {
        ctx.textAlign = 'center';
        ctx.fillText('patch a signal in', x + w / 2, mid);
        continue;
      }
      ctx.textAlign = 'right';
      ctx.fillText(recording ? 'recording' : 'holds a sound', x + w - 9, y + 12);
      ctx.fillRect(x + 5 + head * (w - 10) - 0.75, y + 22, 1.5, h - 30);
      ctx.fillStyle = pal.hair;
      ctx.fillRect(x + 5, mid, w - 10, 1);
    }
    ctx.textAlign = 'left';
  }

  private draw(): void {
    const p = this.cv;
    if (!p.width) { p.resize(); return; } // resize() draws through onResize once there is a size
    const pal = this.readColors();
    if (!pal) return;
    const { ctx } = p, W = p.width, H = p.height, now = performance.now(), still = motionOff();
    ctx.globalAlpha = 1;
    ctx.drawImage(this.drawLayer(pal), 0, 0, W, H);
    this.drawLive(ctx, pal);

    const clouds = range(CLOUDS).map(i => {
      const x = this.cloudValue(i, 'x'), y = this.cloudValue(i, 'y'), reach = this.cloudValue(i, 'reach');
      const eff = (k: string, fallback: number) => this.effective?.[cloudId(i, k)] ?? fallback;
      const at = this.now[i] ?? { x: eff('x', x), y: eff('y', y) };
      return {
        i, x: x * W, y: y * H, r: reach * W, level: this.cloudValue(i, 'level'),
        lx: at.x * W, ly: at.y * H, lr: eff('reach', reach) * W,
      };
    });
    // Bodies first, then grains, then rings and handles, so every handle stays readable.
    for (const k of clouds) {
      if (k.level <= 0) continue;
      ctx.globalAlpha = 0.04 + 0.07 * k.level;
      ctx.fillStyle = pal.cloud[k.i]!;
      circle(ctx, k.lx, k.ly, k.lr);
      ctx.fill();
      ctx.globalAlpha = 0.22 + 0.24 * k.level;
      const s = k.lr * 1.18 + 4;
      ctx.drawImage(this.sprites[k.i]!, k.lx - s, k.ly - s, s * 2, s * 2);
    }
    this.grains.forEach((list, i) => {
      let keep = 0;
      for (const g of list) {
        const u = (now - g.at) / g.life;
        if (u >= 1) continue;
        list[keep++] = g;
        // Quick bloom, slow fade.
        const a = u < 0.2 ? u / 0.2 : 0.5 + 0.5 * Math.cos(Math.PI * (u - 0.2) / 0.8);
        const s = still ? 11 : 6 + 13 * Math.sqrt(u), x = g.x * W, y = g.y * H;
        ctx.globalAlpha = 0.8 * a;
        ctx.drawImage(this.sprites[i]!, x - s, y - s, s * 2, s * 2);
        ctx.globalAlpha = 0.95 * a;
        ctx.fillStyle = pal.card;
        circle(ctx, x, y, 1.6);
        ctx.fill();
      }
      list.length = keep;
    });
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.font = `600 11px ${pal.sans}`;
    for (const k of clouds) {
      const color = pal.cloud[k.i]!, on = k.level > 0;
      const chosen = this.tile === null && k.i === this.cloud;
      ctx.strokeStyle = color;
      ctx.lineWidth = 1;
      if (on && Math.hypot(k.lx - k.x, k.ly - k.y) > 2.5) {
        // Where drift or modulation holds it now, tied to where it was put.
        ctx.globalAlpha = 0.45;
        ctx.beginPath(); ctx.moveTo(k.x, k.y); ctx.lineTo(k.lx, k.ly); ctx.stroke();
        ctx.globalAlpha = 0.7;
        ctx.fillStyle = color;
        circle(ctx, k.lx, k.ly, 2.5);
        ctx.fill();
      }
      ctx.globalAlpha = chosen ? 0.95 : k.i === this.hover ? 0.8 : on ? 0.5 : 0.35;
      ctx.lineWidth = chosen ? 1.5 : 1;
      if (!on) ctx.setLineDash([3, 4]);
      circle(ctx, k.x, k.y, k.r);
      ctx.stroke();
      ctx.setLineDash([]);
      ctx.globalAlpha = 1;
      ctx.lineWidth = 1.5;
      if (chosen) {
        const g = gripDistance(k.r) * DIAGONAL;
        ctx.fillStyle = pal.card;
        circle(ctx, k.x + g, k.y + g, 4.5);
        ctx.fill(); ctx.stroke();
      }
      circle(ctx, k.x, k.y, HANDLE);
      ctx.fillStyle = on ? color : pal.card;
      ctx.fill();
      ctx.strokeStyle = on ? pal.card : color;
      ctx.stroke();
      if (chosen) {
        ctx.strokeStyle = pal.ink;
        circle(ctx, k.x, k.y, HANDLE + 2.5);
        ctx.stroke();
      }
      ctx.fillStyle = on ? pal.card : color;
      ctx.fillText(String(k.i + 1), k.x, k.y + 0.5);
    }
    ctx.textAlign = 'left';
  }

  destroy(): void { this.offTicker(); this.cv.destroy(); }
}

const cloudId = (i: number, key: string) => `c${i + 1}_${key}`;
const tileId = (i: number, key: string) => `t${i + 1}_${key}`;
const range = (n: number) => Array.from({ length: n }, (_, i) => i);

function place(node: HTMLElement, x: number, y: number): void {
  const left = `${x * 100}%`, top = `${y * 100}%`;
  if (node.style.left !== left) node.style.left = left;
  if (node.style.top !== top) node.style.top = top;
}

function label(node: HTMLElement, text: string): void {
  if (node.getAttribute('aria-label') !== text) node.setAttribute('aria-label', text);
}

function circle(ctx: CanvasRenderingContext2D, x: number, y: number, r: number): void {
  ctx.beginPath();
  ctx.arc(x, y, Math.max(0, r), 0, Math.PI * 2);
}

/** A theme colour (`#rgb` or `#rrggbb`) with an alpha. Any other form is used as it is. */
function alpha(color: string, a: number): string {
  const m = /^#([0-9a-f]{3}|[0-9a-f]{6})$/i.exec(color);
  if (!m) return a > 0 ? color : 'transparent';
  const h = m[1]!.length === 3 ? [...m[1]!].map(d => d + d).join('') : m[1]!;
  return `rgba(${[0, 2, 4].map(i => parseInt(h.slice(i, i + 2), 16)).join(',')},${a})`;
}

function fit(ctx: CanvasRenderingContext2D, text: string, width: number): string {
  if (ctx.measureText(text).width <= width) return text;
  let t = text;
  while (t.length > 1 && ctx.measureText(t + '…').width > width) t = t.slice(0, -1);
  return t.trimEnd() + '…';
}
