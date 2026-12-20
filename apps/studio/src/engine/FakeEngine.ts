// SPDX-License-Identifier: GPL-3.0-only
import type {
  EngineClient, DataAuthoring, OscStatus, Telemetry, SystemStatus, Device, EngineError, MonitorEntry, UnavailableAudioDriver,
  UnappliedParameter, ControllerEvent, ControllerStreamSetting,
} from './EngineClient';
import { EngineRefusal, readoutWatch, type TransportCommand } from './EngineClient';
import type { PatchV2, Connection } from '../patch/types';
import { ioObject, mergeSlotValue, ioRows, oscProjection, ioConstruction } from '../patch/ioProjection';
import type { ModuleRegistry } from '../modules/registry';
import { findParam, findPort, normToValue, valueToNorm } from '../modules/registry';
import { hzToMidi } from '../modules/musicalPitch';
import { fakeMacroDescriptor } from './fakeMacro';

const TICK_HZ = 30;

interface Node { id: number; type: string; params: Record<string, number>; ccRows?: Record<string, unknown>[] }
interface Voice { note: number; velocity: number; on: boolean; since: number; level: number; stage: 'a' | 'd' | 's' | 'r' | 'off' }

export interface DebugSwitches {
  unplugAudio: boolean;
  extraMidiDevice: boolean;
  cpuSpike: boolean;
  dropouts: boolean;
  refuseEdits: boolean;
  /** Fake a stream of incoming OSC messages while OSC is on. */
  oscTraffic: boolean;
}

/**
 * The fake engine.
 *
 * It keeps its own copy of the graph, runs a 30 Hz clock and computes
 * believable numbers for everything the UI draws. It makes no sound, and it
 * is the only place in the app where a value is invented.
 */
export class FakeEngine implements EngineClient {
  /** Simulated hello capability; Web preview cannot host OSC Out. */
  readonly capabilities: string[];
  /** TR1h host transport (0008): bpm 20..300, stop freezes the beat. */
  private transport = { bpm: 120, playing: true, beat: 0 };
  private nodes = new Map<number, Node>();
  private conns: Connection[] = [];
  private document: PatchV2 | null = null;
  private unappliedCbs = new Set<(items: UnappliedParameter[]) => void>();
  private nextUnapplied: { moduleId: number; paramId: string }[] = [];
  lastApplyResult?: { path: 'live'; replaced: number[]; unapplied: { moduleId: number; paramId: string }[] };
  private voices: Voice[] = [];
  private lastNote: number | null = null;
  private telemetryCbs = new Set<(t: Telemetry) => void>();
  private statusCbs = new Set<(s: SystemStatus) => void>();
  private timer: number | undefined;
  private tick = 0;
  private graphGeneration = 0;
  private t0 = performance.now();
  private time = 0;
  /** Effective values for this simulation tick only (meter and signal estimates). */
  private currentEffective = new Map<string, number>();
  private phases = new Map<number, number>();
  private randomHold = new Map<number, { value: number; target: number; last: number }>();
  private clockEdge = new Map<number, number>();
  private seqStep = new Map<number, number>();
  private meterPeak = new Map<number, [number, number]>();
  private scopePhase = 0;
  private eventActivity = new Map<string, number>();
  private monitorEntries: Record<number, MonitorEntry[]> = {};
  monitorAvailable = true; // Test hook: an engine lacking telemetry.monitor must not invent a log.

  debug: DebugSwitches = {
    unplugAudio: false, extraMidiDevice: false, cpuSpike: false,
    dropouts: false, refuseEdits: false, oscTraffic: true,
  };
  private osc: OscStatus = { enabled: false, port: 9000, allowNetwork: false, recent: [] };
  /** Legacy FakeEngine settings are independent of authored osc.in routes. */
  private legacyOsc = { enabled: false, port: 9000, allowNetwork: false };

  private learnSequence = 0;
  private status: SystemStatus = {
    audio: {
      state: 'starting', deviceId: 'hw:0', deviceName: 'Built-in Audio',
      sampleRate: 48000, bufferFrames: 256, latencyMs: 0, cpuPercent: 4, dropouts: 0,
    },
    midi: { devices: [], activity: {} },
  };

  /** Optional test fixture for installed ASIO drivers that could not initialize. */
  unavailableDrivers?: UnavailableAudioDriver[];
  private readonly audioDevices: Device[] = [
    { id: 'hw:0', name: 'Built-in Audio', kind: 'audio', sampleRates: [44100, 48000] },
    { id: 'usb:1', name: 'Scarlett 2i2 USB', kind: 'audio', sampleRates: [44100, 48000, 96000] },
  ];
  private midiDevices: Device[] = [
    { id: 'Arturia KeyStep|midi:0', name: 'Arturia KeyStep', system_name: 'midi:0', kind: 'midi', enabled: true },
    { id: 'Launchpad Mini|midi:1', name: 'Launchpad Mini', system_name: 'midi:1', kind: 'midi', enabled: true },
  ];

  constructor(private readonly registry: ModuleRegistry) {
    // Never insert a simulated descriptor into an actual engine catalogue.
    if (!window.wirescape && !registry.has('essentials.macro'))
      registry.replace([...registry.all, fakeMacroDescriptor()]);
    // Browser Web mode cannot host UDP or advertise the osc.out capability.
    this.capabilities = window.wirescape?.web ? [] : ['osc.out', 'applyGraph', 'transport', 'controllerStream', 'telemetry.readouts', 'outputChannels', 'outputGain'];
    this.status.midi.devices = this.midiDevices.map(d => ({ ...d }));
    this.recomputeLatency();
  }

  // ---- lifecycle --------------------------------------------------------

  /**
   * Test hooks for module readouts (0029 §5): values a fake module "publishes", and every
   * `subscribeReadouts` list received. Only subscribed modules' values are pushed.
   */
  readoutValues: Record<number, Record<string, number>> = {};
  readonly readoutSubscriptions: number[][] = [];
  private readoutOff?: () => void;

  start(): void {
    if (this.timer !== undefined) return;
    this.readoutOff ??= readoutWatch.onChange(ids => {
      if (this.capabilities.includes('telemetry.readouts')) this.readoutSubscriptions.push([...ids]);
    });
    this.t0 = performance.now();
    this.timer = window.setInterval(() => this.step(), 1000 / TICK_HZ);
    // The real engine auto-starts audio at launch; imitate the short delay.
    window.setTimeout(() => {
      this.status.audio.state = this.debug.unplugAudio ? 'no-device' : 'running';
      this.pushStatus();
    }, 420);
    this.pushStatus();
  }

  stop(): void {
    this.readoutOff?.(); this.readoutOff = undefined;
    if (this.timer !== undefined) { clearInterval(this.timer); this.timer = undefined; }
  }

  // ---- EngineClient: the patch -----------------------------------------

  /** The fake never plays a Groove pattern, so every Groove is truthfully stopped. */
  canApplyGroove(_moduleId: number): boolean { return true; }

  /** Test hook: the next N restarts reject, as when the engine does not come back. */
  restartFailures = 0;

  /** Keeps the loaded graph; drops voices and cycles audio status. */
  async restartEngine(): Promise<void> {
    if (this.restartFailures > 0) { this.restartFailures--; throw new Error('Engine did not come back.'); }
    this.voices = []; this.lastNote = null;
    this.status.audio.state = 'starting'; this.pushStatus();
    await new Promise<void>(r => window.setTimeout(r, 50));
    this.status.audio.state = this.debug.unplugAudio ? 'no-device' : 'running';
    this.pushStatus();
  }

  async loadGraph(patch: PatchV2): Promise<void> {
    this.document = structuredClone(patch);
    this.lastApplyResult = undefined;
    this.graphGeneration++;
    this.nodes.clear(); this.conns = []; this.voices = []; this.lastNote = null;
    this.phases.clear(); this.randomHold.clear(); this.seqStep.clear();
    this.currentEffective.clear(); this.meterPeak.clear(); this.eventActivity.clear();
    this.monitorEntries = {}; // New graph generation has no previous Monitor events.
    // 0008 decision 5: loadGraph takes the document's transport and starts at beat 0 (absent = 120, playing).
    const ts = (patch.settings as { transport?: { bpm?: number; playing?: boolean } } | undefined)?.transport;
    this.transport = { bpm: typeof ts?.bpm === 'number' ? ts.bpm : 120, playing: ts?.playing !== false, beat: 0 };
    for (const m of patch.modules) {
      const rows = ioRows(m, 'mapping');
      this.nodes.set(m.id, { id: m.id, type: m.module, params: { ...(m.parameters ?? {}) },
        ...(m.module === 'midi.cc_to_cv' ? { ccRows: (rows as Record<string, unknown>[]).map(r => ({ ...r })) } : {}) });
    }
    for (const c of patch.connections) {
      try { this.validateConnection(c); this.conns.push({ ...c }); }
      catch { /* a patch may legitimately carry cables this engine won't model */ }
    }
    this.refreshGraphStatus(patch);
  }

  /** Rebuild OSC/status projections without resetting any retained DSP state. */
  private refreshGraphStatus(patch: PatchV2, notify = true): void {
    const oscModules = patch.modules.filter(m => m.module === 'osc.in');
    this.osc.routes = oscModules.map(m => {
      const cfg = oscProjection(m);
      const port = typeof cfg.port === 'number' ? cfg.port : 9000;
      // Mirrors the sidecar (#612): eight explicitly disabled rows bind nothing.
      const rows = Array.isArray(cfg.rows) ? cfg.rows : [];
      const cleared = rows.filter(r => (r as { enabled?: unknown } | null)?.enabled === false).length >= 8;
      return {
        module: String(m.id), port, bind: '127.0.0.1',
        state: cleared ? 'disabled' as const : cfg.lan === true ? 'lan-not-confirmed' as const : 'listening' as const,
        received: 0, dropped: 0,
      };
    });
    this.osc.out = patch.modules.filter(m => m.module === 'osc.out').map(m => {
      const cfg = oscProjection(m);
      const rows = Array.isArray(cfg.rows) ? cfg.rows : [];
      const allOff = rows.length >= 8 && rows.slice(0, 8)
        .every(r => (r as { enabled?: unknown } | null)?.enabled === false);
      const notes = cfg.notes && typeof cfg.notes === 'object' && !Array.isArray(cfg.notes)
        ? cfg.notes as Record<string, unknown> : {};
      return { module: String(m.id), port: typeof cfg.port === 'number' ? cfg.port : 9001,
        state: (allOff && notes.enabled !== true ? 'disabled' : 'sending') as 'disabled' | 'sending',
        sent: 0, dropped: 0 };
    });
    this.osc.enabled = this.osc.routes.some(r => r.state !== 'disabled') || this.legacyOsc.enabled;
    this.osc.bind = '127.0.0.1';
    this.osc.lan = false;
    this.osc.port = this.osc.routes[0]?.port ?? this.legacyOsc.port;
    this.osc.allowNetwork = this.legacyOsc.allowNetwork;
    if (notify) this.pushStatus();
  }


  onUnapplied(cb: (items: UnappliedParameter[]) => void): () => void {
    this.unappliedCbs.add(cb); return () => this.unappliedCbs.delete(cb);
  }
  /** Last acknowledged graph for A101 recovery, not the optimistic editor. */
  confirmedDocument(): PatchV2 | null {
    return this.document ? structuredClone(this.document) : null;
  }

  /** Test hook: simulate an exhausted native parameter-event queue. */
  setNextUnapplied(items: { moduleId: number; paramId: string }[]): void {
    this.nextUnapplied = items.map(item => ({ ...item }));
  }

  private sameConfig(left: unknown, right: unknown): boolean {
    // Canonical execution values, not authoring object key insertion order.
    const normal = (v: unknown): unknown => {
      if (Array.isArray(v)) return v.map(normal);
      if (v && typeof v === 'object')
        return Object.fromEntries(Object.entries(v).sort(([a], [b]) => a.localeCompare(b))
          .map(([key, value]) => [key, normal(value)]));
      return v;
    };
    return JSON.stringify(normal(left ?? {})) === JSON.stringify(normal(right ?? {}));
  }

  async applyGraph(patch: PatchV2): Promise<void> {
    // Browser preview stays on the original full-load path.
    if (!this.capabilities.includes('applyGraph') || !this.document) return this.loadGraph(patch);
    this.guardRefusal(); // Refused replans leave generation, graph and document untouched.
    const oldModules = new Map(this.document.modules.map(module => [module.id, module]));
    const nextNodes = new Map<number, Node>();
    const retained = new Set<number>();
    const replaced: number[] = [];
    const nextDocument = structuredClone(patch);
    for (const module of nextDocument.modules) {
      const old = oldModules.get(module.id);
      // E1a treats OSC Out's staged bus pointer as execution config:
      // every structural replan replaces that instance even with identical JSON.
      const sameConfig = old?.module === module.module && module.module !== 'osc.out' &&
        this.sameConfig(old && ioConstruction(old), ioConstruction(module));
      const existing = this.nodes.get(module.id);
      if (sameConfig && existing) {
        retained.add(module.id);
        // Keep all simulated time/phase/tail state; new document.state is ignored.
        nextNodes.set(module.id, { ...existing, params: { ...(module.parameters ?? {}) },
          ...(module.module === 'midi.cc_to_cv' ? { ccRows: ioRows(module, 'mapping') } : {}) });
      } else {
        if (old) replaced.push(module.id);
        const rows = ioRows(module, 'mapping');
        nextNodes.set(module.id, { id: module.id, type: module.module,
          params: { ...(module.parameters ?? {}) },
          ...(module.module === 'midi.cc_to_cv'
            ? { ccRows: structuredClone(rows as Record<string, unknown>[]) } : {}) });
      }
    }
    const unapplied: UnappliedParameter[] = [];
    const blocked = this.nextUnapplied;
    this.nextUnapplied = [];
    for (const item of blocked) {
      if (!retained.has(item.moduleId)) continue;
      const old = this.nodes.get(item.moduleId), next = nextNodes.get(item.moduleId);
      const updated = nextDocument.modules.find(m => m.id === item.moduleId);
      if (!old || !next || !updated || old.params[item.paramId] === next.params[item.paramId]) continue;
      const previous = old.params[item.paramId];
      if (previous === undefined) {
        delete next.params[item.paramId];
        delete updated.parameters?.[item.paramId];
      } else {
        next.params[item.paramId] = previous;
        (updated.parameters ??= {})[item.paramId] = previous;
      }
      unapplied.push({ ...item, previous });
    }
    for (const id of this.nodes.keys()) if (!retained.has(id)) {
      this.phases.delete(id); this.randomHold.delete(id); this.clockEdge.delete(id);
      this.seqStep.delete(id); this.meterPeak.delete(id);
    }
    // Notes belong to their source instance, not merely its numeric ID.
    // Removal *or replacement* of a keyboard/MIDI In releases its held notes;
    // a continuing source retains them across unrelated graph replans.
    if ([...this.nodes].some(([id, node]) => !retained.has(id) &&
        (node.type === 'host.keyboard' || node.type === 'midi.in'))) {
      this.voices = []; this.lastNote = null;
    }
    this.nodes = nextNodes;
    this.conns = nextDocument.connections.map(c => structuredClone(c));
    this.document = nextDocument;
    this.graphGeneration++;
    this.eventActivity.clear();
    this.monitorEntries = {};
    this.refreshGraphStatus(nextDocument);
    this.lastApplyResult = { path: 'live', replaced, unapplied: unapplied.map(({ moduleId, paramId }) => ({ moduleId, paramId })) };
    if (unapplied.length) for (const cb of this.unappliedCbs) cb(unapplied);
  }

  /** Deterministic FakeEngine route states for device-free OSC UI tests. */
  setOscRouteState(moduleId: number, state: 'listening' | 'lan-not-confirmed' | 'port-busy'): void {
    const route = this.osc.routes?.find(r => r.module === String(moduleId));
    if (!route) return;
    route.state = state;
    this.osc.enabled = this.legacyOsc.enabled ||
      (this.osc.routes ?? []).some(r => r.state === 'listening');
    this.pushStatus();
  }

  setOscReceived(moduleId: number, count: number): void {
    const route = this.osc.routes?.find(r => r.module === String(moduleId));
    if (!route) return;
    route.received = count;
    this.pushStatus();
  }

  /** Deterministic, device-free OSC Out status injection for Playwright. */
  setOscOutStatus(moduleId: number, sent: number, dropped: number, state: 'sending' | 'disabled' | 'error' | 'lan-refused' = 'sending'): void {
    const route = this.osc.out?.find(r => r.module === String(moduleId));
    if (!route) return;
    Object.assign(route, { sent, dropped, state });
    this.pushStatus();
  }

  /** Device-free test injections use the same bounded, oldest-first Monitor shape. */
  setMonitorEntries(moduleId: number, entries: MonitorEntry[]): void {
    if (this.nodes.get(moduleId)?.type !== 'monitor') return;
    this.monitorEntries[moduleId] = entries.slice(-32).map(e => ({ ...e, args: [...e.args].slice(0, 4) }));
  }

  private recordMonitor(sourceId: number, kind: MonitorEntry['kind'], entry: MonitorEntry): void {
    for (const c of this.conns) {
      if (c.kind !== 'event' || c.from.module !== sourceId || c.to.port !== 'events' ||
          this.nodes.get(c.to.module)?.type !== 'monitor') continue;
      if (kind === 'osc' && (this.nodes.get(sourceId)?.type !== 'osc.in' || c.from.port !== 'messages')) continue;
      if (kind === 'midi' && (this.nodes.get(sourceId)?.type !== 'midi.in' || c.from.port !== 'midi')) continue;
      this.monitorEntries[c.to.module] = [...(this.monitorEntries[c.to.module] ?? []), entry].slice(-32);
    }
  }

  addModule(id: number, type: string, params: Record<string, number> = {}): void {
    this.guardRefusal();
    if (!this.registry.has(type)) {
      throw new EngineRefusal({ code: 'unknown-module', message: `Unknown module type "${type}"` });
    }
    this.nodes.set(id, { id, type, params: { ...params } });
    this.document?.modules.push({ id, module: type, parameters: { ...params } });
    this.pushStatus();
  }

  removeModule(id: number): void {
    this.nodes.delete(id);
    for (const k of this.eventActivity.keys()) if (k.startsWith(`${id}:`)) this.eventActivity.delete(k);
    this.conns = this.conns.filter(c => c.from.module !== id && c.to.module !== id);
    if (this.document) {
      this.document.modules = this.document.modules.filter(m => m.id !== id);
      this.document.connections = this.document.connections.filter(c => c.from.module !== id && c.to.module !== id);
    }
    this.pushStatus();
  }

  connect(c: Connection): void {
    this.guardRefusal();
    this.validateConnection(c);
    this.conns.push({ ...c });
    this.document?.connections.push(structuredClone(c));
  }

  disconnect(c: Connection): void {
    const k = key(c);
    this.conns = this.conns.filter(x => key(x) !== k);
    if (this.document) this.document.connections = this.document.connections.filter(x => key(x) !== k);
  }

  setParam(moduleId: number, paramId: string, value: number): void {
    this.guardRefusal();
    const n = this.nodes.get(moduleId);
    if (!n) throw new EngineRefusal({ code: 'not-found', message: `No module ${moduleId}` });
    n.params[paramId] = value;
    const committed = this.document?.modules.find(m => m.id === moduleId);
    if (committed) (committed.parameters ??= {})[paramId] = value;
  }

  setModAmount(c: Connection, amount: number): void {
    this.guardRefusal();
    const k = key(c);
    const found = this.conns.find(x => key(x) === k);
    if (found) found.amount = amount;
    const committed = this.document?.connections.find(x => key(x) === k);
    if (committed) committed.amount = amount;
  }

  async setData(moduleId: number, slot: string, value: Record<string, unknown>, authored?: DataAuthoring): Promise<void> {
    this.guardRefusal();
    const m = this.document?.modules.find(item => item.id === moduleId);
    const node = this.nodes.get(moduleId);
    if (!m || !node) throw new EngineRefusal({ code: 'not-found', message: 'Module not found' });
    const declared = m.module === 'midi.cc_to_cv' ? 'mapping' :
      ['osc.in', 'osc.out'].includes(m.module) ? 'routes' :
      m.module === 'sequencing.groove' || m.module === 'essentials.sequencer' || m.module === 'essentials.drum_machine' ? 'pattern' :
      m.module === 'essentials.macro' ? 'labels' : undefined;
    if (slot !== declared || value === null || typeof value !== 'object' || Array.isArray(value))
      throw new EngineRefusal({ code: 'invalid', message: 'Unknown or invalid data slot' });
    if (this.capabilities.length === 0 && (m.module === 'osc.in' || m.module === 'osc.out'))
      throw new EngineRefusal({ code: 'unavailable', message: 'OSC data is not available in Web preview' });
    if (slot !== 'pattern' && value.rows !== undefined &&
        (!Array.isArray(value.rows) || value.rows.length !== 8 ||
         value.rows.some(row => !row || typeof row !== 'object' || Array.isArray(row))))
      throw new EngineRefusal({ code: 'invalid', message: slot + '.rows: expected eight rows' });
    // The native descriptor packer remains the range/cross-field authority.
    // FakeEngine simulates the accepted transaction, not DSP.
    const prior = ioObject(m.data);
    const next = authored ? structuredClone(authored.value) : mergeSlotValue(prior[slot], value);
    m.data = { ...prior, [slot]: next };
    if (authored?.replaceConfig) {
      if (authored.config === undefined) delete m.config;
      else m.config = structuredClone(authored.config);
    }
    if (slot === 'mapping') node.ccRows = ioRows(m, 'mapping');
    if (slot === 'routes') {
      const priorIn = this.osc.routes?.map(route => ({ ...route })) ?? [];
      const priorOut = this.osc.out?.map(route => ({ ...route })) ?? [];
      this.refreshGraphStatus(this.document!, false);
      for (const route of this.osc.routes ?? []) {
        const prior = priorIn.find(item => item.module === route.module);
        if (prior && route.module !== String(moduleId)) Object.assign(route, prior);
      }
      for (const route of this.osc.out ?? []) {
        const prior = priorOut.find(item => item.module === route.module);
        if (prior) {
          route.sent = prior.sent;
          route.dropped = prior.dropped;
          if (route.module !== String(moduleId)) Object.assign(route, prior);
        }
      }
      this.pushStatus();
    }
  }

  /** Test hook: the rows the running fake graph holds for a CC module. */
  ccRowsOf(moduleId: number): Record<string, unknown>[] { return (this.nodes.get(moduleId)?.ccRows ?? []).map(r => ({ ...r })); }

  private validateConnection(c: Connection): void {
    if (c.kind === 'modulation') {
      const dst = this.nodes.get(c.to.module);
      const d = dst && this.registry.get(dst.type);
      const p = d && findParam(d, c.to.port);
      if (d && !p) throw new EngineRefusal({ code: 'not-found', message: `No parameter "${c.to.port}"` });
      if (p && !p.modulatable) {
        throw new EngineRefusal({ code: 'refused', message: `${p.name} cannot be modulated` });
      }
      return;
    }
    const src = this.nodes.get(c.from.module), dst = this.nodes.get(c.to.module);
    const sd = src && this.registry.get(src.type), dd = dst && this.registry.get(dst.type);
    const sp = sd && findPort(sd, 'output', c.from.port);
    const dp = dd && findPort(dd, 'input', c.to.port);
    // Unknown modules carry no descriptor; let their cables through untouched.
    if (!sp || !dp) return;
    if (sp.kind !== dp.kind) {
      throw new EngineRefusal({
        code: 'kind-mismatch',
        message: sp.kind === 'event'
          ? 'An event output cannot drive a signal input.'
          : 'A signal output cannot drive an event input.',
      });
    }
  }

  private guardRefusal(): void {
    if (this.debug.refuseEdits) {
      throw new EngineRefusal({ code: 'refused', message: 'Engine refused the edit (debug switch)' });
    }
  }

  // ---- EngineClient: playing -------------------------------------------

  noteOn(note: number, velocity: number): void {
    this.lastNote = note;
    const existing = this.voices.find(v => v.note === note);
    if (existing) { existing.on = true; existing.since = this.time; existing.stage = 'a'; existing.velocity = velocity; return; }
    this.voices.push({ note, velocity, on: true, since: this.time, level: 0, stage: 'a' });
  }

  noteOff(note: number): void {
    const v = this.voices.find(v => v.note === note && v.on);
    if (v) { v.on = false; v.since = this.time; v.stage = 'r'; }
  }

  panic(): void { this.voices = []; this.lastNote = null; }

  // ---- EngineClient: subscriptions -------------------------------------

  onTelemetry(cb: (t: Telemetry) => void): () => void {
    this.telemetryCbs.add(cb); return () => this.telemetryCbs.delete(cb);
  }
  onStatus(cb: (s: SystemStatus) => void): () => void {
    this.statusCbs.add(cb); cb(this.snapshotStatus()); return () => this.statusCbs.delete(cb);
  }

  /** FakeEngine reports edit refusals synchronously; there are no pending edits. */
  onRefusal(_cb: (r: { requestId: string; type: string; detail: EngineError; gen: string }) => void): () => void {
    return () => undefined;
  }

  // ---- EngineClient: devices -------------------------------------------

  async listAudioDevices(): Promise<Device[]> {
    if (this.unavailableDrivers === undefined) delete this.status.audio.unavailableDrivers;
    else this.status.audio.unavailableDrivers = this.unavailableDrivers.map(d => ({ ...d }));
    this.pushStatus();
    return this.audioDevices.map(d => ({ ...d }));
  }
  selectAudioDevice(id: string): void {
    const d = this.audioDevices.find(d => d.id === id);
    if (!d) return;
    this.status.audio.deviceId = d.id;
    this.status.audio.deviceName = d.name;
    this.status.audio.state = 'running';
    // The sidecar reopens with the remembered request, clamped to the new device.
    if (this.requestedChannels !== undefined)
      this.status.audio.outputChannels = Math.min(this.requestedChannels, Math.max(2, d.outputChannels ?? this.requestedChannels));
    this.recomputeLatency();
    this.pushStatus();
  }
  async listMidiDevices(): Promise<Device[]> { return this.midiDevices.map(d => ({ ...d })); }
  setMidiEnabled(id: string, on: boolean): void {
    const d = this.midiDevices.find(d => d.id === id);
    if (d) { d.enabled = on; this.pushStatus(); }
  }

  private controllerSetting: { kinds: string[]; oscUnmatched: boolean } = { kinds: [], oscUnmatched: false };
  private controllerCbs = new Set<(events: ControllerEvent[]) => void>();
  controllerStream(setting: ControllerStreamSetting): void {
    if (!this.capabilities.includes('controllerStream')) return;
    const kinds = [...new Set(setting.kinds)].sort();
    this.controllerSetting = { kinds, oscUnmatched: kinds.length > 0 && setting.oscUnmatched === true };
  }
  onController(cb: (events: ControllerEvent[]) => void): () => void {
    this.controllerCbs.add(cb);
    return () => this.controllerCbs.delete(cb);
  }
  /** Fake-only ingress simulation; filtered like the real stream (0025 §3.1). Not a wire command. */
  emitController(events: ControllerEvent[]): void {
    const { kinds, oscUnmatched } = this.controllerSetting;
    const out = events.filter(e => kinds.includes(e.kind === 'noteOn' || e.kind === 'noteOff' ? 'note' : e.kind) &&
      (e.kind !== 'osc' || e.matched || oscUnmatched));
    if (out.length) for (const cb of this.controllerCbs) cb(out);
  }

  midiLearn(armed: boolean): void {
    this.status.midi.learn = armed ? { armed: true } : undefined;
    this.pushStatus();
  }

  /** Fake-only event injection for Learn UI tests; not a wire command. */
  emitMidiCc(deviceId: string, channel: number, controller: number, value: number): void {
    if (!this.status.midi.learn?.armed || !this.midiDevices.some(d => d.id === deviceId && d.enabled)) return;
    this.learnSequence = (this.learnSequence + 1) >>> 0;
    this.status.midi.learn = { armed: true, seq: String(this.learnSequence),
      deviceId, channel, controller, value };
    this.pushStatus();
  }

  setBufferFrames(frames: number): void { this.setBuffer(frames); }

  /** Test spy: every setOutputChannels request, in order. */
  outputChannelCalls: number[] = [];
  private requestedChannels?: number;
  /** Like the sidecar: a running device reopens with the request clamped to its outputs; otherwise only remembered. */
  setOutputChannels(channels: number): void {
    if (!this.capabilities.includes('outputChannels')) return;
    if (!Number.isInteger(channels) || channels < 2 || channels > 16)
      throw new EngineRefusal({ code: 'invalid', message: 'Output channels outside 2..16' });
    this.outputChannelCalls.push(channels);
    this.requestedChannels = channels;
    if (this.status.audio.state !== 'running') return;
    const d = this.audioDevices.find(d => d.id === this.status.audio.deviceId);
    this.status.audio.outputChannels = Math.min(channels, Math.max(2, d?.outputChannels ?? channels));
    this.pushStatus();
  }

  /** Test spy: every setOutputGain request, in order. */
  outputGainCalls: number[] = [];
  /** Like the sidecar: a live value, reported in status only when it is not 0 dB. */
  setOutputGain(db: number): void {
    if (!this.capabilities.includes('outputGain')) return;
    if (typeof db !== 'number' || !Number.isFinite(db) || db < -40 || db > 12)
      throw new EngineRefusal({ code: 'invalid', message: 'Output gain outside -40..12 dB' });
    this.outputGainCalls.push(db);
    if (db === 0) delete this.status.audio.outputGainDb;
    else this.status.audio.outputGainDb = db;
    this.pushStatus();
  }

  setSampleRate(hz: number): void {
    const d = this.audioDevices.find(d => d.id === this.status.audio.deviceId);
    if (d?.sampleRates && !d.sampleRates.includes(hz)) return;
    this.status.audio.sampleRate = hz;
    this.recomputeLatency();
    this.pushStatus();
  }

  setOsc(cfg: Partial<Pick<OscStatus, 'enabled' | 'port' | 'allowNetwork'>>): void {
    if (cfg.port !== undefined && (!Number.isInteger(cfg.port) || cfg.port < 1024 || cfg.port > 65535)) {
      throw new EngineRefusal({ code: 'refused', message: 'OSC port must be a whole number from 1024 to 65535.' });
    }
    Object.assign(this.legacyOsc, cfg);
    Object.assign(this.osc, cfg);
    if (!this.osc.enabled) this.osc.recent = [];
    this.pushStatus();
  }

  setBuffer(frames: number): void {
    this.status.audio.bufferFrames = frames;
    this.recomputeLatency();
    this.pushStatus();
  }

  private recomputeLatency(): void {
    const a = this.status.audio;
    a.latencyMs = Math.round((a.bufferFrames / a.sampleRate) * 2 * 1000 * 10) / 10;
  }

  // ---- the clock --------------------------------------------------------

  private step(): void {
    this.tick++;
    this.time = (performance.now() - this.t0) / 1000;
    if (this.transport.playing) this.transport.beat += this.transport.bpm / 60 / TICK_HZ;

    this.applyDebugState();
    this.updateVoices();

    const cache = new Map<string, number>();
    const effective: Record<number, Record<string, number>> = {};
    const effective_pitch: Record<number, number> = {};
    this.currentEffective.clear();
    const phase: Record<number, number> = {};
    const envelope: Record<number, number> = {};
    const meters: Record<number, [number, number]> = {};
    const scope: Record<number, Float32Array> = {};

    // Advance oscillators / clocks / random sources that keep their own state.
    for (const n of this.nodes.values()) this.advance(n);

    // Effective parameter values (base + modulation, in taper space).
    for (const n of this.nodes.values()) {
      const d = this.registry.get(n.type);
      if (!d) continue;
      const mods = this.conns.filter(c => c.kind === 'modulation' && c.to.module === n.id);
      const modulated: Record<string, number> = {};
      for (const p of d.parameters) {
        const my = mods.filter(c => c.to.port === p.id);
        if (!my.length) continue;
        const base = n.params[p.id] ?? p.default;
        let norm = valueToNorm(p, base);
        for (const c of my) norm += (c.amount ?? 0) * this.sourceValue(c, cache);
        modulated[p.id] = normToValue(p, Math.max(0, Math.min(1, norm)));
        this.currentEffective.set(`${n.id}:${p.id}`, modulated[p.id]!);
      }
      if (Object.keys(modulated).length) effective[n.id] = modulated;
    }
    // Mirror the native nominal, pre-FM pitch contract. Signal values come
    // from the fake graph, never from the displayed knob's Hz label alone.
    for (const n of this.nodes.values()) {
      if (n.type !== 'essentials.vco' && n.type !== 'ports.macro_oscillator') continue;
      const pitchCable = this.conns.find(c => c.kind === 'signal'
        && c.to.module === n.id && c.to.port === 'pitch');
      const cv = pitchCable ? this.sourceValue(pitchCable, cache) : 0;
      if (n.type === 'essentials.vco') {
        const frequency = effective[n.id]?.frequency ?? n.params.frequency ?? 220;
        const notesConnected = this.conns.some(c => c.kind === 'event'
          && c.to.module === n.id && c.to.port === 'notes');
        const hz = pitchCable ? 261.6255653005986 * 2 ** cv * (frequency / 220)
          : notesConnected && this.lastNote !== null ? 440 * 2 ** ((this.lastNote - 69) / 12)
            : frequency;
        effective_pitch[n.id] = hzToMidi(hz);
      } else {
        const coarse = effective[n.id]?.coarse ?? n.params.coarse ?? 0;
        effective_pitch[n.id] = 60 + coarse + Math.max(-96, Math.min(96, cv * 12));
      }
    }
    // Evaluate meters only after every modulated effective value has been computed.
    for (const n of this.nodes.values()) {
      if (n.type === 'essentials.lfo' || n.type === 'essentials.clock') {
        phase[n.id] = this.phases.get(n.id) ?? 0;
      }
      if (n.type === 'example.step_sequencer') {
        const len = Math.max(1, Math.round(n.params.length ?? 8));
        phase[n.id] = (this.seqStep.get(n.id) ?? 0) / len;
      }
      if (n.type === 'essentials.adsr' || n.type === 'essentials.function_envelope') {
        envelope[n.id] = this.envelopeFor(n);
      }
      if (n.type === 'essentials.mixer') {
        // Channel meters are post-gain input levels, not a fabricated stereo pair.
        const channel = (port: string, param: string) => this.conns
          .filter(c => c.kind === 'signal' && c.to.module === n.id && c.to.port === port)
          .reduce((sum, c) => sum + this.audioLevel(c.from.module, cache), 0)
          * (this.effectiveParam(n, param) ?? 0.5);
        meters[n.id] = [channel('a', 'level_a'), channel('b', 'level_b')];
      }
      if (n.type === 'essentials.output') {
        const lvl = this.audioLevel(n.id, cache);
        meters[n.id] = this.meterWithPeak(n.id, lvl);
        scope[n.id] = this.synthScope(lvl);
      }
    }

    // Event-port activity decays towards zero.
    const eventActivity: Record<string, number> = {};
    for (const [k, v] of this.eventActivity) {
      const next = v * 0.78;
      if (next < 0.01) this.eventActivity.delete(k); else this.eventActivity.set(k, next);
      eventActivity[k] = next;
    }
    for (const n of this.nodes.values()) {
      const d = this.registry.get(n.type);
      if (!d) continue;
      for (const p of d.ports) {
        if (p.kind !== 'event' || p.direction !== 'output') continue;
        if (this.voices.some(v => v.on)) {
          const k = `${n.id}:${p.id}`;
          this.eventActivity.set(k, 1);
          eventActivity[k] = 1;
        }
      }
    }

    // The optional outputs field reports only cabled signal sources, as the
    // real Web engine does. No uncabled Random Source preview is fabricated.
    const outputs: Record<string, number> = {};
    for (const c of this.conns) {
      if (c.kind === 'event') continue;
      const k = `${c.from.module}:${c.from.port}`;
      if (k in outputs) continue;
      // Audio outputs report their level; control outputs their value.
      const d = this.registry.get(this.nodes.get(c.from.module)?.type ?? '');
      const hint = d?.ports.find(p => p.direction === 'output' && p.id === c.from.port)?.hint;
      outputs[k] = hint === 'audio' ? this.audioLevel(c.from.module, cache) : this.sourceValue(c, cache);
    }

    const t: Telemetry = {
      tick: this.tick, time: this.time, gen: String(this.graphGeneration),
      effective, effective_pitch, phase, envelope, meters, scope, eventActivity, outputs,
      monitorAvailable: this.monitorAvailable,
      ...(this.monitorAvailable && Object.values(this.monitorEntries).some(x => x.length)
        ? { monitor: Object.fromEntries(Object.entries(this.monitorEntries).filter(([, x]) => x.length)
          .map(([k, x]) => [k, x.map(e => ({ ...e, args: [...e.args] }))])) } : {}),
      heldNotes: this.voices.filter(v => v.on).map(v => v.note),
    };
    if (this.capabilities.includes('telemetry.readouts')) {
      const readouts: Record<number, Record<string, number>> = {};
      for (const id of readoutWatch.ids) {
        const v = this.readoutValues[id];
        if (v && this.nodes.has(id)) readouts[id] = { ...v };
      }
      if (Object.keys(readouts).length) t.readouts = readouts;
    }
    for (const cb of this.telemetryCbs) cb(t);

    if (this.tick % 15 === 0) this.pushStatus();
  }

  // ---- per-module state advance ----------------------------------------

  private advance(n: Node): void {
    const dt = 1 / TICK_HZ;
    switch (n.type) {
      case 'essentials.lfo': {
        const sync = (n.params.sync ?? 0) >= 0.5;
        const bpm = this.graphBpm();
        const beats = n.params.beats ?? 1;
        const hz = sync ? bpm / 60 / Math.max(0.01, beats) : (n.params.rate ?? 1);
        this.phases.set(n.id, frac((this.phases.get(n.id) ?? 0) + hz * dt));
        break;
      }
      case 'essentials.clock': {
        const bpm = n.params.bpm ?? 120;
        const tpb = Math.max(1, Math.round(n.params.ticks_per_beat ?? 1));
        const running = (n.params.run ?? 1) >= 0.5;
        if (running) {
          const hz = (bpm / 60) * tpb;
          const p = frac((this.phases.get(n.id) ?? 0) + hz * dt);
          const prev = this.phases.get(n.id) ?? 0;
          if (p < prev) this.clockEdge.set(n.id, this.tick);
          this.phases.set(n.id, p);
        }
        break;
      }
      case 'example.random_source': {
        const st = this.randomHold.get(n.id) ?? { value: 0, target: 0, last: -1 };
        // Step on a clock edge if clocked, otherwise free-run a few times a second.
        const clocked = this.conns.some(c => c.kind !== 'modulation' && c.to.module === n.id && c.to.port === 'clock');
        const edge = clocked
          ? [...this.clockEdge.values()].includes(this.tick)
          : this.tick % 12 === 0;
        if (edge) st.target = (Math.random() * 2 - 1) * (n.params.range ?? 1);
        const smooth = Math.max(0.001, n.params.smooth ?? 0.05);
        st.value += (st.target - st.value) * Math.min(1, dt / smooth);
        this.randomHold.set(n.id, st);
        break;
      }
      case 'example.step_sequencer': {
        const running = (n.params.run ?? 1) >= 0.5;
        if (!running) break;
        const len = Math.max(1, Math.round(n.params.length ?? 8));
        const clocked = this.conns.some(c => c.kind !== 'modulation' && c.to.module === n.id && c.to.port === 'clock');
        const edge = clocked
          ? [...this.clockEdge.values()].includes(this.tick)
          : this.tick % 12 === 0;
        if (edge) this.seqStep.set(n.id, ((this.seqStep.get(n.id) ?? 0) + 1) % len);
        break;
      }
      default: break;
    }
  }

  private graphBpm(): number {
    for (const n of this.nodes.values()) if (n.type === 'essentials.clock') return n.params.bpm ?? 120;
    return 120;
  }

  // ---- source values for modulation ------------------------------------

  /**
   * The value a modulation cable carries this tick, roughly -1..1 for
   * bipolar sources and 0..1 for unipolar ones. Modulation is summed in
   * *normalised* (taper-aware) knob space, so an `amount` of 0.4 always
   * means "four tenths of the knob's travel", whatever the unit.
   */
  private sourceValue(c: Connection, cache: Map<string, number>): number {
    const k = `${c.from.module}:${c.from.port}`;
    const hit = cache.get(k);
    if (hit !== undefined) return hit;
    cache.set(k, 0); // cycle guard
    const v = this.computeSource(c.from.module, c.from.port, cache);
    cache.set(k, v);
    return v;
  }

  private computeSource(moduleId: number, portId: string, cache: Map<string, number>): number {
    const n = this.nodes.get(moduleId);
    if (!n) return 0;
    switch (n.type) {
      case 'essentials.macro': {
        const i = /^out([1-8])$/.exec(portId)?.[1];
        if (!i) return 0;
        let value = n.params['knob' + i] ?? 0;
        for (const c of this.conns) if (c.kind === 'modulation' && c.to.module === n.id && c.to.port === 'knob' + i)
          value += (c.amount ?? 0) * this.sourceValue(c, cache);
        return Math.max(0, Math.min(1, value));
      }
      case 'essentials.lfo': {
        const ph = this.phases.get(n.id) ?? 0;
        return Math.sin(ph * Math.PI * 2) * (n.params.depth ?? 1) + (n.params.offset ?? 0);
      }
      case 'essentials.adsr':
      case 'essentials.function_envelope':
        return this.envelopeFor(n);
      case 'essentials.clock':
        return (this.phases.get(n.id) ?? 0) < (n.params.duty ?? 0.5) ? 1 : 0;
      case 'example.random_source':
        return portId === 'smooth'
          ? (this.randomHold.get(n.id)?.value ?? 0)
          : (this.randomHold.get(n.id)?.target ?? 0);
      case 'host.keyboard':
      case 'midi.to_cv': {
        const v = this.voices.filter(v => v.on).at(-1);
        if (!v) return portId === 'gate' ? 0 : 0;
        if (portId === 'pitch') return (v.note - 60) / 12; // 1/octave, 0 = C4 (native keyboard contract)
        if (portId === 'gate') return 1;
        if (portId === 'velocity') return v.velocity;
        return 0;
      }
      case 'example.step_sequencer': {
        const step = (this.seqStep.get(n.id) ?? 0) + 1;
        if (portId === 'pitch') return (n.params[`pitch${step}`] ?? 0) / 2;
        if (portId === 'gate') return (n.params[`gate${step}`] ?? 1) > 0 ? 1 : 0;
        if (portId === 'velocity') return n.params[`vel${step}`] ?? 0.8;
        return 0;
      }
      case 'essentials.noise':
        return (Math.random() * 2 - 1) * (n.params.level ?? 0.2);
      case 'essentials.scale_offset': {
        const up = this.conns.find(c => c.kind !== 'modulation' && c.to.module === n.id && c.to.port === 'control');
        const src = up ? this.sourceValue(up, cache) : 0;
        return src * (n.params.scale ?? 1) + (n.params.offset ?? 0);
      }
      case 'essentials.slew': {
        const up = this.conns.find(c => c.kind !== 'modulation' && c.to.module === n.id && c.to.port === 'control');
        return up ? this.sourceValue(up, cache) : 0;
      }
      case 'midi.cc_to_cv': {
        // No real MIDI: a slow deterministic wander per CC so the UI has life.
        const i = Number(portId.replace('cc', '')) || 1;
        return Math.sin(this.time * (0.13 + i * 0.037) + i) * 0.6;
      }
      default:
        return 0;
    }
  }

  // ---- envelopes --------------------------------------------------------

  private updateVoices(): void {
    const dt = 1 / TICK_HZ;
    for (const v of this.voices) {
      const { a, d, s, r } = this.envelopeTimes();
      if (v.on) {
        if (v.stage === 'a') {
          v.level += dt / Math.max(0.001, a);
          if (v.level >= 1) { v.level = 1; v.stage = 'd'; }
        } else if (v.stage === 'd') {
          v.level -= dt / Math.max(0.001, d) * (1 - s);
          if (v.level <= s) { v.level = s; v.stage = 's'; }
        } else { v.level = s; }
      } else {
        v.level -= dt / Math.max(0.001, r);
        if (v.level <= 0) { v.level = 0; v.stage = 'off'; }
      }
    }
    this.voices = this.voices.filter(v => v.on || v.level > 0.0005);
  }

  private envelopeTimes(): { a: number; d: number; s: number; r: number } {
    for (const n of this.nodes.values()) {
      if (n.type === 'essentials.adsr') {
        return {
          a: n.params.attack ?? 0.01, d: n.params.decay ?? 0.1,
          s: n.params.sustain ?? 0.7, r: n.params.release ?? 0.2,
        };
      }
      if (n.type === 'essentials.function_envelope') {
        return { a: n.params.rise ?? 0.01, d: n.params.fall ?? 0.1, s: 1, r: n.params.fall ?? 0.1 };
      }
    }
    return { a: 0.01, d: 0.1, s: 0.7, r: 0.2 };
  }

  private envelopeFor(_n: Node): number {
    let max = 0;
    for (const v of this.voices) if (v.level > max) max = v.level;
    return max;
  }

  // ---- audio level estimate --------------------------------------------

  /** A rough RMS estimate propagated through the graph. Not DSP — a guess. */
  private audioLevel(moduleId: number, cache: Map<string, number>): number {
    const k = `lvl:${moduleId}`;
    const hit = cache.get(k);
    if (hit !== undefined) return hit;
    cache.set(k, 0);
    const n = this.nodes.get(moduleId);
    if (!n) return 0;
    const upstream = (port?: string) => this.conns
      .filter(c => c.kind === 'signal' && c.to.module === moduleId && (port ? c.to.port === port : true))
      .reduce((sum, c) => sum + this.audioLevel(c.from.module, cache), 0);

    const env = this.envelopeFor(n);
    let out = 0;
    switch (n.type) {
      case 'essentials.vco': out = 0.55 * (this.voices.length ? env : 0.75); break;
      case 'essentials.noise': out = n.params.level ?? 0.2; break;
      case 'essentials.chaos_lite':
        out = (n.params.level ?? 0.5) * ((n.params.level_a ?? 0.55) + (n.params.level_b ?? 0.35)) * (this.voices.length ? env : 0.6);
        break;
      case 'ports.macro_oscillator': out = 0.6 * (this.voices.length ? env : 0.7); break;
      case 'essentials.vca': {
        const cvIn = (port: string) => this.conns.find(c => c.kind === 'signal' && c.to.module === moduleId && c.to.port === port);
        const one = cvIn('gain_cv'), two = cvIn('cv2');
        let cv = one ? Math.max(0, this.sourceValue(one, cache)) : 1;
        if (two) {
          const amount = this.effectiveParam(n, 'cv2_amount') ?? 1, second = amount * this.sourceValue(two, cache);
          cv = Math.max(0, (n.params.combine ?? 0) >= 0.5 ? cv * (1 - amount + second) : (one ? cv : 0) + second);
        }
        out = upstream('audio') * (this.effectiveParam(n, 'gain') ?? 1) * cv;
        break;
      }
      case 'essentials.vcf': case 'essentials.ladder': {
        const cutoff = this.effectiveParam(n, 'cutoff') ?? 1000;
        out = upstream('audio') * (0.35 + 0.65 * Math.min(1, Math.log10(cutoff / 20) / 3));
        break;
      }
      case 'essentials.mixer':
        out = upstream('a') * (this.effectiveParam(n, 'level_a') ?? 0.5) + upstream('b') * (this.effectiveParam(n, 'level_b') ?? 0.5);
        break;
      case 'essentials.output': out = upstream('audio'); break;
      default: out = upstream(); break;
    }
    out = Math.max(0, out);
    cache.set(k, out);
    return out;
  }

  private effectiveParam(n: Node, id: string): number | undefined {
    return this.currentEffective.get(`${n.id}:${id}`) ?? n.params[id];
  }

  private meterWithPeak(id: number, level: number): [number, number] {
    // A touch of stereo spread so the two bars aren't identical.
    const wob = Math.sin(this.time * 1.7 + id) * 0.04;
    const l = Math.max(0, level * (1 + wob));
    const r = Math.max(0, level * (1 - wob));
    const prev = this.meterPeak.get(id) ?? [0, 0];
    const decay = 0.93;
    const peak: [number, number] = [Math.max(l, prev[0] * decay), Math.max(r, prev[1] * decay)];
    this.meterPeak.set(id, peak);
    return [l, r];
  }

  peakOf(id: number): [number, number] { return this.meterPeak.get(id) ?? [0, 0]; }

  private synthScope(level: number): Float32Array {
    const N = 192;
    const buf = new Float32Array(N);
    const v = this.voices.filter(v => v.level > 0).at(-1);
    const hz = v ? 440 * Math.pow(2, (v.note - 69) / 12) : 110;
    const cycles = Math.max(1.5, Math.min(6, hz / 60));
    this.scopePhase = frac(this.scopePhase + 0.07);
    for (let i = 0; i < N; i++) {
      const x = (i / N) * cycles * Math.PI * 2 + this.scopePhase * Math.PI * 2;
      buf[i] = level * (Math.sin(x) * 0.78 + Math.sin(x * 2) * 0.16 + Math.sin(x * 3) * 0.06)
        + (Math.random() - 0.5) * 0.012;
    }
    return buf;
  }

  // ---- status -----------------------------------------------------------

  private applyDebugState(): void {
    const a = this.status.audio;
    if (this.debug.unplugAudio && a.state === 'running') { a.state = 'device-lost'; this.pushStatus(); }
    if (!this.debug.unplugAudio && (a.state === 'device-lost' || a.state === 'no-device')) {
      a.state = 'reconnecting';
      window.setTimeout(() => {
        if (!this.debug.unplugAudio) { this.status.audio.state = 'running'; this.pushStatus(); }
      }, 900);
    }
    if (this.debug.dropouts && this.tick % 20 === 0) a.dropouts++;

    // No real network use in FakeEngine: sample directly-wired OSC sources.
    if (this.debug.oscTraffic && this.tick % 45 === 0)
      for (const node of this.nodes.values()) if (node.type === 'osc.in')
        this.recordMonitor(node.id, 'osc', { t: this.time, kind: 'osc',
          address: '/pico1/knob/1', args: [Math.round(Math.random() * 1000) / 1000] });

    // OSC: a fake message about every 1.5 s while the server is on.
    if (this.osc.enabled && this.debug.oscTraffic && this.tick % 45 === 0) {
      const ids = [...this.nodes.keys()];
      const id = ids.length ? ids[this.tick % ids.length] : 1;
      this.osc.recent = [{ time: this.time, address: `/wirescape/${id}/param`, args: [Math.round(Math.random() * 1000) / 1000] },
        ...(this.osc.recent ?? [])].slice(0, 8);
      const route = this.osc.routes?.find(r => r.state === 'listening');
      if (route) route.received++;
      this.pushStatus();
    }

    const base = 4 + this.nodes.size * 1.7 + this.voices.length * 0.9;
    const target = Math.min(99, this.debug.cpuSpike ? base + 62 : base);
    a.cpuPercent = Math.round((a.cpuPercent + (target - a.cpuPercent) * 0.25) * 10) / 10;

    const wantExtra = this.debug.extraMidiDevice;
    const hasExtra = this.midiDevices.some(d => d.id === 'Keystation 49|midi:2');
    if (wantExtra !== hasExtra) {
      if (wantExtra) this.midiDevices.push({ id: 'Keystation 49|midi:2', name: 'Keystation 49', system_name: 'midi:2', kind: 'midi', enabled: true });
      else this.midiDevices = this.midiDevices.filter(d => d.id !== 'Keystation 49|midi:2');
      this.pushStatus();
    }
  }

  /** 0008 decision 2: validated like the sidecar; `ok` means accepted, status shows the result. */
  async setTransport(t: TransportCommand): Promise<void> {
    if (!this.capabilities.includes('transport'))
      throw new EngineRefusal({ code: 'unavailable', message: 'Transport is not available.' });
    const bad = (m: string) => new EngineRefusal({ code: 'invalid', message: m });
    if (t.bpm !== undefined && !(typeof t.bpm === 'number' && t.bpm >= 20 && t.bpm <= 300)) throw bad('bpm must be 20..300');
    if (t.playing !== undefined && typeof t.playing !== 'boolean') throw bad('playing must be a boolean');
    if (t.beat !== undefined && !(typeof t.beat === 'number' && t.beat >= 0 && Number.isFinite(t.beat))) throw bad('beat must be >= 0');
    if (t.bpm !== undefined) this.transport.bpm = t.bpm;
    if (t.playing !== undefined) this.transport.playing = t.playing;
    if (t.beat !== undefined) this.transport.beat = t.beat;
    this.pushStatus();
  }

  private snapshotStatus(): SystemStatus {
    const clockNode = [...this.nodes.values()].find(n => n.type === 'essentials.clock');
    const activity: Record<string, number> = {};
    for (const d of this.midiDevices) {
      activity[d.id] = d.enabled && this.voices.some(v => v.on) ? 1 : 0;
    }
    return {
      audio: { ...this.status.audio },
      midi: { devices: this.midiDevices.map(d => ({ ...d })), activity,
        ...(this.status.midi.learn ? { learn: { ...this.status.midi.learn } } : {}) },
      osc: { ...this.osc,
        routes: this.osc.routes?.map(r => ({ ...r })),
        out: this.osc.out?.map(r => ({ ...r })),
        recent: (this.osc.recent ?? []).map(m => ({ ...m, args: [...m.args] })) },
      ...(clockNode
        ? { clock: { bpm: clockNode.params.bpm ?? 120, running: (clockNode.params.run ?? 1) >= 0.5 } }
        : {}),
      ...(this.capabilities.includes('transport') ? { transport: { ...this.transport } } : {}),
    };
  }

  private pushStatus(): void {
    const s = this.snapshotStatus();
    for (const cb of this.statusCbs) cb(s);
  }
}

const frac = (n: number) => n - Math.floor(n);
const key = (c: Connection) => `${c.kind}|${c.from.module}:${c.from.port}|${c.to.module}:${c.to.port}`;
export type { EngineError };
