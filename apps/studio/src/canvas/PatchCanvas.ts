// SPDX-License-Identifier: GPL-3.0-only
import { ADD_AMOUNT, moduleName, paramName, type MappingView } from '../app/mappings';
import { controlsOf, isMappable, mappableParams } from './MapLabels';
import type { Connection, Endpoint } from '../patch/types';
import { connKey } from '../patch/types';
import type { PatchDoc, PatchEvent } from '../patch/PatchDoc';
import type { ModuleRegistry } from '../modules/registry';
import { findParam, findPort, inputs, outputs } from '../modules/registry';
import type { PanelOverrides } from '../panels/layouts';
import type { PanelHost } from '../panels/PanelBuilder';
import type { Ticker } from '../runtime/Ticker';
import type { PortDirection } from '../modules/types';
import { Viewport, clampZoom, boxesOverlap, type Box } from './Viewport';
import { CanvasPane } from '../panels/widgets/canvasBase';
import { CableLayer, type Point, type Resolved } from './CableLayer';
import { ModuleCard } from './ModuleCard';
import { el, motionOff, type TouchSurface } from '../app/dom';
import { onMenu, usingTouch, type MenuAt } from '../app/touch';
import type { OscStatus } from '../engine/EngineClient';

export type Selection =
  | { kind: 'none' }
  | { kind: 'modules'; ids: number[] }
  | { kind: 'cable'; c: Connection };

export interface CanvasServices extends PanelHost {
  registry: ModuleRegistry;
  overrides: PanelOverrides;
  doc: PatchDoc;
  canEdit(): boolean;
  ticker: Ticker;
  toast(message: string, tone?: 'info' | 'error'): void;
  /** Offer a filtered quick-add when a cable is dropped on empty canvas. */
  quickAdd(world: Point, need: { direction: PortDirection; kind: string } | null,
           then?: (moduleId: number) => void): void;
  /** Hold engine edits until the returned release runs, so the edits made in between leave
   * together and share one engine rebuild (a stereo pair, a replaced or moved cable). */
  holdEdits?(): () => void;
  /** Called when a stereo chip is shown; the function it returns makes the next history step
   * join the cable's own step, so one stereo connection stays one Undo. */
  stereoStep?(): () => void;
  onSelectionChange(s: Selection): void;
  /** A finger held on a module: show the selection's action bar (touch has no keyboard shortcuts). */
  moduleHold?(): void;
  /** What a finger held on blank canvas offers (touch has no keyboard shortcuts). */
  blankMenu?(world: Point): [string, () => void][];
  rename(moduleId: number): void;
  onEditOsc(moduleId: number): void;
  onOscKind(moduleId: number, row: number, kind: 'cv' | 'gate' | 'trigger'): Promise<boolean>;
  oscStatus(): OscStatus | undefined;
  /** Send a connect to the engine; throws EngineRefusal if it is refused. */
  /** Return true when the host owns this mapping transaction. */
  connectMapping?(c: Connection): boolean;
  disconnectMapping?(c: Connection): boolean;
  isMapping?(c: Connection): boolean;
  reconnectMapping?(old: Connection, next: Connection): void;
  engineConnect(c: Connection): void;
  engineDisconnect(c: Connection): void;
  /** MIDI Learn (#287). Absent or `available() === false` when the engine cannot observe CCs. */
  midiLearn?: {
    available(): boolean;
    begin(moduleId: number, paramId: string): void;
    mapped(moduleId: number, paramId: string): boolean;
    forget(moduleId: number, paramId: string): void;
  };
}

type Pending = {
  /** The fixed end of the cable being dragged. */
  origin: { module: number; port: string; direction: PortDirection; kind: string; hint: string };
  cursor: Point;
  /** Set when the drag started by pulling an existing cable off an input. */
  detached?: Connection;
  detachedMapping?: boolean;
  /** The pressed input already has this cable. Nothing is detached until the drop says what the
   * gesture was: onto an output = a new cable into this input (replacing it), onto another input or
   * a knob = move this cable's end, onto empty canvas = pull it off, released in place = a click. */
  grabbable?: Connection;
  /** Where the pointer went down, to tell a click from a drag. */
  down?: { x: number; y: number };
  moved?: boolean;
  /** Click-click patching: the first click armed this port; the next click on a port or module completes it. */
  armed?: boolean;
};

/** Pointer travel (px) below which a press on a port counts as a click. */
const CLICK_SLOP = 5;
/** Parts of a card that own their touches: a finger held there is theirs, not a request for the action bar. */
const HOLD_SKIP = '.port,.knob,.seg,.toggle,.control-readout,.readout-input,.step-gate,.step-pitch,.control-number,.control-fader,.input-select,.ib,.ibox,.filter-pane,.groove-pane,.drm-pane';

export class PatchCanvas {
  readonly root: HTMLElement;
  readonly viewport: Viewport;
  readonly cables: CableLayer;
  private world: HTMLElement;
  private cardLayer: HTMLElement;
  private cards = new Map<number, ModuleCard>();
  private selection: Selection = { kind: 'none' };
  private pending: Pending | null = null;
  private gesture: 'none' | 'pan' | 'drag' | 'patch' | 'box' | 'pinch' = 'none';
  private modAnchors = new Map<string, Point>();
  private marquee: HTMLElement;
  private emptyState: HTMLElement;
  private zCounter = 10;
  /** Touch double tap on blank paper (iOS sends no dblclick where touch-action is off). */
  private lastTap: { at: number; x: number; y: number } | null = null;
  /** Set by the second tap, used by the click that follows it. */
  private tapSearch: Point | null = null;
  private tapSearchAt = -1e9;
  private cableTools!: HTMLElement;
  private cableAmount!: HTMLElement;
  /** Touch "select more": a tap on a card adds it to the selection or takes it out. */
  additive = false;
  private visibleCards: number[] = [];
  /** The cable now being dropped was carried by a finger. */
  private touchDrop = false;

  constructor(private readonly s: CanvasServices) {
    this.root = el('div', 'viewport');
    this.root.dataset.testid = 'viewport';
    this.root.setAttribute('aria-label', 'Patch canvas');

    this.world = el('div', 'world');
    this.cardLayer = el('div', 'card-layer');
    this.cables = new CableLayer(
      c => this.resolveCable(c),
      c => this.select(c ? { kind: 'cable', c } : { kind: 'none' }),
      (c, e) => (e.pointerType === 'mouse' ? this.beginGrabEnd(c, e) : this.deferGrab(c, e)),
      c => this.describeConnection(c),
    );
    this.cableTools = this.buildCableTools();
    // The same selected-cable deletion works from a context menu as from Delete.
    onMenu(this.cables.root, e => {
      const hit = e.target.closest('.cable-hit');
      const key = hit?.parentElement?.getAttribute('data-key');
      const cable = this.s.doc.connections.find(c => connKey(c) === key);
      if (!cable) return;
      e.preventDefault(); e.stopPropagation();
      this.select({ kind: 'cable', c: cable });
      this.showMenu(e, [...(cable.kind === 'modulation' && this.s.doc.mappingView(cable) === 'cable'
        ? [['Show as a label', () => { if (this.s.canEdit()) this.s.doc.setMappingView(cable, 'label'); }] as [string, () => void]] : []),
      ['Remove cable', () => {
        if (!this.s.canEdit()) return;
        if (this.s.disconnectMapping?.(cable)) return;
        this.s.doc.disconnect(cable);
        try { this.s.engineDisconnect(cable); } catch { /* optimistic rollback is tracked by the host */ }
        this.select({ kind: 'none' });
        this.s.toast('Cable removed.');
      }]]);
    }, { when: t => !!t.closest('.cable-hit') });
    onMenu(this.root, e => {
      const items = this.s.blankMenu?.(this.viewport.toWorld(e.clientX, e.clientY)) ?? [];
      if (items.length) this.showMenu(e, items);
    }, { touchOnly: true,
      when: t => !t.closest('.module,.cable-hit,.navigator,.cable-tools,.stereo-chip,button,.ctx-menu') });
    this.world.append(this.cables.root, this.cardLayer, this.cableTools);

    this.marquee = el('div', 'marquee');
    this.marquee.style.display = 'none';
    this.emptyState = this.buildEmptyState();

    this.root.append(this.world, this.marquee, this.emptyState);
    this.viewport = new Viewport(this.root, this.world);

    this.attachViewportGestures();
    this.s.doc.on(e => this.onDocEvent(e));
    this.viewport.on(v => {
      CanvasPane.setZoom(v.s); this.updateVisibility(); this.syncZoomLabel();
      if (this.selection.kind === 'cable') this.placeCableTools();
    });
    this.rebuild();
  }

  // ---- building ---------------------------------------------------------

  rebuild(): void {
    for (const c of this.cards.values()) { this.s.ticker.dropModule(c.root.dataset.id ? Number(c.root.dataset.id) : -1, true); c.destroy(); }
    this.cards.clear();
    this.cables.clear();
    this.modAnchors.clear();
    for (const id of this.s.doc.modules.keys()) this.addCard(id, false);
    // One layout pass for all cards (Pi rule 8), then route.
    for (const c of this.cards.values()) c.measure();
    this.syncCables();
    this.refreshEmptyState();
    this.updateVisibility();
  }

  /** "Show mapping cables": mappings drawn as labels get their cables back (dashed), and hidden mapping nodes their cards. */
  private showMappings = false;
  /** The hidden cable drawn while its label is under the pointer. */
  private peeked: string | null = null;
  peekCable(c: Connection | null): void {
    const key = c ? connKey(c) : null;
    if (key === this.peeked) return;
    this.peeked = key;
    this.syncCables();
  }
  setShowMappings(on: boolean): void { if (this.showMappings !== on) { this.showMappings = on; this.rebuild(); } }
  isShowingMappings(): boolean { return this.showMappings; }

  private addCard(id: number, single = true): void {
    const m = this.s.doc.modules.get(id);
    if (!m) return;
    if (!this.showMappings && this.s.doc.mappingNodes().includes(id)) return;
    const d = this.s.registry.get(m.module) ?? null;
    const card = new ModuleCard({
      host: this.s,
      moduleId: id,
      descriptor: d,
      override: d ? this.s.overrides.get(d.id) : undefined,
      savedType: m.module,
      onHeaderPointerDown: e => this.beginDrag(e, id),
      onRenameRequest: () => this.s.rename(id),
      onEditOsc: () => this.s.onEditOsc(id),
      onOscKind: (row, kind) => this.s.onOscKind(id, row, kind),
      oscStatus: () => this.s.oscStatus(),
      wirePort: p => {
        p.addEventListener('pointerdown', e => this.beginPatch(e as PointerEvent, p));
        p.addEventListener('contextmenu', e => e.preventDefault());
        onMenu(p, at => this.portMenu(at, p),
          { when: () => p.dataset.direction === 'output' && p.dataset.kind === 'signal' });
      },
      onPortsChanged: () => { this.clearModAnchors(id); this.syncCables(); },
      cablesDrawn: () => this.showMappings,
    });
    const [x, y] = this.s.doc.position(id);
    card.root.style.left = `${x}px`;
    card.root.style.top = `${y}px`;
    card.root.style.zIndex = String(++this.zCounter);
    card.root.addEventListener('pointerdown', e => {
      if ((e.target as HTMLElement).closest(HOLD_SKIP + ',.module-header'))
        return;
      if (this.additive && e.pointerType !== 'mouse') this.toggleOnTap(e, id);
      else this.selectModule(id, e.shiftKey);
    });
    // The action bar stays away on a plain tap; a finger held still on the module (not on a control)
    // asks for it. A drag, a pinch or a second finger cancels the hold.
    onMenu(card.root, () => {
      if (!(this.selection.kind === 'modules' && this.selection.ids.includes(id))) this.selectModule(id, false);
      this.s.moduleHold?.();
    }, { touchOnly: true, when: t => !t.closest(HOLD_SKIP) });
    // Every control of a modulatable parameter is a cable target and a mapping target: knobs, sliders, fields, segments.
    for (const k of controlsOf(card.root)) {
      const ok = isMappable(d ?? undefined, k.dataset.param!);
      k.dataset.modulatable = String(ok);
      if (!ok) continue;
      if (k.classList.contains('knob-unit')) k.addEventListener('pointerup', () => { if (this.pending) this.dropOnKnob(id, k.dataset.param!); });
      onMenu(k, at => this.knobMenu(at, id, k.dataset.param!));
    }
    this.cardLayer.append(card.root);
    this.cards.set(id, card);
    if (single) {
      card.measure();
      // Add: drops in (DESIGN §8, 240 ms, --bounce, from -10 px / 0.96).
      if (!motionOff()) {
        // Bounce only the drop; scale eases without overshoot so a full-width phone card never
        // renders wider than its box (scale > 1) while the animation settles.
        card.root.animate([{ opacity: 0, transform: 'translateY(-10px)' }, { opacity: 1, transform: 'none' }],
          { duration: 240, easing: BOUNCE });
        card.root.animate([{ scale: '.96' }, { scale: '1' }], { duration: 240, easing: 'ease-out' });
      }
    }
    this.applyPolyBadge(id);
  }

  /** Channel pickers re-read the patch routes and the opened device channel count. */
  refreshRoutes(): void {
    for (const card of this.cards.values()) card.refreshRoutes();
  }

  updateOscStatus(status?: OscStatus): void {
    for (const card of this.cards.values()) card.setOscStatus(status);
  }

  private applyPolyBadge(id: number): void {
    const card = this.cards.get(id);
    const m = this.s.doc.modules.get(id);
    if (!card || !m) return;
    const d = this.s.registry.get(m.module);
    if (!d) return;
    const voiceParam = d.parameters.find(p => p.id === 'voices' || p.id === 'voice_count');
    const polyPorts = d.ports.some(p => p.poly === 'poly');
    const n = voiceParam ? (m.parameters?.[voiceParam.id] ?? voiceParam.default) : null;
    card.setPolyVoices(voiceParam ? Math.round(n!) : (polyPorts ? null : null));
  }

  private buildEmptyState(): HTMLElement {
    const e = el('div', 'empty-state');
    e.dataset.testid = 'empty-state';
    e.append(
      el('div', 'empty-title', 'Nothing patched yet.'),
      el('div', 'empty-sub', 'Add a module from the library, double-click the canvas to search, or open a starter patch.'),
    );
    return e;
  }

  private refreshEmptyState(): void {
    this.emptyState.style.display = this.s.doc.modules.size ? 'none' : '';
  }

  // ---- document events --------------------------------------------------

  private onDocEvent(e: PatchEvent): void {
    this.applyDocEvent(e);
    // Macros and mapping labels write names from all over the patch: targets, sources, and the Macros page number.
    if (!['module-added', 'module-removed', 'connection-added', 'connection-removed', 'label', 'config', 'mod-amount', 'mapping-view'].includes(e.t)) return;
    let changed = false;
    for (const [id, card] of this.cards) {
      if (card.root.dataset.type === 'essentials.macro') card.refreshMacro();
      else if (!card.refreshMapLabels()) continue;
      card.measure(); this.clearModAnchors(id); changed = true;
    }
    if (changed) this.syncCables();
  }

  private applyDocEvent(e: PatchEvent): void {
    switch (e.t) {
      case 'reset': this.rebuild(); break;
      case 'module-added':
        this.addCard(e.id); this.syncCables(); this.refreshEmptyState(); this.updateVisibility(); break;
      case 'module-removed': {
        const c = this.cards.get(e.id);
        if (c) {
          this.cards.delete(e.id);
          // Remove: a quick fade (DESIGN §8, 120 ms).
          if (motionOff()) c.destroy();
          else {
            c.root.style.pointerEvents = 'none';
            c.root.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 120, easing: 'ease-out', fill: 'forwards' })
              .onfinish = () => c.destroy();
          }
        }
        this.s.ticker.dropModule(e.id);
        this.clearModAnchors(e.id);
        this.syncCables(); this.refreshEmptyState(); break;
      }
      case 'connection-added': case 'connection-removed':
        // A parameter node appears with its first modulation and goes with its last;
        // a collapsed rail reveals a port that gets connected.
        for (const mid of new Set([e.c.from.module, e.c.to.module])) {
          const card = this.cards.get(mid);
          if (card?.syncPorts(false)) { card.measure(); this.clearModAnchors(mid); }
        }
        this.syncCables();
        this.refreshKnobsFor(e.c);
        break;
      case 'mod-amount': this.refreshKnobsFor(e.c); this.syncCables(); this.placeCableTools(); break;
      case 'mapping-view': {
        const card = this.cards.get(e.c.to.module);
        if (card?.syncPorts(false)) { card.measure(); this.clearModAnchors(e.c.to.module); }
        if (this.selection.kind === 'cable' && !this.cableDrawn(this.selection.c)) this.select({ kind: 'none' });
        this.syncCables();
        break;
      }
      case 'config': {
        const card = this.cards.get(e.id);
        card?.refreshCcLabels();
        card?.refreshOscRows();
        break;
      }
      case 'param': {
        this.cards.get(e.id)?.panel?.refreshParam(e.paramId);
        this.cards.get(e.id)?.refreshMissing();
        this.applyPolyBadge(e.id);
        break;
      }
      case 'position': {
        const card = this.cards.get(e.id);
        if (card) {
          const [x, y] = this.s.doc.position(e.id);
          card.root.style.left = `${x}px`;
          card.root.style.top = `${y}px`;
        }
        this.clearModAnchors(e.id);
        this.syncCables();
        break;
      }
      case 'label': this.cards.get(e.id)?.refreshHeader(); break;
      case 'routes': this.cards.get(e.id)?.refreshRoutes(); break;
      case 'ui': {
        // A document edit of `ui.portsShown` (Multi Out's rail) reveals or hides ports.
        const card = this.cards.get(e.id);
        if (card?.syncPorts(false)) { card.measure(); this.clearModAnchors(e.id); this.syncCables(); }
        break;
      }
      case 'view': break;
    }
  }

  private refreshKnobsFor(c: Connection): void {
    if (c.kind !== 'modulation') return;
    this.cards.get(c.to.module)?.panel?.refreshParam(c.to.port);
  }

  private clearModAnchors(moduleId: number): void {
    for (const k of [...this.modAnchors.keys()]) {
      if (k.startsWith(`${moduleId}:`)) this.modAnchors.delete(k);
    }
  }

  syncCables(): void {
    this.cables.sync(this.s.doc.connections, this.s.doc.feedbackKeys());
    if (this.selection.kind === 'cable') {
      this.cables.select(this.selection.c, this.s.doc.connections, this.s.doc.feedbackKeys());
    }
  }

  // ---- cable geometry ---------------------------------------------------

  private cardBox(id: number): Box | null {
    const card = this.cards.get(id);
    if (!card) return null;
    const [x, y] = this.s.doc.position(id);
    return { x, y, w: card.width, h: card.height };
  }

  private endpointPoint(e: Endpoint, dir: PortDirection, kind: Connection['kind']): Point | null {
    const card = this.cards.get(e.module);
    if (!card) return null;
    const [cx, cy] = this.s.doc.position(e.module);
    if (kind === 'modulation' && dir === 'input') {
      const node = card.paramAnchor(e.port);
      if (node) return { x: cx + node.x, y: cy + node.y };
      const local = this.modAnchor(e.module, e.port);
      return local ? { x: cx + local.x, y: cy + local.y } : null;
    }
    const a = card.anchor(dir, e.port);
    return a ? { x: cx + a.x, y: cy + a.y } : null;
  }

  /** Knob centre in card-local units. Measured once, then cached. */
  private modAnchor(moduleId: number, paramId: string): Point | null {
    const k = `${moduleId}:${paramId}`;
    const hit = this.modAnchors.get(k);
    if (hit) return hit;
    const card = this.cards.get(moduleId);
    if (!card) return null;
    const knob = card.root.querySelector<HTMLElement>(`.knob-unit[data-param="${CSS.escape(paramId)}"] .dial-wrap`);
    if (!knob) return null;
    const kr = knob.getBoundingClientRect();
    const cr = card.root.getBoundingClientRect();
    const s = this.viewport.view.s || 1;
    if (!kr.width) return null;
    const p = { x: (kr.left - cr.left) / s, y: (kr.top + kr.height / 2 - cr.top) / s };
    this.modAnchors.set(k, p);
    return p;
  }

  /** A mapping drawn as a label has no cable, unless the switch is on or its label is under the pointer. */
  private cableDrawn(c: Connection): boolean {
    return this.showMappings || this.s.doc.mappingView(c) === 'cable' || this.peeked === connKey(c);
  }

  private resolveCable(c: Connection): Resolved | null {
    if (!this.cableDrawn(c)) return null;
    const from = this.endpointPoint(c.from, 'output', c.kind);
    const to = this.endpointPoint(c.to, 'input', c.kind);
    if (!from || !to) return null;
    const srcMod = this.s.doc.modules.get(c.from.module);
    const d = srcMod && this.s.registry.get(srcMod.module);
    const port = d && findPort(d, 'output', c.from.port);
    return {
      from, to,
      style: { color: this.s.cableColor(c), kind: c.kind, feedback: false, stereo: !!port?.stereo_pair,
        mapping: this.s.doc.mappingView(c) === 'label' },
    };
  }

  private describeConnection(c: Connection): string {
    const portName = (id: number, port: string) => {
      const m = this.s.doc.modules.get(id);
      const d = m && this.s.registry.get(m.module);
      return (d && findPort(d, 'input', port)?.name) ?? port;
    };
    const amt = c.kind === 'modulation' ? `  (${(c.amount ?? 0) >= 0 ? '+' : ''}${(c.amount ?? 0).toFixed(2)})` : '';
    const into = c.kind === 'modulation' ? paramName(this.s.doc.view(), this.s.registry, c.to) : portName(c.to.module, c.to.port);
    return `${this.s.describeSource(c)}  →  ${moduleName(this.s.doc.view(), this.s.registry, c.to.module)} ${into}${amt}`;
  }

  // ---- selection --------------------------------------------------------

  select(s: Selection): void {
    this.selection = s;
    for (const [id, card] of this.cards) {
      card.root.classList.toggle('selected', s.kind === 'modules' && s.ids.includes(id));
    }
    this.cables.select(s.kind === 'cable' ? s.c : null, this.s.doc.connections, this.s.doc.feedbackKeys());
    this.placeCableTools();
    this.s.onSelectionChange(s);
  }

  selectModule(id: number, additive: boolean): void {
    const current = this.selection.kind === 'modules' ? this.selection.ids : [];
    if (additive) {
      const next = current.includes(id) ? current.filter(x => x !== id) : [...current, id];
      this.select(next.length ? { kind: 'modules', ids: next } : { kind: 'none' });
    } else {
      this.select({ kind: 'modules', ids: [id] });
    }
    const card = this.cards.get(id);
    if (card) card.root.style.zIndex = String(++this.zCounter);
  }

  selectAll(): void {
    const ids = [...this.s.doc.modules.keys()];
    this.select(ids.length ? { kind: 'modules', ids } : { kind: 'none' });
  }

  get currentSelection(): Selection { return this.selection }

  /** Toggle on a clean tap only: a drag moves the group, and two fingers are a pinch. */
  private toggleOnTap(e: PointerEvent, id: number): void {
    const done = (u: PointerEvent) => {
      if (u.pointerId !== e.pointerId) return;
      window.removeEventListener('pointerup', done, true);
      window.removeEventListener('pointercancel', done, true);
      if (u.type === 'pointerup' && this.gesture !== 'pinch' &&
          Math.hypot(u.clientX - e.clientX, u.clientY - e.clientY) < 8) this.selectModule(id, true);
    };
    window.addEventListener('pointerup', done, true);
    window.addEventListener('pointercancel', done, true);
  }

  // ---- module dragging --------------------------------------------------

  private beginDrag(e: PointerEvent, id: number): void {
    if (e.button !== 0) return;
    e.preventDefault(); e.stopPropagation();
    const card = this.cards.get(id);
    if (!card) return;
    if (!(this.selection.kind === 'modules' && this.selection.ids.includes(id))) {
      this.selectModule(id, e.shiftKey || this.additive);
    } else if (this.additive && e.pointerType !== 'mouse') this.toggleOnTap(e, id);
    card.root.style.zIndex = String(++this.zCounter);
    const ids = this.selection.kind === 'modules' ? this.selection.ids : [id];
    const start = new Map(ids.map(i => [i, this.s.doc.position(i)] as const));
    const sx = e.clientX, sy = e.clientY;
    this.gesture = 'drag';
    this.cables.springy = true;
    try { card.root.setPointerCapture(e.pointerId); } catch { /* the finger is already gone */ }

    // A finger reports faster than the screen draws: place the cards once per frame, with the
    // latest position, not on every report (two fingers on iOS meant hundreds of cable syncs a second).
    let latest: PointerEvent | null = null;
    let frame = 0;
    const place = () => {
      frame = 0;
      const ev = latest;
      latest = null;
      if (!ev || this.gesture === 'pinch') return;
      const dx = (ev.clientX - sx) / this.viewport.view.s;
      const dy = (ev.clientY - sy) / this.viewport.view.s;
      for (const [i, [ox, oy]] of start) this.s.doc.setPosition(i, ox + dx, oy + dy);
    };
    const move = (ev: PointerEvent) => {
      if (ev.pointerId !== e.pointerId || this.gesture === 'pinch') return;
      latest = ev;
      if (!frame) frame = requestAnimationFrame(place);
    };
    const up = () => {
      card.root.removeEventListener('pointermove', move);
      card.root.removeEventListener('pointerup', up);
      card.root.removeEventListener('pointercancel', up);
      if (frame) { cancelAnimationFrame(frame); place(); }
      if (this.gesture !== 'pinch') this.gesture = 'none';
      this.cables.springy = false;
      this.updateVisibility();
    };
    card.root.addEventListener('pointermove', move);
    card.root.addEventListener('pointerup', up);
    card.root.addEventListener('pointercancel', up);
  }

  // ---- cable gestures ---------------------------------------------------

  private beginPatch(e: PointerEvent, portEl: HTMLElement): void {
    if (e.button !== 0) return;
    e.preventDefault(); e.stopPropagation();
    const module = Number(portEl.dataset.module);
    const port = portEl.dataset.port!;
    const direction = portEl.dataset.direction as PortDirection;
    const kind = portEl.dataset.kind!;
    const hint = portEl.dataset.hint!;

    // A parameter node: pull its modulation cable off, or start one from it.
    if (kind === 'param') {
      const mods = this.s.doc.connections.filter(c => c.kind === 'modulation' && c.to.module === module && c.to.port === port && this.cableDrawn(c));
      if (mods.length && !e.altKey) { this.beginGrabEnd(mods.at(-1)!, e); return; }
      this.startDrag(e, { module, port, direction: 'input', kind: 'param', hint: 'cv_bi' });
      return;
    }

    // Pressing an input that has a cable keeps both meanings open until the drop (see Pending.grabbable).
    // A mapping cable is still grabbed at once. Alt always starts a new cable.
    let grabbable: Connection | undefined;
    if (direction === 'input') {
      const existing = this.s.doc.cablesInto(module, port);
      if (existing.length && !e.altKey) {
        if (this.s.isMapping?.(existing.at(-1)!) === true) { this.beginGrabEnd(existing.at(-1)!, e); return; }
        grabbable = existing.at(-1)!;
      }
    } else if (direction === 'output' && e.altKey) {
      // Outputs fan out: Alt explicitly selects the newest outgoing cable,
      // leaving an ordinary output drag free to create a new connection.
      const existing = this.s.doc.connections.filter(c =>
        c.from.module === module && c.from.port === port && c.kind !== 'modulation');
      if (existing.length) {
        this.beginGrabSource(existing.at(-1)!, e);
        return;
      }
    }

    this.startDrag(e, { module, port, direction, kind, hint });
    if (grabbable && this.pending) {
      this.pending.grabbable = grabbable;
      this.highlightTargets(this.pending.origin);
    }
  }

  /** A grabbable press turns into the old pull-the-cable-end gesture: detach it now. */
  private takeGrab(): void {
    const p = this.pending;
    const c = p?.grabbable;
    if (!p || !c) return;
    p.grabbable = undefined;
    const srcMod = this.s.doc.modules.get(c.from.module);
    const d = srcMod && this.s.registry.get(srcMod.module);
    const port = d && findPort(d, 'output', c.from.port);
    if (this.s.doc.has(c)) {
      this.s.doc.disconnect(c);
      try { this.s.engineDisconnect(c); } catch { /* best effort */ }
    }
    p.origin = { module: c.from.module, port: c.from.port, direction: 'output',
      kind: port?.kind ?? 'signal', hint: String(port?.hint ?? 'audio') };
    p.detached = c;
  }

  /** A finger near a cable's end: a tap selects the cable and a hold opens its menu; only a drag
   * takes the end off, so a stray tap cannot unplug it. */
  private deferGrab(c: Connection, e: PointerEvent): void {
    const x = e.clientX, y = e.clientY, id = e.pointerId, button = e.button;
    const stop = () => {
      window.removeEventListener('pointermove', move);
      window.removeEventListener('pointerup', up);
      window.removeEventListener('pointercancel', cancel);
      window.removeEventListener('pointerdown', second, true);
    };
    const move = (ev: PointerEvent) => {
      if (ev.pointerId !== id || Math.hypot(ev.clientX - x, ev.clientY - y) <= 8) return;
      stop();
      if (!this.s.doc.has(c)) return;
      this.root.setPointerCapture?.(id); // the pressed path goes away with the cable
      this.beginGrabEnd(c, { button, pointerId: id, clientX: x, clientY: y, currentTarget: null } as unknown as PointerEvent);
      if (!this.pending) return;
      this.pending.moved = true;
      this.pending.cursor = this.viewport.toWorld(ev.clientX, ev.clientY);
      this.updateGhost(ev);
    };
    const up = (ev: PointerEvent) => { if (ev.pointerId === id) { stop(); this.select({ kind: 'cable', c }); } };
    const cancel = (ev: PointerEvent) => { if (ev.pointerId === id) stop(); };
    const second = (ev: PointerEvent) => { if (ev.pointerId !== id) stop(); };
    window.addEventListener('pointermove', move);
    window.addEventListener('pointerup', up);
    window.addEventListener('pointercancel', cancel);
    window.addEventListener('pointerdown', second, true);
  }

  /** Grab a cable's destination end to move it or pull it off. */
  private beginGrabEnd(c: Connection, e: PointerEvent): void {
    const srcMod = this.s.doc.modules.get(c.from.module);
    const d = srcMod && this.s.registry.get(srcMod.module);
    const port = d && findPort(d, 'output', c.from.port);
    const mapping = this.s.isMapping?.(c) === true;
    if (!mapping) {
      this.s.doc.disconnect(c);
      try { this.s.engineDisconnect(c); } catch { /* best effort */ }
    }
    this.startDrag(e, {
      module: c.from.module, port: c.from.port, direction: 'output',
      kind: port?.kind ?? 'signal', hint: String(port?.hint ?? 'audio'),
    }, c, mapping);
  }

  /** Grab the source end of one outgoing cable; its destination stays fixed. */
  private beginGrabSource(c: Connection, e: PointerEvent): void {
    const destMod = this.s.doc.modules.get(c.to.module);
    const d = destMod && this.s.registry.get(destMod.module);
    const port = d && findPort(d, 'input', c.to.port);
    this.s.doc.disconnect(c);
    try { this.s.engineDisconnect(c); } catch { /* best effort, as for input grabs */ }
    this.startDrag(e, {
      module: c.to.module, port: c.to.port, direction: 'input',
      kind: port?.kind ?? c.kind, hint: String(port?.hint ?? 'audio'),
    }, c);
  }

  private startDrag(e: PointerEvent, origin: Pending['origin'], detached?: Connection, detachedMapping = false): void {
    this.disarm();
    this.pending = { origin, cursor: this.viewport.toWorld(e.clientX, e.clientY), detached, detachedMapping,
      down: { x: e.clientX, y: e.clientY } };
    this.gesture = 'patch';
    this.root.classList.add('patching');
    this.highlightTargets(origin);
    this.updateGhost();

    const target = e.currentTarget as HTMLElement | null;
    target?.setPointerCapture?.(e.pointerId);

    const move = (ev: PointerEvent) => {
      const p = this.pending;
      if (!p) return;
      if (p.down && Math.hypot(ev.clientX - p.down.x, ev.clientY - p.down.y) > CLICK_SLOP) p.moved = true;
      p.cursor = this.viewport.toWorld(ev.clientX, ev.clientY);
      this.updateGhost(ev);
    };
    const up = (ev: PointerEvent) => {
      window.removeEventListener('pointermove', move);
      window.removeEventListener('pointerup', up);
      window.removeEventListener('pointercancel', cancel);
      const p = this.pending;
      // A press and release on the same port, without travel, arms click-click patching.
      if (p && !p.moved && !p.detached && this.pending === p) { this.arm(); return; }
      this.finishDrag(ev);
    };
    const cancel = () => {
      window.removeEventListener('pointermove', move);
      window.removeEventListener('pointerup', up);
      window.removeEventListener('pointercancel', cancel);
      this.cancelPatch();
    };
    window.addEventListener('pointermove', move);
    window.addEventListener('pointerup', up);
    window.addEventListener('pointercancel', cancel);
  }

  private updateGhost(ev?: PointerEvent): void {
    if (!this.pending) return;
    const o = this.pending.origin;
    const anchor = this.endpointPoint(
      { module: o.module, port: o.port },
      o.direction, o.kind === 'param' ? 'modulation' : 'signal',
    );
    let invalid = false;
    if (ev) {
      const el2 = document.elementFromPoint(ev.clientX, ev.clientY);
      const port = el2?.closest<HTMLElement>('.port');
      const knob = el2?.closest<HTMLElement>('[data-param]:not(.port)');
      if (port) invalid = !this.portCompatible(o, port);
      else if (knob) invalid = knob.dataset.modulatable !== 'true' || o.kind !== 'signal' || o.direction !== 'output';
    }
    this.cables.setGhost(
      o.direction === 'output' ? anchor : this.pending.cursor,
      o.direction === 'output' ? this.pending.cursor : anchor,
      invalid,
    );
  }

  private portCompatible(o: Pending['origin'], portEl: HTMLElement): boolean {
    const dir = portEl.dataset.direction as PortDirection;
    if (dir === o.direction) return false;
    if (Number(portEl.dataset.module) === o.module) return false;
    // A signal output can modulate a parameter node, and a parameter node takes a signal output.
    if (portEl.dataset.kind === 'param') return o.kind === 'signal' && o.direction === 'output';
    if (o.kind === 'param') return dir === 'output' && portEl.dataset.kind === 'signal';
    return portEl.dataset.kind === o.kind;
  }

  /** Compatible ports and knobs light up while a cable is in the air. */
  private highlightTargets(o: Pending['origin']): void {
    for (const card of this.cards.values()) {
      for (const p of card.allPorts()) {
        p.classList.toggle('candidate', this.portCompatible(o, p));
      }
      for (const k of controlsOf(card.root)) {
        const ok = o.kind === 'signal' && o.direction === 'output' && k.dataset.modulatable === 'true'
          && Number(k.closest<HTMLElement>('.module')?.dataset.id) !== o.module;
        k.classList.toggle('candidate', ok);
      }
    }
    const g = this.pending?.grabbable;
    if (g && this.pending?.origin === o) {
      const src = { module: g.from.module, port: g.from.port, direction: 'output' as PortDirection, kind: o.kind, hint: o.hint };
      for (const card of this.cards.values())
        for (const p of card.allPorts()) if (p.dataset.direction === 'input' && this.portCompatible(src, p)) p.classList.add('candidate');
    }
    const originEl = this.cards.get(o.module)?.portEl(o.direction, o.port);
    originEl?.classList.add('armed');
  }

  private clearHighlights(): void {
    for (const card of this.cards.values()) {
      for (const p of card.allPorts()) p.classList.remove('candidate', 'armed');
      for (const k of controlsOf(card.root)) k.classList.remove('candidate');
    }
  }

  private finishDrag(ev: { clientX: number; clientY: number; shiftKey: boolean; pointerType?: string },
    under?: Element | null): void {
    const pending = this.pending;
    if (!pending) return;
    this.touchDrop = ev.pointerType === 'touch' || ev.pointerType === 'pen';
    under ??= document.elementFromPoint(ev.clientX, ev.clientY);
    let portEl = under?.closest<HTMLElement>('.port');
    const knobEl = under?.closest<HTMLElement>('[data-param]:not(.port)');
    const o = pending.origin;
    // Dropped on a module's body (not a control): it picks the port, as a click-click to a module does.
    const body = !portEl && !knobEl ? under?.closest<HTMLElement>('.module') : null;
    if (body && !pending.detached) portEl = this.pickPort(Number(body.dataset.id), pending) ?? null;
    // Released back on the port it started from: nothing to do.
    if (portEl && Number(portEl.dataset.module) === o.module && portEl.dataset.port === o.port
        && portEl.dataset.direction === o.direction && !pending.detached) { this.cancelPatch(); return; }
    if (pending.grabbable) {
      // Dropped on a module with no fitting port: nothing changes.
      if (!portEl && !knobEl && body) { this.cancelPatch(); return; }
    }
    // A moved cable end (disconnect + connect) leaves as one engine edit group.
    const release = this.s.holdEdits?.();
    try {
      // Onto an output it is a new cable into this input (handled below); anything else moves or removes the old one.
      if (pending.grabbable && !(portEl && portEl.dataset.direction === 'output' && portEl.dataset.kind !== 'param')) this.takeGrab();
      if (portEl) {
        if (this.dropOnPort(portEl, ev.shiftKey)) { this.cancelPatch(); return; }
      } else if (knobEl) {
        const card = knobEl.closest<HTMLElement>('.module');
        if (card) {
          this.dropOnKnob(Number(card.dataset.id), knobEl.dataset.param!);
          this.cancelPatch();
          return;
        }
      }
    } finally { release?.(); this.touchDrop = false; }
    if (portEl || knobEl) {
      // handled above, or a knob outside any card: nothing to do
    } else if (!under?.closest('.module')) {
      // A detached cable dropped on empty canvas is deliberately unplugged.
      // Only a genuinely new cable opens the quick-add menu.
      if (pending.detached) { this.cancelPatch(true); return; }
      const world = this.viewport.toWorld(ev.clientX, ev.clientY);
      const need = { direction: (o.direction === 'output' ? 'input' : 'output') as PortDirection, kind: o.kind };
      this.cancelPatch();
      this.s.quickAdd(world, need, newId => {
        const m = this.s.doc.modules.get(newId);
        const d = m && this.s.registry.get(m.module);
        if (!d) return;
        const list = need.direction === 'input' ? inputs(d) : outputs(d);
        const match = list.find(p => p.kind === o.kind);
        if (!match) return;
        const c: Connection = o.direction === 'output'
          ? { kind: o.kind === 'event' ? 'event' : 'signal', from: { module: o.module, port: o.port }, to: { module: newId, port: match.id } }
          : { kind: o.kind === 'event' ? 'event' : 'signal', from: { module: newId, port: match.id }, to: { module: o.module, port: o.port } };
        this.commitConnection(c, false);
      });
      return;
    }
    // A drop that resolved to nothing just restores what was detached.
    this.cancelPatch();
  }

  private dropOnPort(portEl: HTMLElement, additive: boolean): boolean {
    const pending = this.pending;
    if (!pending) return false;
    const o = pending.origin;
    const target = {
      module: Number(portEl.dataset.module),
      port: portEl.dataset.port!,
      direction: portEl.dataset.direction as PortDirection,
      kind: portEl.dataset.kind!,
      stereo: portEl.dataset.stereo,
    };
    // Parameter nodes: modulation, in either direction of the gesture.
    if (target.kind === 'param' || o.kind === 'param') {
      if (target.kind === 'param' && o.direction === 'output' && o.kind === 'signal') {
        this.dropOnKnob(target.module, target.port);
      } else if (o.kind === 'param' && target.direction === 'output' && target.kind === 'signal') {
        this.commitMapping({ module: target.module, port: target.port }, { module: o.module, param: o.port }, ADD_AMOUNT);
      } else {
        this.s.toast('A parameter node takes a signal output.', 'error');
      }
      return true;
    }
    if (target.direction === o.direction) {
      this.s.toast(o.direction === 'output' ? 'Connect an output to an input.' : 'Connect an input to an output.', 'error');
      return true;
    }
    if (target.module === o.module) {
      this.s.toast('Connect two different modules.', 'error');
      return true;
    }
    if (target.kind !== o.kind) {
      this.s.toast(o.kind === 'event'
        ? 'An event output cannot drive a signal input.'
        : 'A signal output cannot drive an event input.', 'error');
      return true;
    }

    const out = o.direction === 'output' ? o : target;
    const inp = o.direction === 'output' ? target : o;
    const kind: Connection['kind'] = o.kind === 'event' ? 'event' : 'signal';
    const base: Connection = { kind, from: { module: out.module, port: out.port }, to: { module: inp.module, port: inp.port } };

    this.commitConnection(base, additive);
    // Stereo pairs: a small chip offers the other side. Ignoring it costs nothing.
    const pair = this.stereoCounterpart(out.module, out.port, inp.module, inp.port);
    if (pair && !additive && this.s.doc.has(base)) {
      const second: Connection = { kind, from: { module: out.module, port: pair.outB }, to: { module: inp.module, port: pair.inB } };
      if (!this.s.doc.has(second)) this.showStereoChip(base, second);
    }
    return true;
  }

  // ---- stereo chip --------------------------------------------------------
  //
  // After a cable between two stereo pairs, a tiny "stereo" chip sits by the partner
  // input. Clicking it connects the other side; anything else (patching on, clicking
  // elsewhere, Esc, 8 s) just removes it. Nothing waits on it.

  private chips = new Map<string, () => void>();

  private showStereoChip(base: Connection, second: Connection): void {
    const at = this.endpointPoint(second.to, 'input', second.kind) ?? this.endpointPoint(base.to, 'input', base.kind);
    if (!at) return;
    const join = this.s.stereoStep?.();
    this.showChip('stereo-chip', 'stereo', `Also connect ${second.from.port} → ${second.to.port}`, at, () => {
      if (!this.s.canEdit()) return;
      if (!this.s.doc.has(base)) { this.s.toast('The first cable is no longer there.', 'error'); return; }
      if (this.s.doc.has(second)) { this.s.toast('Already connected.'); return; }
      join?.();
      const release = this.s.holdEdits?.();
      try { this.commitConnection(second, false); } finally { release?.(); }
    });
  }

  /** Touch has no Shift-drop: after a drop replaces a cable, a chip offers to keep the old one too. */
  private showKeepBothChip(added: Connection, replaced: Connection[]): void {
    const at = this.endpointPoint(added.to, 'input', added.kind);
    if (!at) return;
    const join = this.s.stereoStep?.();
    this.showChip('keep-both-chip', 'keep both', 'Add the new cable alongside the old one instead of replacing it',
      { x: at.x, y: at.y + 30 / this.viewport.view.s }, () => {
        if (!this.s.canEdit() || !this.s.doc.has(added)) return;
        const back = replaced.filter(c => !this.s.doc.has(c) &&
          this.s.doc.modules.has(c.from.module) && this.s.doc.modules.has(c.to.module));
        if (!back.length) return;
        join?.();
        const release = this.s.holdEdits?.();
        try { for (const c of back) this.commitConnection(c, true); } finally { release?.(); }
      });
  }

  private showChip(id: string, label: string, title: string, at: Point, act: () => void): void {
    this.chips.get(id)?.();
    const chip = el('button', 'stereo-chip', label) as HTMLButtonElement;
    chip.dataset.testid = id;
    chip.title = title;
    chip.style.left = `${at.x}px`;
    chip.style.top = `${at.y}px`;
    this.world.append(chip);
    // A press on the other chip leaves this one: a stereo cable can offer both.
    const outside = (e: Event) => { if (!(e.target as Element).closest?.('.stereo-chip')) close(); };
    const key = (e: KeyboardEvent) => { if (e.key === 'Escape') close(); };
    const timer = window.setTimeout(() => close(), 8000);
    const close = () => {
      chip.remove();
      window.clearTimeout(timer);
      window.removeEventListener('pointerdown', outside, true);
      window.removeEventListener('keydown', key, true);
      if (this.chips.get(id) === close) this.chips.delete(id);
    };
    chip.addEventListener('pointerdown', e => {
      e.preventDefault(); e.stopPropagation();
      close();
      act();
    });
    window.addEventListener('pointerdown', outside, true);
    window.addEventListener('keydown', key, true);
    this.chips.set(id, close);
  }

  // ---- click-click patching ------------------------------------------------
  //
  // Press and release a port without moving: it stays armed, the cable follows the
  // pointer, and the next click on a compatible port (or on a module, which picks
  // the first fitting port) makes the cable. Any other click, or Esc, cancels.

  private arm(): void {
    const p = this.pending;
    if (!p) return;
    p.armed = true;
    this.root.classList.add('click-patching');
    window.addEventListener('pointermove', this.armedMove);
    window.addEventListener('pointerdown', this.armedDown, true);
    window.addEventListener('keydown', this.armedKey, true);
  }

  private disarm(): void {
    if (!this.pending?.armed) return;
    this.pending.armed = false;
    this.root.classList.remove('click-patching');
    window.removeEventListener('pointermove', this.armedMove);
    window.removeEventListener('pointerdown', this.armedDown, true);
    window.removeEventListener('keydown', this.armedKey, true);
  }

  private armedMove = (ev: PointerEvent) => {
    if (!this.pending?.armed) return;
    this.pending.cursor = this.viewport.toWorld(ev.clientX, ev.clientY);
    this.updateGhost(ev);
  };

  private armedKey = (e: KeyboardEvent) => {
    if (e.key === 'Escape' && this.pending?.armed) { e.stopPropagation(); this.disarm(); this.cancelPatch(); }
  };

  private armedDown = (e: PointerEvent) => {
    const p = this.pending;
    if (!p?.armed) return;
    const t = e.target as HTMLElement;
    if (t.closest('.stereo-chip')) return; // the chip of the previous cable still works
    if (e.button !== 0) { this.disarm(); this.cancelPatch(); return; }
    e.preventDefault(); e.stopPropagation();
    this.disarm();
    // The armed end may have gone meanwhile (deleted, undone, another patch loaded).
    const o = p.origin;
    if (!this.s.doc.modules.has(o.module)) { this.cancelPatch(); return; }
    let target: Element | null = t.closest('.port') ?? t.closest('[data-param]:not(.port)');
    if (!target) {
      const card = t.closest<HTMLElement>('.module');
      // Click-click to a module: it picks the port. A click elsewhere cancels.
      if (card) target = this.pickPort(Number(card.dataset.id), p) ?? null;
      if (!target) {
        if (card && Number(card.dataset.id) !== p.origin.module)
          this.s.toast('That module has no free port for this cable.', 'error');
        this.cancelPatch();
        return;
      }
    }
    this.finishDrag({ clientX: e.clientX, clientY: e.clientY, shiftKey: e.shiftKey, pointerType: e.pointerType }, target);
  };

  /** The port a click on a whole module connects to: the stereo partner position first,
   * then the first compatible port without a cable, then the first compatible port. */
  private pickPort(moduleId: number, p: Pending): HTMLElement | undefined {
    const card = this.cards.get(moduleId);
    if (!card || moduleId === p.origin.module) return undefined;
    const o = p.origin;
    const fits = card.allPorts().filter(el => el.dataset.kind !== 'param' && this.portCompatible(o, el));
    if (!fits.length) return undefined;
    const want = o.direction === 'output' ? 'input' : 'output';
    const used = (el: HTMLElement) => want === 'input'
      ? this.s.doc.cablesInto(moduleId, el.dataset.port!).length > 0
      : this.s.doc.connections.some(c => c.from.module === moduleId && c.from.port === el.dataset.port);
    const od = this.descriptorOf(o.module), td = this.descriptorOf(moduleId);
    const pairName = od?.ports.find(q => q.direction === o.direction && q.id === o.port)?.stereo_pair;
    if (pairName && od && td) {
      const idx = od.ports.filter(q => q.direction === o.direction && q.stereo_pair === pairName).findIndex(q => q.id === o.port);
      const groups = new Map<string, string[]>();
      for (const q of td.ports) if (q.direction === want && q.stereo_pair) groups.set(q.stereo_pair, [...(groups.get(q.stereo_pair) ?? []), q.id]);
      for (const ids of groups.values()) {
        if (ids.length !== 2) continue;
        const el = fits.find(f => f.dataset.port === ids[idx]);
        if (el && !used(el)) return el;
      }
    }
    return fits.find(el => !used(el)) ?? fits[0];
  }

  /**
   * If both ends belong to a stereo pair, name the partner ports. Pairing is
   * positional: the Nth stereo output maps to the Nth stereo input.
   */
  private stereoCounterpart(outMod: number, outPort: string, inMod: number, inPort: string):
    { outA: string; outB: string; inA: string; inB: string } | null {
    const od = this.descriptorOf(outMod), idd = this.descriptorOf(inMod);
    if (!od || !idd) return null;
    // Ports pair by the name they share; a module with several pairs names each one (Channel Mixer's ch1..ch8).
    const group = (d: typeof od, dir: PortDirection, id: string) => {
      const name = d.ports.find(p => p.direction === dir && p.id === id)?.stereo_pair;
      return name ? d.ports.filter(p => p.direction === dir && p.stereo_pair === name) : [];
    };
    const outs = group(od, 'output', outPort), insP = group(idd, 'input', inPort);
    if (outs.length !== 2 || insP.length !== 2) return null;
    const oi = outs.findIndex(p => p.id === outPort);
    const ii = insP.findIndex(p => p.id === inPort);
    if (oi < 0 || ii < 0) return null;
    const ob = outs[1 - oi]!, ib = insP[1 - ii]!;
    return { outA: outPort, outB: ob.id, inA: inPort, inB: ib.id };
  }

  private descriptorOf(moduleId: number) {
    const m = this.s.doc.modules.get(moduleId);
    return m ? this.s.registry.get(m.module) : undefined;
  }

  private dropOnKnob(moduleId: number, paramId: string): void {
    const pending = this.pending;
    if (!pending) return;
    const o = pending.origin;
    if (o.direction !== 'output' || o.kind !== 'signal') {
      this.s.toast('Only a signal output can modulate a knob.', 'error');
      return;
    }
    if (moduleId === o.module) { this.s.toast('Connect two different modules.', 'error'); return; }
    const d = this.descriptorOf(moduleId);
    const p = d && findParam(d, paramId);
    if (!p) return;
    if (!p.modulatable) { this.s.toast(`${p.name} cannot be modulated.`, 'error'); return; }
    this.commitMapping({ module: o.module, port: o.port }, { module: moduleId, param: paramId }, pending.detached?.amount ?? ADD_AMOUNT);
    this.pending = null;
  }

  /** Create a modulation. A dragged cable stays a cable (a macro's, CC's or OSC row's is a label by default);
   * the Map gesture passes `label`, so no cable appears whatever the source. */
  commitMapping(from: { module: number; port: string }, to: { module: number; param: string }, amount = ADD_AMOUNT,
    view: MappingView | null = null): void {
    if (from.module === to.module) { this.s.toast('Connect two different modules.', 'error'); return; }
    const d = this.descriptorOf(to.module);
    const p = d && findParam(d, to.param);
    if (!p) return;
    if (!p.modulatable) { this.s.toast(`${p.name} cannot be modulated.`, 'error'); return; }
    this.commitConnection({ kind: 'modulation', from: { ...from }, to: { module: to.module, port: to.param }, amount }, true, view);
  }

  // ---- mapping (owner, 3.5 review) ---------------------------------------
  //
  // Right-click a signal output → "Map to a parameter…": every modulatable
  // control on the other modules lights up; click one and a label under it
  // says what moves it. Clicking anywhere else on a card lists all of that
  // module's parameters, for the ones its panel does not show. Or the other
  // way round: right-click a control → "Map from a source…", then click an
  // output. Esc, or a click on empty canvas, cancels.

  private mapping: { from?: { module: number; port: string }; to?: { module: number; param: string } } | null = null;
  private menuEl: HTMLElement | null = null;

  private portMenu(e: MenuAt, portEl: HTMLElement): void {
    e.preventDefault(); e.stopPropagation();
    if (portEl.dataset.direction !== 'output' || portEl.dataset.kind !== 'signal') return;
    const from = { module: Number(portEl.dataset.module), port: portEl.dataset.port! };
    this.showMenu(e, [['Map to a parameter…', () => this.beginMapping({ from })]]);
  }

  private knobMenu(e: MenuAt, moduleId: number, param: string): void {
    e.preventDefault(); e.stopPropagation();
    const items: [string, () => void][] = [['Map from a source…', () => this.beginMapping({ to: { module: moduleId, param } })]];
    const control = e.currentTarget as HTMLElement;
    if (this.s.doc.modsInto(moduleId, param).length) items.push(['Edit mapping…', () => this.s.editMappings?.({ module: moduleId, port: param }, control)]);
    const learn = this.s.midiLearn;
    const p = this.descriptorOf(moduleId) && findParam(this.descriptorOf(moduleId)!, param);
    if (learn?.available() && p?.modulatable) {
      items.push(['MIDI Learn…', () => learn.begin(moduleId, param)]);
      if (learn.mapped(moduleId, param)) items.push(['Forget MIDI mapping', () => learn.forget(moduleId, param)]);
    }
    this.showMenu(e, items);
  }

  private showMenu(e: { clientX: number; clientY: number; touch?: boolean; pointerType?: string },
    items: [string, () => void][], cls = ''): void {
    this.closeMenu();
    const touch = e.touch ?? (e.pointerType === 'touch' || e.pointerType === 'pen');
    const m = el('div', `ctx-menu ${cls}`);
    m.dataset.testid = 'context-menu';
    for (const [label, act] of items) {
      const b = el('button', 'ctx-item', label);
      b.dataset.testid = `context-${label.split(' ')[0]!.toLowerCase()}`;
      let pressed = false;
      const run = () => { this.closeMenu(); act(); };
      // A mouse acts on the press. A finger acts on the click, so the list can be scrolled, and only
      // after a press on this item, so the lift that opened the menu cannot pick from it.
      b.addEventListener('pointerdown', ev => {
        ev.stopPropagation();
        if (ev.pointerType === 'mouse') run(); else pressed = true;
      });
      b.addEventListener('click', ev => { if (pressed || ev.detail === 0) run(); });
      m.append(b);
    }
    document.body.append(m);
    const vw = window.innerWidth, vh = window.innerHeight;
    m.style.maxHeight = `${vh - 8}px`;
    const w = m.offsetWidth, h = m.offsetHeight;
    // A finger covers what is under it: centre the menu below it, or above when there is no room.
    const x = touch ? e.clientX - w / 2 : e.clientX;
    const y = !touch ? e.clientY : e.clientY + 16 + h <= vh - 4 ? e.clientY + 16 : e.clientY - 16 - h;
    m.style.left = `${Math.max(4, Math.min(x, vw - w - 4))}px`;
    m.style.top = `${Math.max(4, Math.min(y, vh - h - 4))}px`;
    this.menuEl = m;
    setTimeout(() => {
      if (this.menuEl !== m) return;
      window.addEventListener('pointerdown', this.closeMenuBound);
      window.addEventListener('pointerdown', this.closeMenuTouch, true);
    }, 0);
  }
  private closeMenuBound = (e: Event) => { if (!this.menuEl?.contains(e.target as Node)) this.closeMenu(); };
  /** Ports and knobs stop the event from bubbling; a finger outside still closes the menu. */
  private closeMenuTouch = (e: PointerEvent) => { if (e.pointerType !== 'mouse') this.closeMenuBound(e); };
  private closeMenu(): void {
    this.menuEl?.remove(); this.menuEl = null;
    window.removeEventListener('pointerdown', this.closeMenuBound);
    window.removeEventListener('pointerdown', this.closeMenuTouch, true);
  }

  beginMapping(m: NonNullable<PatchCanvas['mapping']>): void {
    this.endMapping();
    this.mapping = m;
    this.root.classList.add('mapping');
    for (const [mid, card] of this.cards) {
      if (m.from) {
        if (mid === m.from.module) continue;
        for (const k of controlsOf(card.root)) if (k.dataset.modulatable === 'true') k.classList.add('map-target');
        for (const p of card.allPorts()) if (p.dataset.kind === 'param') p.classList.add('map-target');
      } else if (m.to) {
        if (mid === m.to.module) continue;
        for (const p of card.allPorts()) if (p.dataset.direction === 'output' && p.dataset.kind === 'signal') p.classList.add('map-target');
      }
    }
    this.s.toast(m.from ? 'Click a parameter to map it, or a module for the list of all its parameters. Esc cancels.'
      : 'Click an output to map from, or a module for the list of its outputs. Esc cancels.');
    window.addEventListener('pointerdown', this.mapClick, true);
    window.addEventListener('keydown', this.mapKey, true);
  }

  private mapClick = (e: PointerEvent) => {
    const m = this.mapping;
    if (!m) return;
    const t = e.target as HTMLElement;
    const hit = t.closest<HTMLElement>('.map-target');
    e.preventDefault(); e.stopPropagation();
    if (hit) {
      const mid = Number(hit.closest<HTMLElement>('.module')?.dataset.id ?? hit.dataset.module);
      if (m.from) this.commitMapping(m.from, { module: mid, param: hit.dataset.param! }, ADD_AMOUNT, 'label');
      else if (m.to) this.commitMapping({ module: mid, port: hit.dataset.port! }, m.to, ADD_AMOUNT, 'label');
    } else {
      const id = Number(t.closest<HTMLElement>('.module')?.dataset.id);
      if (id && m.from) this.pickParam(e, id, param => this.commitMapping(m.from!, { module: id, param }, ADD_AMOUNT, 'label'));
      else if (id && m.to) this.pickOutput(e, id, port => this.commitMapping({ module: id, port }, m.to!, ADD_AMOUNT, 'label'));
    }
    this.endMapping();
  };
  /** All parameters of one module that can be mapped, whether or not its panel shows them. */
  pickParam(e: MouseEvent, id: number, pick: (param: string) => void): void {
    const d = this.descriptorOf(id), list = d ? mappableParams(d) : [];
    if (!list.length) { this.s.toast(`${d?.name ?? 'This module'} has no parameter to map.`, 'error'); return; }
    this.showMenu(e, list.map(p => [p.name, () => pick(p.id)]), 'map-pick');
  }
  private pickOutput(e: MouseEvent, id: number, pick: (port: string) => void): void {
    const d = this.descriptorOf(id), list = d ? outputs(d).filter(p => p.kind === 'signal') : [];
    if (!list.length) { this.s.toast(`${d?.name ?? 'This module'} has no output to map from.`, 'error'); return; }
    this.showMenu(e, list.map(p => [p.name, () => pick(p.id)]), 'map-pick');
  }

  private mapKey = (e: KeyboardEvent) => { if (e.key === 'Escape') { e.stopPropagation(); this.endMapping(); } };

  private endMapping(): void {
    if (!this.mapping) return;
    this.mapping = null;
    this.root.classList.remove('mapping');
    for (const n of this.root.querySelectorAll('.map-target')) n.classList.remove('map-target');
    window.removeEventListener('pointerdown', this.mapClick, true);
    window.removeEventListener('keydown', this.mapKey, true);
  }

  /**
   * Add one cable, honouring the replace-or-add rule: a signal input
   * takes one cable by default, and shift-drop adds alongside.
   */
  private commitConnection(c: Connection, additive: boolean, view: MappingView | null = null): void {
    if (!this.s.canEdit()) return;
    const pending = this.pending;
    // A cable pulled off one knob and dropped on another keeps how it was drawn.
    if (pending?.detached?.kind === 'modulation' && c.kind === 'modulation') view = this.s.doc.mappingView(pending.detached);
    if (pending?.detachedMapping && pending.detached) {
      this.s.doc.setMappingView(c, view);
      this.s.reconnectMapping?.(pending.detached, c);
      this.pending = null;
      return;
    }
    if (this.s.doc.has(c)) { this.s.toast('Already connected.'); return; }
    if (c.kind === 'modulation') this.s.doc.setMappingView(c, view);
    if (this.s.connectMapping?.(c)) return;
    const replaced: Connection[] = [];
    if (c.kind !== 'modulation' && !additive) {
      replaced.push(...this.s.doc.cablesInto(c.to.module, c.to.port));
    }
    for (const old of replaced) {
      this.s.doc.disconnect(old);
      try { this.s.engineDisconnect(old); } catch { /* ignore */ }
    }
    this.s.doc.connect(c);
    try {
      this.s.engineConnect(c);
      if (this.touchDrop && replaced.length) this.showKeepBothChip(c, replaced);
      this.s.toast(c.kind !== 'modulation' ? 'Connected.' : this.s.doc.mappingView(c) === 'label' ? 'Mapped.' : 'Modulation connected.');
      const from = this.cards.get(c.from.module), to = this.cards.get(c.to.module);
      from?.pulsePort('output', c.from.port);
      if (c.kind !== 'modulation') to?.pulsePort('input', c.to.port);
      if (to && !motionOff()) {
        to.root.animate([{ transform: 'scale(1)' }, { transform: 'scale(1.03)' }, { transform: 'scale(1)' }], { duration: 200 });
      }
    } catch (err) {
      this.s.doc.disconnect(c);
      for (const old of replaced) {
        try { this.s.engineConnect(old); this.s.doc.connect(old); }
        catch { this.s.toast('Could not restore a previous cable in the engine; it remains disconnected.', 'error'); }
      }
      this.s.toast(err instanceof Error ? err.message : 'The engine refused that cable.', 'error');
      this.shake(c.to.module);
    }
  }

  /** Refused edit: a short shake (DESIGN §8, 280 ms, ±5 px). */
  shake(moduleId: number): void {
    const card = this.cards.get(moduleId);
    if (!card || motionOff()) return;
    card.root.animate([{ transform: 'none' }, { transform: 'translateX(-5px)' }, { transform: 'translateX(4px)' },
      { transform: 'translateX(-3px)' }, { transform: 'translateX(2px)' }, { transform: 'none' }],
    { duration: 280, easing: 'ease-out' });
  }

  private cancelPatch(removeDetachedMapping = false): void {
    this.disarm();
    const detached = this.pending?.detached;
    const mapping = this.pending?.detachedMapping;
    this.pending = null;
    this.gesture = 'none';
    this.root.classList.remove('patching');
    this.clearHighlights();
    this.cables.setGhost(null, null);
    if (mapping && detached && removeDetachedMapping) this.s.disconnectMapping?.(detached);
    if (!mapping && detached && !this.s.doc.has(detached)) {
      // The grabbed end was released over nothing: the cable stays off.
      this.s.toast('Cable removed.');
    }
    this.syncCables();
  }

  // ---- viewport gestures ------------------------------------------------

  private attachViewportGestures(): void {
    this.root.addEventListener('wheel', e => {
      e.preventDefault();
      // ctrlKey means a trackpad pinch; both paths zoom on the pointer.
      const factor = Math.exp(-e.deltaY * (e.ctrlKey ? 0.01 : 0.001));
      this.viewport.zoomAt(this.viewport.view.s * factor, e.clientX, e.clientY);
    }, { passive: false });

    // Opened on the click, not on pointerup: a touch browser sends the click afterwards to whatever
    // is under the finger by then, and it would pick a module from the list that had just opened.
    this.root.addEventListener('click', e => {
      const at = this.tapSearch;
      if (!at) return;
      this.tapSearch = null;
      this.tapSearchAt = e.timeStamp;
      this.s.quickAdd(at, null);
    });

    this.root.addEventListener('dblclick', e => {
      if ((e.target as HTMLElement).closest('.module')) return;
      // Some touch browsers do send dblclick: the double tap has already opened the search.
      if (e.timeStamp - this.tapSearchAt < 700) return;
      const world = this.viewport.toWorld(e.clientX, e.clientY);
      this.s.quickAdd(world, null);
    });

    // The capture-phase listener sees both fingers even if one is on a knob,
    // port or module header. Those controls may stop bubbling or capture the
    // first pointer, so a bubbling pinch recognizer cannot work reliably.
    const touches = new Map<number, { x: number; y: number }>();
    let pinch: { distance: number; scale: number; anchor: Point } | null = null;
    this.root.addEventListener('pointerdown', e => {
      if (e.pointerType !== 'touch') return;
      // A playable surface (the Sound Field pane) keeps the fingers that land on something it
      // can move; every other finger still belongs to the canvas.
      const surface = (e.target as HTMLElement).closest<TouchSurface>('[data-own-touch]');
      if (surface?.ownsTouch?.(e)) return;
      // A first finger means no other is down. iOS can drop the lift of a finger (a system gesture,
      // a menu) and a stale entry would leave the canvas in a pinch that never ends.
      if (e.isPrimary) { touches.clear(); pinch = null; if (this.gesture === 'pinch') this.gesture = 'none'; }
      touches.set(e.pointerId, { x: e.clientX, y: e.clientY });
      if (touches.size < 2) return;
      if (touches.size === 2) {
        const [a, b] = [...touches.values()];
        const cx = (a!.x + b!.x) / 2, cy = (a!.y + b!.y) / 2;
        // Drop a half-started cable, not the module or parameter beneath it.
        if (this.pending) this.cancelPatch();
        pinch = {
          distance: Math.max(1, Math.hypot(a!.x - b!.x, a!.y - b!.y)),
          scale: this.viewport.view.s,
          anchor: this.viewport.toWorld(cx, cy),
        };
        this.gesture = 'pinch';
        this.root.classList.remove('panning');
        this.cables.springy = false;
      }
      // Second/subsequent fingers must never begin a module drag or turn a knob.
      e.preventDefault();
      e.stopPropagation();
    }, true);

    this.root.addEventListener('pointermove', e => {
      if (e.pointerType !== 'touch' || !touches.has(e.pointerId)) return;
      touches.set(e.pointerId, { x: e.clientX, y: e.clientY });
      if (this.gesture !== 'pinch') return;
      // Suppress in-progress one-finger module/knob/cable handlers during pinch.
      e.preventDefault();
      e.stopPropagation();
      if (touches.size !== 2 || !pinch) return;
      const [a, b] = [...touches.values()];
      const cx = (a!.x + b!.x) / 2, cy = (a!.y + b!.y) / 2;
      const distance = Math.hypot(a!.x - b!.x, a!.y - b!.y);
      const scale = clampZoom(pinch.scale * distance / pinch.distance);
      const rect = this.viewport.rect();
      // Hold the original world point under the moving pinch midpoint:
      // panning and scaling are one transform, with no cumulative drift.
      this.viewport.setView(cx - rect.left - pinch.anchor.x * scale,
        cy - rect.top - pinch.anchor.y * scale, scale);
    }, true);

    for (const kind of ['pointerup', 'pointercancel'] as const) {
      this.root.addEventListener(kind, e => {
        if (e.pointerType !== 'touch') return;
        touches.delete(e.pointerId);
        if (touches.size === 0) {
          pinch = null;
          if (this.gesture === 'pinch') this.gesture = 'none';
        } else if (touches.size !== 2) {
          pinch = null; // No one-finger edit resumes until both lift.
        }
      }, true);
    }

    // iOS Safari also emits legacy gesture events. Prevent *canvas* gestures
    // from zooming the whole browser page (without disabling accessibility
    // zoom on the rest of the document).
    for (const kind of ['gesturestart', 'gesturechange'] as const) {
      this.root.addEventListener(kind, e => e.preventDefault(), { passive: false });
    }
    this.root.addEventListener('touchmove', e => {
      if (e.touches.length > 1) e.preventDefault();
    }, { passive: false });

    this.root.addEventListener('pointerdown', e => {
      if ((e.target as HTMLElement).closest('.module,.cable-hit,.navigator,.empty-state')) return;
      if (e.button !== 0 && e.button !== 1) return;
      if (this.pending) { this.cancelPatch(); return; }
      if (this.gesture === 'pinch') return;

      // Shift or middle button starts a box-select; a plain drag pans.
      if (e.shiftKey || e.button === 1) { this.beginBoxSelect(e); return; }

      // Delay touch deselection until a tap completes. A pinch starting on
      // blank paper should not deselect the module the user was inspecting.
      if (e.pointerType !== 'touch') this.select({ kind: 'none' });
      this.gesture = 'pan';
      this.root.classList.add('panning');
      const sx = e.clientX, sy = e.clientY;
      let moved = false;
      const start = { ...this.viewport.view };
      try { this.root.setPointerCapture(e.pointerId); } catch { /* the finger is already gone */ }
      const move = (ev: PointerEvent) => {
        if (ev.pointerId !== e.pointerId || this.gesture === 'pinch') return;
        if (Math.hypot(ev.clientX - sx, ev.clientY - sy) > 5) moved = true;
        this.viewport.setView(start.x + ev.clientX - sx, start.y + ev.clientY - sy, start.s);
      };
      const up = (ev: PointerEvent) => {
        if (ev.pointerId !== e.pointerId) return;
        this.root.removeEventListener('pointermove', move);
        this.root.removeEventListener('pointerup', up);
        this.root.removeEventListener('pointercancel', up);
        if (this.gesture !== 'pinch') {
          if (e.pointerType === 'touch' && !moved && ev.type === 'pointerup') {
            this.select({ kind: 'none' });
            this.paperTap(ev);
          } else if (moved) this.lastTap = null;
          this.gesture = 'none';
        }
        this.root.classList.remove('panning');
      };
      this.root.addEventListener('pointermove', move);
      this.root.addEventListener('pointerup', up);
      this.root.addEventListener('pointercancel', up);
    });
  }

  /** Two quick taps on blank paper open the module search, as a double-click does. */
  private paperTap(e: PointerEvent): void {
    this.tapSearch = null;
    const last = this.lastTap;
    if (!last || e.timeStamp - last.at > 400 || Math.hypot(e.clientX - last.x, e.clientY - last.y) > 32) {
      this.lastTap = { at: e.timeStamp, x: e.clientX, y: e.clientY };
      return;
    }
    this.lastTap = null;
    this.tapSearch = this.viewport.toWorld(e.clientX, e.clientY);
  }

  private beginBoxSelect(e: PointerEvent): void {
    this.gesture = 'box';
    const r = this.root.getBoundingClientRect();
    const sx = e.clientX, sy = e.clientY;
    const additive = this.selection.kind === 'modules' ? this.selection.ids : [];
    this.marquee.style.display = '';
    try { this.root.setPointerCapture(e.pointerId); } catch { /* the finger is already gone */ }

    const paint = (ev: PointerEvent) => {
      const x = Math.min(sx, ev.clientX) - r.left, y = Math.min(sy, ev.clientY) - r.top;
      const w = Math.abs(ev.clientX - sx), h = Math.abs(ev.clientY - sy);
      this.marquee.style.transform = `translate(${x}px,${y}px)`;
      this.marquee.style.width = `${w}px`;
      this.marquee.style.height = `${h}px`;
      const a = this.viewport.toWorld(Math.min(sx, ev.clientX), Math.min(sy, ev.clientY));
      const b = this.viewport.toWorld(Math.max(sx, ev.clientX), Math.max(sy, ev.clientY));
      const box: Box = { x: a.x, y: a.y, w: b.x - a.x, h: b.y - a.y };
      const hits = [...this.cards.keys()].filter(id => {
        const cb = this.cardBox(id);
        return cb && boxesOverlap(box, cb);
      });
      const ids = [...new Set([...additive, ...hits])];
      this.select(ids.length ? { kind: 'modules', ids } : { kind: 'none' });
    };
    const up = () => {
      this.root.removeEventListener('pointermove', paint);
      this.root.removeEventListener('pointerup', up);
      this.root.removeEventListener('pointercancel', up);
      this.marquee.style.display = 'none';
      this.gesture = 'none';
    };
    this.root.addEventListener('pointermove', paint);
    this.root.addEventListener('pointerup', up);
    this.root.addEventListener('pointercancel', up);
  }

  // ---- visibility culling -----------------------------------------------

  updateVisibility(): void {
    const vb = this.viewport.visibleWorldBox();
    const visible: number[] = [];
    for (const id of this.cards.keys()) {
      const b = this.cardBox(id);
      const on = !!b && boxesOverlap(vb, b);
      visible.push(...(on ? [id] : []));
      this.cards.get(id)!.root.classList.toggle('offscreen', !on);
    }
    this.visibleCards = visible;
    this.s.ticker.setVisible(visible);
  }

  private syncZoomLabel(): void {
    this.s.doc.ui.view = { ...this.s.doc.ui.view, x: this.viewport.view.x, y: this.viewport.view.y, zoom: this.viewport.view.s };
  }

  fit(): void {
    const boxes = [...this.cards.keys()].map(id => this.cardBox(id)).filter((b): b is Box => !!b);
    this.viewport.fit(boxes);
  }

  cardFor(id: number): ModuleCard | undefined { return this.cards.get(id) }
  allCards(): Map<number, ModuleCard> { return this.cards }

  /** Re-measure knob anchors; call after a layout-affecting change. */
  invalidateAnchors(): void { this.modAnchors.clear(); this.syncCables(); }

  get activeGesture(): string { return this.gesture }

  /**
   * Port activity, port pulses, "carrying signal" cables and the sag
   * springs, all from the one loop. Cable activity is re-checked at ~10 Hz
   * and touches the DOM only when a cable flips.
   */
  bindActivity(): void {
    const prevEvent = new Map<string, number>();
    const activeUntil = new Map<string, number>();
    const liveCables = new Set<string>();
    let lastCheck = 0;
    // The sag springs are motion of their own: they step every frame, telemetry or not.
    this.s.ticker.bindGlobal(() => { if (this.cables.settling) this.cables.step(performance.now()); }, true);
    this.s.ticker.bindGlobal(t => {
      const now = performance.now();
      for (const id of this.visibleCards) {
        const card = this.cards.get(id);
        if (!card) continue;
        for (const { port, key } of card.eventOutputs()) {
          const v = t.eventActivity[key] ?? 0;
          if (v > 0.9 && (prevEvent.get(key) ?? 0) < 0.5) card.pulsePort('output', port);
          prevEvent.set(key, v);
        }
      }
      if (now - lastCheck > 100) {
        lastCheck = now;
        liveCables.clear();
        for (const c of this.s.doc.connections) {
          const k = `${c.from.module}:${c.from.port}`;
          const cableKey = connKey(c);
          liveCables.add(cableKey);
          // -60 dBFS is 0.001 in linear amplitude. Hold for 200 ms after
          // the last active sample; all updates stay in the 10 Hz ticker.
          const measured = c.kind === 'event'
            ? (t.eventActivity[k] ?? 0) > 0.05
            : Math.abs(t.outputs?.[k] ?? 0) > 0.001;
          if (measured) activeUntil.set(cableKey, now + 200);
          const on = measured || now < (activeUntil.get(cableKey) ?? 0);
          if (!on) activeUntil.delete(cableKey);
          this.cables.setActive(cableKey, on);
        }
        // Disconnects and patch loads must not leave old 200 ms holds cached.
        for (const key of activeUntil.keys()) {
          if (!liveCables.has(key)) activeUntil.delete(key);
        }
      }
    });
  }

  // ---- selected-cable tools: colour swatches, modulation amount ---------

  private buildCableTools(): HTMLElement {
    const box = el('div', 'cable-tools');
    box.dataset.testid = 'cable-tools';
    box.style.display = 'none';
    box.addEventListener('pointerdown', e => e.stopPropagation());
    for (const name of CABLE_PALETTE) {
      const b = el('button', 'swatch') as HTMLButtonElement;
      b.type = 'button';
      b.title = name;
      b.dataset.testid = `cable-color-${name}`;
      b.style.background = `var(--cable-${name})`;
      b.addEventListener('click', () => {
        if (this.selection.kind !== 'cable') return;
        this.s.doc.setCableColor(connKey(this.selection.c), name);
        this.syncCables();
        this.placeCableTools();
      });
      box.append(b);
    }
    // Modulation depth lives on the cable (DESIGN §5: no depth handle on the knob).
    const amt = el('span', 'cable-amount');
    amt.dataset.testid = 'cable-amount';
    amt.tabIndex = 0;
    amt.title = 'Modulation amount: drag sideways (shift for fine), or use the arrow keys';
    amt.setAttribute('role', 'slider');
    const setAmt = (v: number, commit: boolean) => {
      if (this.selection.kind !== 'cable') return;
      this.s.commitModAmount(this.selection.c, Math.max(-1, Math.min(1, Math.round(v * 1000) / 1000)), commit);
    };
    amt.addEventListener('pointerdown', e => {
      if (this.selection.kind !== 'cable') return;
      e.preventDefault(); e.stopPropagation();
      amt.setPointerCapture(e.pointerId);
      const sx = e.clientX, start = this.selection.c.amount ?? 0;
      const move = (ev: PointerEvent) => setAmt(start + (ev.clientX - sx) * (ev.shiftKey ? 0.001 : 0.004), false);
      const up = () => {
        amt.removeEventListener('pointermove', move); amt.removeEventListener('pointerup', up);
        if (this.selection.kind === 'cable') setAmt(this.selection.c.amount ?? 0, true);
      };
      amt.addEventListener('pointermove', move); amt.addEventListener('pointerup', up);
    });
    amt.addEventListener('keydown', e => {
      if (this.selection.kind !== 'cable') return;
      const d = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1 }[e.key];
      if (!d) return;
      e.preventDefault();
      setAmt((this.selection.c.amount ?? 0) + d * (e.shiftKey ? 0.002 : 0.01), true);
    });
    this.cableAmount = amt;
    box.append(amt);
    return box;
  }

  private placeCableTools(): void {
    const t = this.cableTools;
    if (this.selection.kind !== 'cable') { t.style.display = 'none'; return; }
    const c = this.s.doc.connections.find(x => connKey(x) === connKey((this.selection as { c: Connection }).c));
    const mid = c && this.cables.midpoint(c);
    if (!c || !mid) { t.style.display = 'none'; return; }
    this.selection = { kind: 'cable', c };
    t.style.display = '';
    const scale = usingTouch() ? ` scale(${(1 / (this.viewport.view.s || 1)).toFixed(3)})` : '';
    t.style.transform = `translate(${mid.x.toFixed(1)}px, ${(mid.y + 12).toFixed(1)}px) translateX(-50%)${scale}`;
    const chosen = this.s.doc.cableColor(connKey(c)) ?? 'ink';
    for (const b of t.querySelectorAll<HTMLElement>('.swatch')) b.classList.toggle('on', b.title === chosen);
    const isMod = c.kind === 'modulation';
    this.cableAmount.style.display = isMod ? '' : 'none';
    if (isMod) {
      const a = Math.round((c.amount ?? 0) * 100);
      this.cableAmount.textContent = `amount ${a > 0 ? '+' : a < 0 ? '−' : ''}${Math.abs(a)}%`;
      this.cableAmount.setAttribute('aria-valuenow', String(c.amount ?? 0));
    }
  }
}

/** User cable palette (DESIGN §2, OPEN-3). Names map to `--cable-<name>`. */
export const CABLE_PALETTE = ['ink', 'rust', 'blue', 'olive', 'ochre', 'slate'] as const;
const BOUNCE = 'linear(0,.18 5%,.6 13%,1.02 21%,1.13 27%,1.1 33%,1.01 43%,.97 52%,1.005 68%,1)';

export const cableKey = connKey;
