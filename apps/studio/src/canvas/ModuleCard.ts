// SPDX-License-Identifier: GPL-3.0-only
import { onDoubleActivate } from '../app/touch';
import type { ModuleDescriptor, ModuleParam, ModulePort, PortDirection } from '../modules/types';
import { inputs, outputs, hintColor, findPort, findParam, formatValue } from '../modules/registry';
import { HEADER_H, portMinPitch } from '../panels/layouts';
import { Panel, type PanelHost } from '../panels/PanelBuilder';
import type { PanelOverride } from '../panels/layouts';
import { attachModuleInfo } from '../panels/widgets/InfoBox';
import { el, motionOff } from '../app/dom';
import type { Telemetry, OscStatus } from '../engine/EngineClient';
import { readOscConfig, type OscRow } from '../app/OscEditor';
import { oscProjection } from '../patch/ioProjection';
import { readOscRaw } from '../app/oscCapture';
import { macroNames } from '../app/mappings';
import { MapLabels } from './MapLabels';
import { routePortFor, BUS_COUNT } from '../patch/PatchDoc';

export interface PortAnchor { x: number; y: number }

export interface CardOptions {
  host: PanelHost;
  moduleId: number;
  descriptor: ModuleDescriptor | null;
  override: PanelOverride | undefined;
  /** Used only for a missing module, to reconstruct its ports. */
  savedType: string;
  onHeaderPointerDown(e: PointerEvent): void;
  onRenameRequest(): void;
  onEditOsc?(): void;
  onOscKind?(row: number, kind: OscRow['kind']): Promise<boolean>;
  oscStatus?(): OscStatus | undefined;
  /** The "Show mapping cables" switch is on. */
  cablesDrawn?(): boolean;
  /** Wire a port node's gestures (called once per node, when it is created). */
  wirePort?(node: HTMLElement): void;
  /** The rails changed (a node appeared or went): re-measure and reroute. */
  onPortsChanged?(): void;
}

/** A rail with more ports than this collapses to a few plus + / − (owner, 3.5 review). */
export const COLLAPSE_AT = 5;
const SHOW_DEFAULT = 4;
/** Nodes inside a strip sit closer than on a plain rail, as a share of the normal pitch. */
const GROUP_PITCH = 0.72;

interface RailItem { dir: PortDirection; id: string; node: HTMLElement; param?: boolean; ctl?: boolean; group?: number }

/** Per-side rail options from `panels/<id>.json` → `ports`. */
export interface RailOptions {
  /** How many ports a collapsed rail shows before + (default 4). */
  shown?: number;
  /** Ports that show first when the rail is collapsed. */
  priority?: string[];
  /** `cc`: each port carries an editable MIDI CC number in its label. */
  assign?: 'cc';
  /**
   * Input side only: more modulatable parameters that can get a node. A + / − under the
   * parameter nodes reveals them one at a time, in this order (patch `ui.paramsShown`;
   * none at first). A parameter something modulates keeps its node whatever the count.
   */
  params?: string[];
  /**
   * Input side only: ports and parameter nodes that belong to one strip of the panel (a mixer channel), in rail
   * order. Group n lines up with the panel element `data-rail-group="n"`; the rail never collapses. The parameter
   * `groupCount` says how many strips show; a strip with a cable shows whatever it says.
   */
  groups?: string[][];
  groupCount?: string;
}

/** Short module code for the header: `VCF`, `LFO`, `MO` (DESIGN §7 header A). */
export function moduleCode(type: string, override?: string): string {
  if (override) return override;
  const last = type.split('.').pop() ?? type;
  const words = last.split('_').filter(Boolean);
  if (words.length > 1) return words.map(w => w[0]).join('').toUpperCase();
  return (last.length <= 4 ? last : last.slice(0, 3)).toUpperCase();
}

/**
 * A module card: header (code · name ……… id · i), the panel, and ports on
 * the side rails, spread evenly along the full height and straddling the
 * edge (DESIGN §7). The height comes from the content and is measured once
 * after the card is in the DOM (`measure()`); port anchors are derived from
 * that height arithmetically and never read again.
 */
export class ModuleCard {
  readonly root: HTMLElement;
  readonly panel: Panel | null = null;
  readonly width: number;
  height = 0;
  readonly missing: boolean;
  private minHeight: number;
  private readonly body: HTMLElement;
  private readonly titleEl: HTMLElement;
  private rail: Record<PortDirection, RailItem[]> = { input: [], output: [] };
  private readonly nodePool = new Map<string, HTMLElement>();
  private readonly sigIns: ModulePort[];
  private readonly sigOuts: ModulePort[];
  private readonly baseMinHeight: number;
  private readonly portEls = new Map<string, HTMLElement>();
  private readonly anchors = new Map<string, PortAnchor>();
  private readonly polyBadge: HTMLElement;
  private readonly info: { destroy(): void } | null = null;
  private readonly mapLabels: MapLabels;
  private monitorOff: (() => void) | null = null;
  private oscRows: { label: HTMLElement; kind: HTMLSelectElement; dot: HTMLElement; received?: number }[] = [];
  private oscClampOff: (() => void) | null = null;
  private oscLabel?: HTMLElement;
  private oscCount?: HTMLElement;
  private oscDot?: HTMLElement;
  private oscLastReceived: number | undefined;
  /** Device-channel picker per routed input port (Output, Multi Out). */
  private readonly routePicks = new Map<string, HTMLSelectElement>();
  private routeNote?: HTMLElement;

  constructor(private readonly o: CardOptions) {
    const d = o.descriptor;
    this.missing = !d;

    this.root = el('section', `module${this.missing ? ' missing' : ''}`);
    this.root.dataset.id = String(o.moduleId);
    this.root.dataset.type = o.savedType;
    this.root.dataset.testid = `module-${o.moduleId}`;
    this.root.setAttribute('aria-label', `${d?.name ?? o.savedType} module`);

    // ---- header: CODE  Name ……… id  i --------------------------------
    const header = el('div', 'module-header');
    header.dataset.testid = `module-header-${o.moduleId}`;
    header.style.height = `${HEADER_H}px`;
    const code = el('span', 'module-code', this.missing ? '?' : moduleCode(d!.id, o.override?.code));
    code.title = this.missing ? o.savedType : d!.id;
    this.titleEl = el('span', 'module-title');
    this.polyBadge = el('span', 'poly-badge');
    this.polyBadge.dataset.testid = `poly-${o.moduleId}`;
    this.polyBadge.style.display = 'none';
    const idTag = el('span', 'module-inst', `#${o.moduleId}`);
    const slot = el('span', 'module-header-slot');
    header.append(code, this.titleEl, this.polyBadge, el('span', 'module-header-fill'), idTag, slot);
    header.addEventListener('pointerdown', e => {
      if ((e.target as HTMLElement).closest('.ib,.seg,.view-switch,button,select,.module-presets')) return;
      o.onHeaderPointerDown(e);
    });
    onDoubleActivate(this.titleEl, () => o.onRenameRequest());
    this.root.append(header);

    // ---- body ----------------------------------------------------------
    this.body = el('div', 'module-body');
    const ins = d ? inputs(d) : this.reconstructPorts('input');
    const outs = d ? outputs(d) : this.reconstructPorts('output');

    let coreEl: HTMLElement;
    if (d) {
      this.panel = new Panel(o.host, o.moduleId, d, o.override, () => {
        if (this.railOpt('input').groups) this.syncPorts(false);
        this.measure();
        o.onPortsChanged?.();
      });
      coreEl = this.panel.root;
      this.width = this.panel.layout.width;
      this.minHeight = this.panel.layout.minHeight;
      this.body.style.paddingLeft = `${this.panel.layout.gutterIn}px`;
      this.body.style.paddingRight = `${this.panel.layout.gutterOut}px`;
      for (const h of this.panel.headerEls) slot.before(h);
      const accent = this.panel.layout.accent;
      if (accent) { header.dataset.accent = accent; code.dataset.accent = accent; }
    } else {
      coreEl = this.buildMissingCore();
      this.width = 420;
      this.minHeight = HEADER_H + (Math.max(ins.length, outs.length) + 1) * portMinPitch;
      this.body.style.paddingLeft = '110px';
      this.body.style.paddingRight = '110px';
    }

    this.body.append(coreEl);
    if (d?.id === 'monitor') this.mountMonitorLog();
    if (d?.id === 'osc.in' || d?.id === 'osc.out') {
      const box = el('div', 'osc-card');
      this.oscLabel = el('span', 'osc-status-label', 'OSC status unavailable');
      this.oscLabel.dataset.testid = `${d.id === 'osc.out' ? 'osc-out-status' : 'osc-status'}-${o.moduleId}`;
      this.oscCount = el('span', 'osc-counter', d.id === 'osc.out' ? 'Sent: 0 · Dropped: 0' : 'Received: 0');
      this.oscCount.dataset.testid = `${d.id === 'osc.out' ? 'osc-out-count' : 'osc-received'}-${o.moduleId}`;
      this.oscDot = el('span', 'osc-activity-dot');
      this.oscDot.setAttribute('aria-hidden', 'true');
      const status = el('div', 'osc-status-row');
      status.append(this.oscDot, this.oscLabel);
      const edit = el('button', 'btn osc-edit', 'Edit…') as HTMLButtonElement;
      edit.type = 'button'; edit.dataset.testid = `${d.id === 'osc.out' ? 'osc-out-edit' : 'osc-edit'}-${o.moduleId}`;
      edit.addEventListener('click', () => o.onEditOsc?.());
      box.append(status, this.oscCount, edit);
      if (d.id === 'osc.out') {
        box.prepend(el('div', 'osc-help',
          'Sends to this computer (127.0.0.1) only · rows use channel 0 (FIRST)'));
      } else {
        const rowList = el('div', 'osc-quick-rows');
        rowList.style.cssText = 'display:grid;gap:3px;width:100%;';
        this.oscRows = Array.from({ length: 8 }, (_, i) => {
          const row = el('label', 'osc-quick-row');
          row.style.cssText = 'display:flex;justify-content:space-between;align-items:center;gap:4px;';
          const dot = el('span', 'osc-row-indicator');
          dot.dataset.testid = `osc-row-indicator-${o.moduleId}-row${i + 1}`;
          dot.setAttribute('role', 'img');
          dot.dataset.state = 'grey';
          const label = el('span', '', `Row ${i + 1}`);
          label.style.cssText = 'flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;';
          const kind = el('select', 'input-select') as HTMLSelectElement;
          kind.dataset.testid = `osc-quick-kind-${o.moduleId}-row${i + 1}`;
          for (const value of ['cv', 'gate', 'trigger'] as const) {
            const option = el('option', '', value === 'cv' ? 'CV' : value);
            option.value = value;
            kind.append(option);
          }
          kind.addEventListener('pointerdown', e => e.stopPropagation());
          kind.addEventListener('change', async () => {
            kind.disabled = true;
            try { await o.onOscKind?.(i, kind.value as OscRow['kind']); }
            finally { kind.disabled = false; this.refreshOscRows(); }
          });
          row.append(dot, label, kind);
          rowList.append(row);
          return { label, kind, dot };
        });
        box.append(rowList);
        const clamps = el('div', 'osc-clamp-hints');
        const hints = Array.from({ length: 8 }, (_, i) => {
          const hint = el('small', 'osc-clamp-hint');
          hint.dataset.testid = `osc-clamp-${o.moduleId}-row${i + 1}`;
          hint.hidden = true;
          clamps.append(hint);
          return hint;
        });
        clamps.hidden = true;
        box.append(clamps);
        const renderClamps = (t: Telemetry | null) => {
          const node = o.host.doc.modules.get(o.moduleId);
          const { config } = readOscConfig(node ? oscProjection(node) : undefined);
          let visible = false;
          config.rows.forEach((row, i) => {
            const raw = row.kind === 'cv' && row.enabled !== false
              ? readOscRaw(o.host.doc, t, o.moduleId, row).value : undefined;
            const hint = hints[i];
            const message = raw === undefined ? '' :
              raw < row.input_min ? `raw ${raw} < min ${row.input_min} (clamped)` :
              raw > row.input_max ? `raw ${raw} > max ${row.input_max} (clamped)` : '';
            if (hint.textContent !== message) hint.textContent = message;
            hint.hidden = !message;
            visible ||= !!message;
          });
          clamps.hidden = !visible;
        };
        this.oscClampOff = o.host.ticker.bind(o.moduleId, t => renderClamps(t));
        renderClamps(o.host.ticker.last);
      }
      this.body.append(box);
      this.setOscStatus(o.oscStatus?.());
    }
    this.mapLabels = new MapLabels(this.root, this.body, o.host, o.moduleId, d, () => { this.measure(); o.onPortsChanged?.(); });
    this.sigIns = ins;
    this.sigOuts = outs;
    // The rails set their own height in syncPorts (a collapsed rail is short), so the base only keeps two rows.
    this.baseMinHeight = HEADER_H + 2 * portMinPitch;
    if (o.host.editRoutes && ins.some(p => routePortFor(o.savedType, p.id))) {
      this.routeNote = el('div', 'route-note');
      this.routeNote.dataset.testid = `route-note-${o.moduleId}`;
      this.root.append(this.routeNote); // pinned to the card's bottom edge, between the rail controls
    }
    this.root.append(this.body);
    this.root.style.width = `${this.width}px`;
    this.syncPorts(false);
    this.refreshOscRows();

    if (d) {
      this.info = attachModuleInfo(this.root, slot, {
        connections: () => this.describeConnections(),
        modulated: () => this.describeModulated(),
      }, o.host.ticker, `module-info-${o.moduleId}`);
    }
    this.refreshHeader();
    this.refreshMacro();
    this.mapLabels.refresh();
  }

  /** Redraw the mapping labels; true when the card's height may have changed. */
  refreshMapLabels(): boolean { return this.mapLabels.refresh(); }

  /** Direct-input Monitor log: bounded snapshots from the engine; no inferred signal values. */
  private mountMonitorLog(): void {
    const id = this.o.moduleId;
    const wrap = el('section', 'monitor-log');
    wrap.dataset.testid = `monitor-log-${id}`;
    wrap.style.cssText = 'width:100%;min-width:0;box-sizing:border-box;padding:9px;border:1px solid var(--hair);font:11px var(--mono);';
    const head = el('div', 'monitor-log-head');
    head.style.cssText = 'display:flex;flex-wrap:wrap;justify-content:space-between;align-items:center;gap:6px;';
    const title = el('strong', '', 'Messages');
    const actions = el('div');
    actions.style.cssText = 'display:flex;gap:6px;';
    const pause = el('button', 'btn', 'Pause') as HTMLButtonElement;
    pause.type = 'button';
    pause.dataset.testid = `monitor-pause-${id}`;
    pause.setAttribute('aria-pressed', 'false');
    const clear = el('button', 'btn', 'Clear') as HTMLButtonElement;
    clear.type = 'button';
    clear.dataset.testid = `monitor-clear-${id}`;
    actions.append(pause, clear); head.append(title, actions);
    const list = el('div', 'monitor-lines');
    list.dataset.testid = `monitor-lines-${id}`;
    list.setAttribute('role', 'log');
    list.setAttribute('aria-label', 'Monitor messages, oldest first');
    list.style.cssText = 'height:138px;overflow-y:auto;overflow-wrap:anywhere;padding:7px 1px;';
    const note = el('small', '', 'direct OSC/MIDI only');
    note.style.cssText = 'display:block;color:var(--sub);';
    wrap.append(head, list, note);
    this.body.append(wrap);
    let paused = false, clearedAt = -Infinity, drawn: Telemetry | null = null;
    let seenGen: string | undefined;
    // The sidecar clears its ring and restarts entry timestamps at each graph commit.
    // A same-card edit can replan without remounting this card, so Clear is epoch-local.
    const syncEpoch = (t: Telemetry | null) => {
      if (t?.gen === undefined || t.gen === seenGen) return;
      seenGen = t.gen;
      clearedAt = -Infinity;
      drawn = null;
    };
    const render = (t: Telemetry | null, force = false) => {
      if (!t) return;
      syncEpoch(t);
      if (paused || (!force && t === drawn)) return;
      drawn = t;
      if (t.monitorAvailable !== true) {
        list.replaceChildren(el('span', '', 'not available'));
        return;
      }
      const entries = (t.monitor?.[id] ?? []).filter(x => Number.isFinite(x.t) && x.t > clearedAt).slice(-32);
      if (!entries.length) {
        list.replaceChildren(el('span', '', 'direct OSC/MIDI only'));
        return;
      }
      list.replaceChildren(...entries.map((entry, i) => {
        const address = entry.kind === 'osc' ? (entry.address ?? '?') : `note ${entry.note ?? '?'}`;
        const args = (entry.args ?? []).filter(Number.isFinite).slice(0, 4).join(', ');
        const line = el('div', 'monitor-line', `${entry.t.toFixed(2)}s · ${entry.kind.toUpperCase()} · ${address} · ${args}`);
        line.dataset.testid = `monitor-line-${id}-${i}`;
        line.style.cssText = 'padding:3px 0;border-bottom:1px solid var(--hair);';
        return line;
      }));
      list.scrollTop = list.scrollHeight;
    };
    pause.addEventListener('click', () => {
      paused = !paused;
      pause.textContent = paused ? 'Resume' : 'Pause';
      pause.setAttribute('aria-pressed', String(paused));
      if (!paused) render(this.o.host.ticker.last, true);
    });
    clear.addEventListener('click', () => {
      const current = this.o.host.ticker.last;
      syncEpoch(current);
      // The paused display is stale; Clear must use the latest ingress snapshot.
      const seen = current?.monitor?.[id] ?? [];
      if (seen.length) clearedAt = Math.max(clearedAt, seen[seen.length - 1].t);
      list.replaceChildren(el('span', '', 'direct OSC/MIDI only'));
      drawn = null;
    });
    this.monitorOff = this.o.host.ticker.bind(id, t => render(t));
    render(this.o.host.ticker.last);
  }

  /**
   * Read the card's natural height once (call after it is in the DOM, and
   * batch calls for many cards), then place the ports from it.
   */
  measure(): void {
    if (!this.root.isConnected) return;
    this.root.style.height = '';
    this.mapLabels.layout();
    this.height = Math.max(this.minHeight, Math.ceil(this.root.offsetHeight));
    this.root.style.height = `${this.height}px`;
    const bodyH = this.height - HEADER_H;
    this.anchors.clear();
    for (const dir of ['input', 'output'] as const) {
      const items = this.rail[dir];
      const grouped = dir === 'input' && this.railOpt('input').groups ? this.groupedRows(items, bodyH) : undefined;
      items.forEach((it, i) => {
        const y = grouped?.[i] ?? ((i + 1) * bodyH) / (items.length + 1);
        it.node.style.top = `${y}px`;
        if (it.ctl) return;
        this.anchors.set(it.param ? pkey(it.id) : key(dir, it.id), { x: dir === 'input' ? 0 : this.width, y: HEADER_H + y });
      });
    }
  }

  /* ---- rails: ports, parameter nodes, collapse --------------------------- */

  private groupEl(g: number): HTMLElement | null {
    return this.root.querySelector<HTMLElement>(`[data-rail-group="${g}"]`);
  }

  /** How many grouped strips show: the count parameter, or more when a later strip has a cable. */
  private groupsShown(groups: string[][]): number {
    const id = this.o.moduleId, doc = this.o.host.doc, param = this.railOpt('input').groupCount;
    const saved = param ? doc.param(id, param) ?? findParam(this.o.descriptor!, param)?.default : undefined;
    let n = Math.min(groups.length, Math.round(saved ?? groups.length));
    for (const c of doc.connections) {
      if (c.to.module === id) n = Math.max(n, groups.findIndex(g => g.includes(c.to.port)) + 1);
    }
    return n;
  }

  /** Input items of a module with grouped strips, strip by strip, then whatever belongs to none. */
  private groupedItems(groups: string[][]): RailItem[] {
    const params = this.paramNodes(), placed = new Set(groups.flat());
    const item = (id: string, group?: number): RailItem | undefined => {
      const port = this.sigIns.find(p => p.id === id);
      if (port) return { dir: 'input', id, group, node: this.portNode('input', port) };
      const param = params.find(p => p.id === id);
      return param && { dir: 'input', id, group, param: true, node: this.paramNode(param) };
    };
    const rest = [...this.sigIns, ...params].filter(p => !placed.has(p.id)).map(p => item(p.id));
    return [...groups.slice(0, this.groupsShown(groups)).flatMap((ids, g) => ids.map(id => item(id, g))), ...rest]
      .filter((x): x is RailItem => !!x);
  }

  /** Show each strip and make it tall enough for its nodes. */
  private sizeGroups(groups: string[][]): void {
    const shown = this.groupsShown(groups);
    groups.forEach((_, g) => {
      const node = this.groupEl(g);
      if (!node) return;
      node.style.display = g < shown ? '' : 'none';
      node.style.minHeight = `${Math.ceil(this.rail.input.filter(it => it.group === g).length * portMinPitch * GROUP_PITCH)}px`;
    });
  }

  /** Vertical place of each input: spread inside its strip; the rest share the space under the last strip. */
  private groupedRows(items: RailItem[], bodyH: number): number[] {
    const top = (node: HTMLElement) => {
      let y = 0;
      for (let n: HTMLElement | null = node; n && n !== this.body; n = n.offsetParent as HTMLElement | null) y += n.offsetTop;
      return y;
    };
    let below = 0;
    const spans = new Map<number, [number, number]>();
    for (const g of new Set(items.map(it => it.group))) {
      const node = g === undefined ? null : this.groupEl(g);
      if (!node) continue;
      const y = top(node);
      spans.set(g!, [y, node.offsetHeight]);
      below = Math.max(below, y + node.offsetHeight);
    }
    return items.map(it => {
      const mates = items.filter(o => o.group === it.group);
      const [y, h] = (it.group === undefined ? undefined : spans.get(it.group)) ?? [below, bodyH - below];
      return y + ((mates.indexOf(it) + 0.5) * h) / mates.length;
    });
  }

  private connected(dir: PortDirection, port: string): boolean {
    const id = this.o.moduleId;
    return this.o.host.doc.connections.some(c => dir === 'input'
      ? c.kind !== 'modulation' && c.to.module === id && c.to.port === port
      : c.from.module === id && c.from.port === port);
  }

  private railOpt(dir: PortDirection): RailOptions {
    return (this.o.override as { ports?: Partial<Record<PortDirection, RailOptions>> } | undefined)?.ports?.[dir] ?? {};
  }

  private uiMap<T>(name: string): Record<string, T> {
    const ui = this.o.host.doc.ui as Record<string, unknown>;
    const all = (ui[name] ?? {}) as Record<string, Record<string, T>>;
    return all[String(this.o.moduleId)] ?? {};
  }

  private setUi(name: string, k: string, v: unknown): void {
    const ui = this.o.host.doc.ui as Record<string, unknown>;
    const all = { ...((ui[name] ?? {}) as Record<string, Record<string, unknown>>) };
    all[String(this.o.moduleId)] = { ...(all[String(this.o.moduleId)] ?? {}), [k]: v };
    ui[name] = all;
  }

  /** How many ports a collapsed rail shows (patch `ui.portsShown`, else the override, else 4). */
  private shownCount(dir: PortDirection, total: number): number {
    const n = this.uiMap<number>('portsShown')[dir] ?? this.railOpt(dir).shown ?? SHOW_DEFAULT;
    return Math.max(1, Math.min(total, n));
  }

  /**
   * Parameter nodes (owner, 3.5 review): a few essential modulatable
   * parameters always have a node; any other parameter gets one the moment
   * something modulates it, and loses it when the last cable goes. A mapping
   * drawn as a label needs no node (`cablesDrawn` overrides that for all).
   */
  private paramNodes(): ModuleParam[] {
    const d = this.o.descriptor;
    if (!d) return [];
    const id = this.o.moduleId;
    const modulated = new Set(this.o.host.doc.connections
      .filter(c => c.kind === 'modulation' && c.to.module === id && (this.o.cablesDrawn?.() || this.o.host.doc.mappingView(c) === 'cable'))
      .map(c => c.to.port));
    const essential = new Set([...this.essentialParams(), ...this.extraParams().slice(0, this.paramsShown())]);
    return d.parameters.filter(p => p.modulatable && (essential.has(p.id) || modulated.has(p.id)));
  }

  /** The override's extra parameter nodes (`ports.input.params`): modulatable, not already essential. */
  private extraParams(): string[] {
    const d = this.o.descriptor;
    if (!d) return [];
    const essential = new Set(this.essentialParams());
    const ids = [...new Set(this.railOpt('input').params ?? [])];
    return ids.filter(id => !essential.has(id) && d.parameters.some(p => p.id === id && p.modulatable));
  }

  /** How many extra parameter nodes the + has revealed (patch `ui.paramsShown`, default 0). */
  private paramsShown(): number {
    const n = this.uiMap<number>('paramsShown').input ?? 0;
    return Math.max(0, Math.min(this.extraParams().length, n));
  }

  private essentialParams(): string[] {
    const ov = this.o.override as { modPorts?: string[] } | undefined;
    if (ov?.modPorts) return ov.modPorts;
    const d = this.o.descriptor!;
    const roles = this.panel?.layout.roles ?? {};
    return d.parameters
      .filter(p => p.modulatable && (roles[p.id] === 'hero' || roles[p.id] === 'primary'))
      .slice(0, 2).map(p => p.id);
  }

  /** Rebuild the rails from the patch. Returns true when a node appeared or went. */
  syncPorts(notify = true): boolean {
    const before = (['input', 'output'] as const).map(d => this.rail[d].map(r => (r.param ? 'p:' : '') + r.id).join(',')).join('|');
    const next: Record<PortDirection, RailItem[]> = { input: [], output: [] };
    const groups = this.o.descriptor ? this.railOpt('input').groups : undefined;
    for (const dir of ['input', 'output'] as const) {
      if (dir === 'input' && groups) { next.input = this.groupedItems(groups); continue; }
      const list = dir === 'input' ? this.sigIns : this.sigOuts;
      let shown = list;
      // Macros always shows its eight outputs, level with its eight knob inputs.
      const collapsible = list.length > COLLAPSE_AT && this.o.savedType !== 'essentials.macro';
      if (collapsible) shown = this.shownPorts(dir, this.shownCount(dir, list.length));
      for (const p of shown) next[dir].push({ dir, id: p.id, node: this.portNode(dir, p) });
      if (dir === 'input') {
        for (const p of this.paramNodes()) next.input.push({ dir, id: p.id, param: true, node: this.paramNode(p) });
        const extra = this.extraParams().length;
        if (extra) next.input.push({ dir, id: '__pctl', ctl: true, node: this.paramCtl(this.paramsShown(), extra) });
      }
      if (collapsible) next[dir].push({ dir, id: '__ctl', ctl: true, node: this.railCtl(dir, shown.length, list.length) });
    }
    for (const dir of ['input', 'output'] as const) for (const it of this.rail[dir]) it.node.remove();
    this.portEls.clear();
    this.eventPortList = null;
    for (const dir of ['input', 'output'] as const) {
      for (const it of next[dir]) {
        this.body.append(it.node);
        if (!it.ctl) this.portEls.set(it.param ? pkey(it.id) : key(dir, it.id), it.node);
      }
    }
    this.rail = next;
    if (groups) this.sizeGroups(groups);
    const rows = Math.max(groups ? 0 : next.input.length, next.output.length);
    this.minHeight = Math.max(this.baseMinHeight, HEADER_H + (rows + 1) * portMinPitch);
    this.root.style.minHeight = `${this.minHeight}px`;
    const after = (['input', 'output'] as const).map(d => this.rail[d].map(r => (r.param ? 'p:' : '') + r.id).join(',')).join('|');
    const changed = before !== after;
    if (changed) this.refreshRoutes(); // a newly revealed port's picker starts empty
    if (changed && notify && this.root.isConnected) { this.measure(); this.o.onPortsChanged?.(); }
    return changed;
  }

  /** The ports a collapsed rail shows at count `n`: the first `n` by priority, plus every connected port. */
  private shownPorts(dir: PortDirection, n: number): ModulePort[] {
    const list = dir === 'input' ? this.sigIns : this.sigOuts;
    const pri = this.railOpt(dir).priority ?? [];
    const ranked = [...list].sort((a, b) => rank(pri, a.id, list) - rank(pri, b.id, list));
    const keep = new Set(ranked.slice(0, n).map(p => p.id));
    return list.filter(p => keep.has(p.id) || this.connected(dir, p.id));
  }

  /**
   * Multi Out's input rail: + reveals the next input and routes it to the lowest free
   * device channel; − hides the last unconnected input and drops its route. One undoable edit.
   */
  private stepRoutedRail(next: number): void {
    const id = this.o.moduleId, doc = this.o.host.doc;
    const before = new Set(this.shownPorts('input', this.shownCount('input', this.sigIns.length)).map(p => p.id));
    const after = this.shownPorts('input', next);
    const used = new Set(doc.routes().map(r => r.bus_channel));
    const routes: { port: string; buses: number[] }[] = [];
    for (const p of after) {
      const port = routePortFor(this.o.savedType, p.id);
      if (before.has(p.id) || !port || doc.busesFor(id, port).length) continue;
      let bus = 0;
      while (bus < BUS_COUNT && used.has(bus)) ++bus;
      if (bus < BUS_COUNT) { used.add(bus); routes.push({ port, buses: [bus] }); }
    }
    const kept = new Set(after.map(p => p.id));
    for (const p of before) {
      const port = routePortFor(this.o.savedType, p);
      if (!kept.has(p) && port && doc.busesFor(id, port).length) routes.push({ port, buses: [] });
    }
    this.o.host.editRoutes!({ module: id, routes, portsShown: { dir: 'input', count: next } });
  }

  /** Device-channel picker for a routed input (Off, Output's 1+2, 1..16). */
  private routePick(p: ModulePort): HTMLSelectElement | undefined {
    const port = routePortFor(this.o.savedType, p.id);
    if (!port || !this.o.host.editRoutes) return undefined;
    const pick = el('select', 'route-pick') as HTMLSelectElement;
    pick.dataset.testid = `route-${this.o.moduleId}-${p.id}`;
    pick.setAttribute('aria-label', `${p.name}: device output channel`);
    // The port node starts a cable drag on pointerdown; the picker must not.
    pick.addEventListener('pointerdown', e => e.stopPropagation());
    pick.addEventListener('change', () => {
      const buses = pick.value === '' ? [] : pick.value.split(',').map(Number);
      this.o.host.editRoutes!({ module: this.o.moduleId, routes: [{ port, buses }] });
    });
    this.routePicks.set(p.id, pick);
    return pick;
  }

  /** Re-read each picker's routes and the opened channel count; mark routes the device can't play. */
  refreshRoutes(): void {
    if (!this.routePicks.size && !this.routeNote) return;
    const opened = this.o.host.outputChannels?.();
    const stereo = this.o.savedType === 'essentials.output';
    const open = this.o.host.openOutputChannels?.();
    let highest = -1; // highest routed bus on this card that the device has not opened
    for (const [input, pick] of this.routePicks) {
      const buses = this.o.host.doc.busesFor(this.o.moduleId, routePortFor(this.o.savedType, input)!);
      const value = buses.join(',');
      const silent = (b: number) => opened !== undefined && b >= opened;
      const options: [string, string][] = [['', 'Off']];
      if (stereo) options.push(['0,1', silent(1) ? '1+2 !' : '1+2']);
      for (let b = 0; b < BUS_COUNT; ++b) options.push([String(b), silent(b) ? `${b + 1} !` : String(b + 1)]);
      if (!options.some(([v]) => v === value)) options.splice(1, 0, [value, buses.map(b => b + 1).join('+')]);
      const sig = options.map(o => o.join('=')).join('|');
      if (pick.dataset.sig !== sig) {
        pick.replaceChildren(...options.map(([v, label]) => {
          const option = el('option', '', label) as HTMLOptionElement;
          option.value = v;
          return option;
        }));
        pick.dataset.sig = sig;
      }
      pick.value = value;
      const beyond = buses.filter(silent);
      for (const b of beyond) highest = Math.max(highest, b);
      pick.classList.toggle('beyond', beyond.length > 0);
      pick.title = beyond.length
        ? `Channel ${beyond.map(b => b + 1).join('+')} is past the ${opened} channels the device opened, so it is silent. `
          + `Open more channels${open ? ' with the card’s “open” button or' : ''} in Settings › Audio › Output channels.`
        : buses.length ? `Plays on device channel ${buses.map(b => b + 1).join('+')}.` : 'Not routed to the device.';
    }
    if (this.routeNote) {
      this.routeNote.textContent = opened === undefined ? 'Device channels: not open' : `Device channels: ${opened} open`;
      if (open && highest >= 0) {
        // One click opens enough channels for this card's highest silent route (the engine clamps to the device).
        const want = Math.min(BUS_COUNT, highest + 1);
        const button = el('button', 'route-open', `open ${want}`) as HTMLButtonElement;
        button.type = 'button';
        button.dataset.testid = `route-open-${this.o.moduleId}`;
        button.title = `Open more channels: ask the device for ${want} (it opens at most its own outputs).`;
        button.addEventListener('pointerdown', e => { e.stopPropagation(); open(want); });
        this.routeNote.append(' · ', button);
      }
    }
  }

  private portNode(dir: PortDirection, p: ModulePort): HTMLElement {
    const k = key(dir, p.id);
    const hit = this.nodePool.get(k);
    if (hit) return hit;
    const node = el('div', `port ${dir}`);
    node.dataset.module = String(this.o.moduleId);
    node.dataset.port = p.id;
    node.dataset.direction = dir;
    node.dataset.kind = p.kind;
    node.dataset.hint = String(p.hint);
    node.dataset.poly = String(p.poly);
    if (p.stereo_pair) node.dataset.stereo = p.stereo_pair;
    node.dataset.testid = `port-${this.o.moduleId}-${dir}-${p.id}`;
    node.title = `${dir === 'input' ? 'Input' : 'Output'}: ${p.name} · ${p.kind} / ${p.hint}`;
    const jack = el('span', 'port-jack');
    jack.style.setProperty('--hint', hintColor(String(p.hint)));
    jack.append(el('span', 'port-ring'), el('span', 'port-activity'));
    const label = this.railOpt(dir).assign === 'cc' ? this.ccLabel(p) : el('span', 'port-label', this.oscPortName(dir, p));
    if (this.o.savedType === 'osc.in' && dir === 'output')
      node.title = `Output: ${this.oscPortName(dir, p)} · ${p.kind} / ${p.hint}`;
    if (dir === 'input') node.append(jack, label); else node.append(label, jack);
    const pick = dir === 'input' ? this.routePick(p) : undefined;
    if (pick) { node.append(pick); node.classList.add('routed'); }
    this.nodePool.set(k, node);
    this.o.wirePort?.(node);
    return node;
  }

  /** A modulation input for a parameter: rust ring, lives on the left rail. */
  private paramNode(p: ModuleParam): HTMLElement {
    const k = pkey(p.id);
    const hit = this.nodePool.get(k);
    if (hit) return hit;
    const node = el('div', 'port input param');
    node.dataset.module = String(this.o.moduleId);
    node.dataset.port = p.id;
    node.dataset.param = p.id;
    node.dataset.direction = 'input';
    node.dataset.kind = 'param';
    node.dataset.testid = `param-port-${this.o.moduleId}-${p.id}`;
    node.title = `Modulation input: ${p.name}. Drag an output here, or right-click an output and choose Map.`;
    const jack = el('span', 'port-jack');
    jack.append(el('span', 'port-ring'), el('span', 'port-activity'));
    const short = this.o.override?.railLabels?.[p.id] ?? this.o.override?.short?.[p.id] ?? p.name;
    node.append(jack, el('span', 'port-label', short));
    this.nodePool.set(k, node);
    this.o.wirePort?.(node);
    return node;
  }

  /** + / − under a collapsed rail, with the count. */
  private railCtl(dir: PortDirection, shown: number, total: number): HTMLElement {
    const k = `ctl:${dir}`;
    let node = this.nodePool.get(k);
    if (!node) {
      node = el('div', `port-ctl ${dir}`);
      const less = el('button', 'pc-btn', '−');
      const more = el('button', 'pc-btn', '+');
      less.dataset.testid = `ports-less-${this.o.moduleId}-${dir}`;
      more.dataset.testid = `ports-more-${this.o.moduleId}-${dir}`;
      less.title = 'Show fewer ports'; more.title = 'Show more ports';
      const count = el('span', 'pc-count');
      node.append(less, count, more);
      const step = (d: number) => {
        const list = dir === 'input' ? this.sigIns : this.sigOuts;
        const current = this.shownCount(dir, list.length);
        const next = Math.max(1, Math.min(list.length, current + d));
        if (dir === 'input' && this.o.savedType === 'essentials.multi_output' && this.o.host.editRoutes) {
          if (next !== current) this.stepRoutedRail(next);
          return;
        }
        this.setUi('portsShown', dir, next);
        this.syncPorts();
      };
      less.addEventListener('pointerdown', e => { e.stopPropagation(); step(-1); });
      more.addEventListener('pointerdown', e => { e.stopPropagation(); step(1); });
      this.nodePool.set(k, node);
    }
    node.querySelector('.pc-count')!.textContent = `${shown}/${total}`;
    return node;
  }

  /** + / − under the parameter nodes: reveal or hide the override's extra parameter nodes. */
  private paramCtl(shown: number, total: number): HTMLElement {
    const k = 'ctl:params';
    let node = this.nodePool.get(k);
    if (!node) {
      node = el('div', 'port-ctl input params');
      const less = el('button', 'pc-btn', '−');
      const more = el('button', 'pc-btn', '+');
      less.dataset.testid = `params-less-${this.o.moduleId}`;
      more.dataset.testid = `params-more-${this.o.moduleId}`;
      less.title = 'Hide a parameter input'; more.title = 'Show another parameter input';
      less.setAttribute('aria-label', less.title); more.setAttribute('aria-label', more.title);
      const count = el('span', 'pc-count');
      node.append(less, count, more);
      const step = (d: number) => {
        this.setUi('paramsShown', 'input', Math.max(0, Math.min(this.extraParams().length, this.paramsShown() + d)));
        this.syncPorts();
      };
      less.addEventListener('pointerdown', e => { e.stopPropagation(); step(-1); });
      more.addEventListener('pointerdown', e => { e.stopPropagation(); step(1); });
      this.nodePool.set(k, node);
    }
    node.querySelector('.pc-count')!.textContent = `${shown}/${total}`;
    (node.firstElementChild as HTMLButtonElement).disabled = shown === 0;
    (node.lastElementChild as HTMLButtonElement).disabled = shown === total;
    return node;
  }

  /** `CC 74` label you can click and type into (stored in patch `ui.ccMap`). */
  private ccLabel(p: ModulePort): HTMLElement {
    const lab = el('span', 'port-label cc-label');
    const def = Number(p.id.replace(/\D/g, '')) || 1;
    const show = () => { lab.textContent = `CC ${this.uiMap<number>('ccMap')[p.id] ?? def}`; };
    lab.dataset.port = p.id;
    show();
    lab.title = 'Click to type the CC number';
    lab.addEventListener('pointerdown', e => {
      e.stopPropagation(); e.preventDefault();
      const inp = el('input', 'cc-input') as HTMLInputElement;
      inp.type = 'number'; inp.min = '0'; inp.max = '127';
      inp.value = String(this.uiMap<number>('ccMap')[p.id] ?? def);
      lab.replaceChildren(inp);
      inp.focus(); inp.select();
      const done = (ok: boolean) => {
        const n = Math.round(Number(inp.value));
        if (ok && Number.isFinite(n) && n >= 0 && n <= 127) this.setUi('ccMap', p.id, n);
        show();
      };
      inp.addEventListener('keydown', ev => { if (ev.key === 'Enter') done(true); if (ev.key === 'Escape') done(false); ev.stopPropagation(); });
      inp.addEventListener('blur', () => done(true));
      inp.addEventListener('pointerdown', ev => ev.stopPropagation());
    });
    return lab;
  }

  private oscPortName(dir: PortDirection, p: ModulePort): string {
    if (this.o.savedType !== 'osc.in' || dir !== 'output') return p.name;
    const match = /^row([1-8])$/.exec(p.id);
    const node = this.o.host.doc.modules.get(this.o.moduleId);
    if (!match || !node) return p.name;
    return readOscConfig(oscProjection(node)).config.rows[Number(match[1]) - 1].label || p.name;
  }

  /** Refresh cached port nodes as well as the quick row list after save/undo/refusal. */
  refreshOscRows(): void {
    if (this.o.savedType !== 'osc.in') return;
    const node = this.o.host.doc.modules.get(this.o.moduleId);
    if (!node) return;
    const rows = readOscConfig(oscProjection(node)).config.rows;
    this.oscRows.forEach(({ label, kind }, i) => {
      label.textContent = rows[i].label || `Row ${i + 1}`;
      label.title = label.textContent;
      kind.setAttribute('aria-label', `${label.textContent} kind`);
      kind.value = rows[i].kind;
    });
    this.refreshOscIndicators(this.o.oscStatus?.()?.routes?.find(r => r.module === String(this.o.moduleId)));
    for (const p of this.sigOuts) {
      const port = this.nodePool.get(key('output', p.id));
      if (!port) continue;
      const name = this.oscPortName('output', p);
      const label = port.querySelector('.port-label');
      if (label) label.textContent = name;
      port.title = `Output: ${name} · ${p.kind} / ${p.hint}`;
    }
  }

  /** Re-read the `CC n` labels after a Learn (or undo) changed `ui.ccMap`. */
  refreshCcLabels(): void {
    const map = this.uiMap<number>('ccMap');
    for (const lab of this.root.querySelectorAll<HTMLElement>('.cc-label')) {
      if (lab.querySelector('input')) continue;
      const port = lab.dataset.port ?? '';
      lab.textContent = `CC ${map[port] ?? (Number(port.replace(/\D/g, '')) || 1)}`;
    }
  }

  /** Reconstruct a missing module's ports from the cables that reference it. */
  private reconstructPorts(dir: PortDirection): ModulePort[] {
    const id = this.o.moduleId;
    const names = new Set<string>();
    for (const c of this.o.host.doc.connections) {
      if (dir === 'input' && c.to.module === id && c.kind !== 'modulation') names.add(c.to.port);
      if (dir === 'output' && c.from.module === id) names.add(c.from.port);
    }
    return [...names].map(n => ({
      id: n, name: n, direction: dir, kind: 'signal' as const,
      hint: 'audio', poly: 'poly', stereo_pair: null,
    }));
  }

  private buildMissingCore(): HTMLElement {
    const core = el('div', 'panel-core missing-core');
    core.append(el('div', 'missing-note',
      this.o.savedType === 'osc.out' && window.wirescape?.web
        ? 'Desktop and Pi only. OSC Out is unavailable on Web; its patch data is preserved.'
        : 'This module type is not in the catalogue. Its ports and values are kept exactly as saved.'));
    const m = this.o.host.doc.modules.get(this.o.moduleId);
    const params = Object.entries(m?.parameters ?? {});
    if (params.length) {
      const list = el('div', 'missing-params');
      for (const [k, v] of params) {
        const row = el('div', 'control-number static');
        row.append(el('div', 'control-label', k), el('div', 'control-readout', String(v)));
        list.append(row);
      }
      core.append(list);
    }
    return core;
  }

  anchor(dir: PortDirection, port: string): PortAnchor | undefined {
    return this.anchors.get(key(dir, port));
  }
  /** Card-local anchor of a parameter's modulation node, if it is on the rail. */
  paramAnchor(param: string): PortAnchor | undefined {
    return this.anchors.get(pkey(param));
  }
  /** Parameter nodes and knobs that a mapping gesture can target. */
  paramEl(param: string): HTMLElement | undefined { return this.portEls.get(pkey(param)); }
  portEl(dir: PortDirection, port: string): HTMLElement | undefined {
    return this.portEls.get(key(dir, port));
  }
  allPorts(): HTMLElement[] { return [...this.portEls.values()] }
  private eventPortList: { port: string; key: string }[] | null = null;
  /** Event outputs with their telemetry keys, kept until the rails change: the activity pass reads them per frame. */
  eventOutputs(): { port: string; key: string }[] {
    return this.eventPortList ??= [...this.portEls.values()]
      .filter(p => p.dataset.kind === 'event' && p.dataset.direction === 'output')
      .map(p => ({ port: p.dataset.port!, key: `${this.o.moduleId}:${p.dataset.port}` }));
  }

  /** One-shot port pulse (event, DESIGN §8: 380 ms, scale 1→2.4, opacity .9→0). */
  pulsePort(dir: PortDirection, port: string): void {
    const ring = (this.portEls.get(key(dir, port)) ?? (dir === 'input' ? this.portEls.get(pkey(port)) : undefined))
      ?.querySelector<HTMLElement>('.port-ring');
    if (!ring || motionOff()) return;
    ring.getAnimations().forEach(a => a.cancel());
    ring.animate([{ transform: 'scale(1)', opacity: 0.9 }, { transform: 'scale(2.4)', opacity: 0 }],
      { duration: 380, easing: 'cubic-bezier(.2,.7,.3,1)' });
  }

  refreshHeader(): void {
    const label = this.o.host.doc.label(this.o.moduleId);
    const d = this.o.descriptor;
    // A name that only repeats the code ("VCF  VCF") gives way to the category ("VCF  Filter").
    const code = d ? moduleCode(d.id, this.o.override?.code) : '';
    const macro = this.o.savedType === 'essentials.macro' ? macroNames(this.o.host.doc.view(), this.o.moduleId) : undefined;
    const base = macro ? macro.title : d ? (d.name.toUpperCase() === code ? d.category : d.name) : this.o.savedType;
    this.titleEl.textContent = label ?? base;
    this.titleEl.title = label ? `${label} — ${base} · double-click to rename` : 'Double-click to rename';
    this.titleEl.dataset.testid = `module-title-${this.o.moduleId}`;
  }

  /** Macros: page title, knob numbers (9-16 on the second page) and the mapping text under each knob. */
  refreshMacro(): void {
    if (this.o.savedType !== 'essentials.macro') return;
    const { first } = macroNames(this.o.host.doc.view(), this.o.moduleId);
    for (const port of this.nodePool.values()) {
      const row = /(knob|out)([1-8])$/.exec(port.dataset.port ?? '');
      const label = row && port.querySelector('.port-label');
      if (!row || !label) continue;
      const name = `${row[1] === 'out' ? 'Out' : 'Knob'} ${first + Number(row[2]) - 1}`;
      label.textContent = name;
      port.title = row[1] === 'out' ? `Output: ${name}` : `Modulation input: ${name}. Drag an output here, or right-click an output and choose Map.`;
    }
    this.refreshHeader();
    this.panel?.refresh();
  }

  private refreshOscIndicators(route?: NonNullable<OscStatus['routes']>[number]): void {
    const node = this.o.host.doc.modules.get(this.o.moduleId);
    if (!node) return;
    const rows = readOscConfig(oscProjection(node)).config.rows;
    this.oscRows.forEach((view, i) => {
      const row = rows[i], activity = route?.rows?.[i];
      const state = route?.state === 'port-busy' || route?.state === 'lan-not-confirmed' ? 'red' :
        route?.state === 'disabled' || row.enabled === false || !activity || !activity.received || activity.ageMs === null ? 'grey' :
        row.timeout_ms > 0 && activity.ageMs > row.timeout_ms ? 'amber' : 'green';
      const advanced = activity !== undefined && view.received !== undefined && activity.received > view.received;
      const reset = activity === undefined || (view.received !== undefined && activity.received < view.received);
      if (state !== 'green' || reset || advanced) view.dot.getAnimations().forEach(a => a.cancel());
      view.dot.dataset.state = state;
      const description = state === 'red' ? 'Route unavailable or LAN unconfirmed' :
        state === 'grey' ? 'Disabled or no received messages' : state === 'amber' ? 'Timed out' : 'Receiving';
      view.dot.title = description;
      view.dot.setAttribute('aria-label', `${row.label || `Row ${i + 1}`}: ${description}`);
      if (state === 'green' && advanced && !motionOff()) {
        view.dot.animate([{ filter: 'brightness(1.8)', transform: 'scale(1.35)' },
          { filter: 'brightness(1)', transform: 'scale(1)' }], { duration: 250, easing: 'ease-out' });
      }
      view.received = activity?.received;
    });
  }

  /** Actual route counters are per-module, not the global OSC aggregate. */
  setOscStatus(osc?: OscStatus): void {
    if (!this.oscLabel || !this.oscCount || !this.oscDot) return;
    if (this.o.savedType === 'osc.out') {
      const route = osc?.out?.find(r => r.module === String(this.o.moduleId));
      this.oscLabel.textContent = !route ? 'OSC Out sender unavailable' :
        route.state === 'sending' ? `Sending to ${this.oscOutHost()}:${route.port}` :
        route.state === 'disabled' ? 'OSC Out disabled' :
        route.state === 'lan-refused' ? `LAN refused · ${this.oscOutHost()}:${route.port}` :
        `OSC Out error: ${route.last_error ?? 'unknown'}`;
      this.oscCount.textContent = `Sent: ${route?.sent ?? 0} · Dropped: ${route?.dropped ?? 0}`;
      this.oscDot.classList.toggle('listening', route?.state === 'sending');
      return;
    }
    const route = osc?.routes?.find(r => r.module === String(this.o.moduleId));
    const node = this.o.host.doc.modules.get(this.o.moduleId);
    const rows = node ? oscProjection(node).rows : undefined;
    const off = Array.isArray(rows) ? rows.slice(0, 8)
      .filter(r => (r as { enabled?: unknown } | null)?.enabled === false).length : 0;
    const active = ` · ${8 - off} of 8 rows active`;
    this.oscLabel.textContent = !route ? 'OSC host unavailable' :
      route.state === 'disabled' ? 'All rows off · not listening' :
      route.state === 'port-busy' ? `Port busy · ${route.port}${active}` :
      route.state === 'lan-not-confirmed' ? `LAN not confirmed · 127.0.0.1:${route.port}${active}` :
      route.state === 'listening' ? `Listening on ${route.bind}:${route.port}${active}` :
      `OSC: ${String(route.state)}`;
    this.oscCount.textContent = `Received: ${route?.received ?? 0}`;
    if (route && this.oscLastReceived !== undefined && route.received > this.oscLastReceived && !motionOff()) {
      this.oscDot.animate([{ opacity: 1, transform: 'scale(1.6)' },
        { opacity: 0.25, transform: 'scale(1)' }], { duration: 400, easing: 'ease-out' });
    }
    this.oscDot.classList.toggle('listening', route?.state === 'listening');
    this.oscLastReceived = route?.received;
    this.refreshOscIndicators(route);
  }

  /** Authored OSC Out destination, shown only when valid (v2 host); else loopback. */
  private oscOutHost(): string {
    const cfg = this.o.host.doc.modules.get(this.o.moduleId)?.config as Record<string, unknown> | undefined;
    return cfg?.version === 2 && typeof cfg.host === 'string' ? cfg.host : '127.0.0.1';
  }

  /** Poly badge shows the voice count when the module is polyphonic. */
  setPolyVoices(n: number | null): void {
    if (n === null || n <= 1) { this.polyBadge.style.display = 'none'; return; }
    this.polyBadge.style.display = '';
    this.polyBadge.textContent = `${n}v`;
    this.polyBadge.title = `Runs polyphonically, ${n} voices`;
  }

  /** Readouts for a missing module, kept in step with the saved values. */
  refreshMissing(): void {
    if (!this.missing) return;
    const m = this.o.host.doc.modules.get(this.o.moduleId);
    const rows = [...this.root.querySelectorAll<HTMLElement>('.missing-params .control-number')];
    const params = Object.entries(m?.parameters ?? {});
    rows.forEach((row, i) => {
      const v = params[i]?.[1];
      if (v !== undefined) row.querySelector('.control-readout')!.textContent = String(v);
    });
  }

  // ---- module info (i in the header) -----------------------------------

  private nameOf(id: number): string {
    const h = this.o.host;
    const m = h.doc.modules.get(id);
    return h.doc.label(id) ?? (m ? moduleCode(m.module) : '?') + ` ${id}`;
  }

  private describeConnections(): string[] {
    const h = this.o.host, id = this.o.moduleId, d = this.o.descriptor!;
    const out: string[] = [];
    for (const c of h.doc.connections) {
      if (c.kind === 'modulation') continue;
      if (c.to.module === id) {
        const src = h.doc.modules.get(c.from.module);
        const sd = src && h.registry.get(src.module);
        const sp = sd ? findPort(sd, 'output', c.from.port)?.name ?? c.from.port : c.from.port;
        out.push(`${(findPort(d, 'input', c.to.port)?.name ?? c.to.port).toUpperCase()} ← ${this.nameOf(c.from.module)} · ${sp}`);
      } else if (c.from.module === id) {
        const dst = h.doc.modules.get(c.to.module);
        const dd = dst && h.registry.get(dst.module);
        const dp = dd ? findPort(dd, 'input', c.to.port)?.name ?? c.to.port : c.to.port;
        out.push(`${(findPort(d, 'output', c.from.port)?.name ?? c.from.port).toUpperCase()} → ${this.nameOf(c.to.module)} · ${dp}`);
      }
    }
    return out.length ? out : ['no connections'];
  }

  private describeModulated(): { param: string; sources: string; live(): string }[] {
    const h = this.o.host, id = this.o.moduleId, d = this.o.descriptor!;
    const byParam = new Map<string, string[]>();
    for (const c of h.doc.connections) {
      if (c.kind !== 'modulation' || c.to.module !== id) continue;
      const list = byParam.get(c.to.port) ?? [];
      list.push(this.nameOf(c.from.module));
      byParam.set(c.to.port, list);
    }
    return [...byParam].map(([pid, srcs]) => {
      const p = findParam(d, pid);
      return {
        param: (p?.name ?? pid).toUpperCase(),
        sources: srcs.join(' + '),
        live: () => {
          const v = h.ticker.last?.effective[id]?.[pid] ?? h.doc.param(id, pid) ?? p?.default ?? 0;
          if (!p) return String(v);
          const f = formatValue(p, v);
          return `→ ${f.unit === '%' ? f.text + '%' : f.text + (f.unit ? ' ' + f.unit : '')}`;
        },
      };
    });
  }

  destroy(): void { this.mapLabels.destroy(); this.monitorOff?.(); this.oscClampOff?.(); this.info?.destroy(); this.panel?.destroy(); this.root.remove(); }

  static describeValue = formatValue;
}

const key = (dir: PortDirection, port: string) => `${dir}:${port}`;
const pkey = (param: string) => `param:${param}`;
const rank = (pri: string[], id: string, list: ModulePort[]) => {
  const i = pri.indexOf(id);
  return i >= 0 ? i - 1000 : list.findIndex(p => p.id === id);
};
