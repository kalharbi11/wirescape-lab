// SPDX-License-Identifier: GPL-3.0-only
import type { Telemetry } from '../engine/EngineClient';

export type Binding = (t: Telemetry) => void;

/** With no new telemetry, bindings still run this often, for what changes without it (theme, scroll). */
const IDLE_MS = 100;

/**
 * The one animation loop.
 *
 * Every signal-driven visual registers a binding here; nothing else in the
 * app may own a timer or a CSS keyframe loop for motion that represents a
 * value. Bindings are keyed by module id so off-screen modules can be
 * skipped entirely (Pi rule 5).
 *
 * Telemetry arrives at 30 Hz and the screen draws at 60 or more, so a binding
 * runs only when there is something new. One whose picture also moves with
 * time (a spring, fading grains) asks for every frame.
 */
export class Ticker {
  private bindings = new Map<number, Set<Binding>>();
  /** Bindings that always run — the status bar, the FPS counter. */
  private global = new Set<Binding>();
  /** The ones that run every frame, telemetry or not. */
  private everyFrame = new WeakSet<Binding>();
  private fresh = false;
  private lastData = 0;
  private visible = new Set<number>();
  private latest: Telemetry | null = null;
  private raf = 0;
  private running = false;

  /** Draw at most this many times a second. 0 = every frame. */
  throttleHz = 0;
  private lastDraw = 0;

  /** Rolling frame rate, for the dev panel. */
  fps = 0;
  private frames = 0;
  private fpsSince = 0;
  private frameMs = 0;
  /** Mean time spent inside the loop applying telemetry, in ms. */
  get applyMs(): number { return Math.round(this.frameMs * 100) / 100; }

  bind(moduleId: number, fn: Binding, everyFrame = false): () => void {
    if (everyFrame) this.everyFrame.add(fn);
    this.fresh = true;
    let set = this.bindings.get(moduleId);
    if (!set) { set = new Set(); this.bindings.set(moduleId, set); }
    set.add(fn);
    return () => { set!.delete(fn); if (!set!.size) this.bindings.delete(moduleId); };
  }

  bindGlobal(fn: Binding, everyFrame = false): () => void {
    if (everyFrame) this.everyFrame.add(fn);
    this.fresh = true;
    this.global.add(fn);
    return () => this.global.delete(fn);
  }

  dropModule(moduleId: number, preserveTelemetry = false): void {
    this.bindings.delete(moduleId);
    this.visible.delete(moduleId);
    this.fresh = true;
    // IDs can be reused after loading a patch or undoing. Never seed a new
    // card with an effective value retained from the previous module.
    if (this.latest && !preserveTelemetry) {
      const prev = this.latest;
      const t = this.latest = {
        ...prev, effective: { ...prev.effective }, effective_pitch: { ...prev.effective_pitch }, phase: { ...prev.phase },
        envelope: { ...prev.envelope }, meters: { ...prev.meters },
        scope: { ...prev.scope }, eventActivity: { ...prev.eventActivity },
        outputs: prev.outputs ? { ...prev.outputs } : undefined,
      };
      delete t.effective[moduleId];
      if (t.effective_pitch) delete t.effective_pitch[moduleId];
      delete t.phase[moduleId];
      delete t.envelope[moduleId];
      delete t.meters[moduleId];
      delete t.scope[moduleId];
      for (const key of Object.keys(t.eventActivity)) {
        if (key.startsWith(`${moduleId}:`)) delete t.eventActivity[key];
      }
      if (t.outputs) for (const key of Object.keys(t.outputs)) {
        if (key.startsWith(`${moduleId}:`)) delete t.outputs[key];
      }
    }
  }

  setVisible(ids: Iterable<number>): void {
    const next = new Set(ids);
    // A card coming into view must not wait for the next telemetry.
    if ([...next].some(id => !this.visible.has(id))) this.fresh = true;
    this.visible = next;
  }

  push(t: Telemetry): void {
    this.fresh = true;
    // Complete snapshots: an absent key is unavailable, never a retained value.
    this.latest = {
      ...t, effective: t.effective ?? {}, effective_pitch: t.effective_pitch ?? {}, phase: t.phase ?? {},
      envelope: t.envelope ?? {}, eventActivity: t.eventActivity ?? {},
    };
  }

  /** A graph replacement starts a new telemetry epoch, even if IDs repeat. */
  resetTelemetry(): void { this.latest = null; }

  /** The most recent telemetry frame, for readers outside a binding (info boxes). */
  get last(): Telemetry | null { return this.latest; }

  start(): void {
    if (this.running) return;
    this.running = true;
    this.fpsSince = performance.now();
    const loop = (now: number) => {
      if (!this.running) return;
      this.raf = requestAnimationFrame(loop);

      this.frames++;
      if (now - this.fpsSince >= 500) {
        this.fps = Math.round((this.frames * 1000) / (now - this.fpsSince));
        this.frames = 0; this.fpsSince = now;
      }

      const t = this.latest;
      if (!t) return;
      if (this.throttleHz > 0 && now - this.lastDraw < 1000 / this.throttleHz) return;
      this.lastDraw = now;

      const data = this.fresh || now - this.lastData >= IDLE_MS;
      if (data) { this.fresh = false; this.lastData = now; }
      const started = performance.now();
      for (const fn of this.global) if (data || this.everyFrame.has(fn)) fn(t);
      for (const id of this.visible) {
        const set = this.bindings.get(id);
        if (!set) continue;
        for (const fn of set) if (data || this.everyFrame.has(fn)) fn(t);
      }
      const spent = performance.now() - started;
      this.frameMs = this.frameMs * 0.9 + spent * 0.1;
    };
    this.raf = requestAnimationFrame(loop);
  }

  stop(): void { this.running = false; cancelAnimationFrame(this.raf); }
}
