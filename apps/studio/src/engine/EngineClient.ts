// SPDX-License-Identifier: GPL-3.0-only
/**
 * Contract 2 — the engine interface.
 *
 * Every piece of talk between the UI and "the engine" goes through this one
 * object. Nothing else in the UI may fake sound or invent a value. The code
 * team implements the same interface for real as `RealEngine`.
 */
import type { PatchV2, Connection } from '../patch/types';

export interface Device {
  id: string;
  name: string;
  /** MIDI: OS endpoint name; id is `name|system_name`. */
  system_name?: string;
  /** Present for audio devices. */
  sampleRates?: number[];
  /** Audio: PortAudio host API (e.g. "Windows WASAPI"); the id is `hostApi|name[#n]`. */
  hostApi?: string;
  /** Optional audio backend capabilities, supplied by the native device enumerator. */
  backend?: string;
  outputChannels?: number;
  supported?: boolean;
  unsupportedReason?: string;
  defaultSampleRate?: number;
  enabled?: boolean;
  kind: 'audio' | 'midi';
}

/** An installed driver whose native backend could not initialize. Not a selectable output. */
export interface UnavailableAudioDriver {
  hostApi: string;
  name: string;
  reason?: string;
  detail?: string;
}

export type AudioState =
  | 'starting' | 'running' | 'no-device' | 'device-lost' | 'reconnecting';

/** Transient engine MIDI CC observation. Sequence wraps at uint32; compare inequality only. */
export interface MidiLearn {
  armed: true;
  seq?: string;
  deviceId?: string;
  channel?: number;
  controller?: number;
  value?: number;
}

/** `controllerStream` kinds (0025 §3.1). Push events name noteOn/noteOff under the `note` kind. */
export type ControllerKind = 'cc' | 'pc' | 'note' | 'osc';
export interface ControllerStreamSetting { kinds: ControllerKind[]; oscUnmatched?: boolean }
/** One `controller` push entry (0025 §3.2). Clients ignore kinds they do not know. */
export type ControllerEvent =
  | { kind: 'cc'; t: number; deviceId: string; channel: number; controller: number; value: number }
  | { kind: 'pc'; t: number; deviceId: string; channel: number; program: number }
  | { kind: 'noteOn' | 'noteOff'; t: number; deviceId: string; channel: number; note: number; velocity: number }
  | { kind: 'osc'; t: number; port: number; address: string; args: number[]; more?: boolean; matched: boolean };

export interface SystemStatus {
  audio: {
    state: AudioState;
    /** A refused hardware configuration; it does not imply device loss or retry. */
    reason?: string;
    deviceId: string | null;
    deviceName: string | null;
    sampleRate: number;
    bufferFrames: number;
    /** Round-trip latency in ms, derived from buffer + sample rate. */
    latencyMs: number;
    cpuPercent: number;
    dropouts: number;
    /** Channels of the opened device stream (protocol §4, OUT-N); absent under null audio or with no device open. */
    outputChannels?: number;
    /** Live output level in dB (capability `outputGain`, workshop); absent means 0 dB (unity). */
    outputGainDb?: number;
    unavailableDrivers?: UnavailableAudioDriver[];
  };
  midi: {
    devices: Device[];
    /** deviceId -> 0..1 activity, decaying. */
    activity: Record<string, number>;
    /** Only present while the engine is armed; no observation fields until first CC. */
    learn?: MidiLearn;
  };
  /** Present only while a Clock module exists in the graph. */
  clock?: { bpm: number; running: boolean };
  /** TR1h host transport; present only when the engine advertises `transport` (0008). */
  transport?: TransportStatus;
  /** Optional OSC host routes. Real route counters come from the sidecar, not the UI. */
  osc?: OscStatus;
  /** Present only while the controller stream is on (0025 §3.4). */
  controller?: { kinds: ControllerKind[]; oscUnmatched: boolean; events: number;
    dropped: { fifo: number; latest: number; oversize: number } };
}

export interface TransportStatus { bpm: number; playing: boolean; beat: number }
/** `setTransport` fields (0008 decision 2): bpm 20..300, `beat` is a locate. */
export interface TransportCommand { bpm?: number; playing?: boolean; beat?: number }

export interface OscStatus {
  /** Optional OSC Out sender routes; absent until the native sender is installed. */
  out?: { module: string; port: number; state: 'sending' | 'disabled' | 'error' | 'lan-refused';
    sent: number; dropped: number; last_error?: string }[];
  enabled: boolean;
  port: number;
  /** Actual bind address and LAN authorization, never inferred from saved config. */
  bind?: string;
  lan?: boolean;
  last_error?: string;
  routes?: { module: string; port: number; bind: string;
    state: 'listening' | 'lan-not-confirmed' | 'port-busy' | 'disabled'; received: number; dropped: number;
    rows?: { received: number; ageMs: number | null }[] }[];
  /** Older fake OSC controls are unrelated to the per-module OSC host. */
  allowNetwork?: boolean;
  recent?: { time: number; address: string; args: (number | string)[] }[];
}

/** Live values, pushed ~30x a second. Each message is a complete snapshot. */
export interface GrooveTrackObservation {
  /** Measured index, or -1 only after transport and owed releases stop. */
  step: number;
  loop: number;
  playing: boolean;
  fired: boolean;
}

export interface MonitorEntry {
  t: number;
  kind: 'osc' | 'midi';
  address?: string;
  note?: number;
  args: number[];
}

/** Most instances one `subscribeReadouts` may name (0029 §5). */
export const MAX_READOUT_SUBSCRIPTIONS = 8;

/**
 * Which module instances want live readouts. Panels set it; an engine client
 * forwards it as `subscribeReadouts` (replace semantics). Session state only:
 * never written to the document (0029 §2).
 */
export class ReadoutWatch {
  private list: number[] = [];
  private cbs = new Set<(ids: number[]) => void>();
  get ids(): readonly number[] { return this.list; }
  set(ids: Iterable<number>): void {
    const next = [...new Set(ids)].sort((a, b) => a - b).slice(0, MAX_READOUT_SUBSCRIPTIONS);
    if (next.length === this.list.length && next.every((v, i) => v === this.list[i])) return;
    this.list = next;
    for (const cb of this.cbs) cb([...next]);
  }
  onChange(cb: (ids: number[]) => void): () => void {
    this.cbs.add(cb);
    return () => { this.cbs.delete(cb); };
  }
}
export const readoutWatch = new ReadoutWatch();

export interface Telemetry {
  /** Actual outer wire generation, attached by RealEngine. */
  gen?: string;
  playhead?: Record<number, [number, number]>;
  groove?: Record<number, [GrooveTrackObservation, GrooveTrackObservation]>;
  /** Monotonic tick counter. */
  tick: number;
  /** Seconds since the engine started. */
  time: number;
  /**
   * Effective (post-modulation) parameter values:
   * `effective[moduleId][paramId] = value in the parameter's own units`.
   */
  effective: Record<number, Record<string, number>>;
  /**
   * Optional complete observation map: module ID -> nominal equal-tempered MIDI
   * note (floating-point semitones, 60 = C4), pre-FM. One most recently
   * triggered voice per VCO/Macro instance, never a measured post-FM fundamental.
   */
  effective_pitch?: Record<number, number>;
  /**
   * Module readouts (0029 §5): `readouts[moduleId][readoutId] = value`, only for
   * subscribed modules. An absent module or id means "not available".
   */
  readouts?: Record<number, Record<string, number>>;
  /** LFO-ish phase 0..1 per module, for phase dots. */
  phase: Record<number, number>;
  /** Envelope position 0..1 per module (the loudest live voice). */
  envelope: Record<number, number>;
  /** Panel-labelled meters per module: Output [left, right], Mixer [A, B].
   * Linear levels 0..1+ (above 1 = clipping). */
  meters: Record<number, [number, number]>;
  /** A short scope buffer per module, -1..1. */
  scope: Record<number, Float32Array>;
  /** Event-port activity 0..1 per `moduleId:portId`, decaying. */
  eventActivity: Record<string, number>;
  /**
   * Optional: the current value (-1..1) of each connected signal output,
   * keyed `moduleId:portId`. Drives the dotted "carrying signal" cable look
   * and the info-box sparklines. An engine that omits it still conforms.
   */
  outputs?: Record<string, number>;
  /** Latest <=32 control-ingress entries per directly observed Monitor (oldest first). */
  monitor?: Record<number, MonitorEntry[]>;
  /** Renderer-only capability marker; not a wire protocol field. */
  monitorAvailable?: boolean;
  /** MIDI note numbers currently held. */
  heldNotes: number[];
}

export interface EngineError {
  code: 'unknown-module' | 'kind-mismatch' | 'duplicate' | 'not-found' | 'refused' | 'invalid' | 'busy' | 'limit' | 'unavailable';
  message: string;
  /** The engine itself answered with this refusal (not a local supersede/disconnect). */
  engine?: true;
}

/** Thrown/returned when the engine refuses an edit; the UI rolls back. */
export class EngineRefusal extends Error {
  constructor(public readonly detail: EngineError) {
    super(detail.message);
    this.name = 'EngineRefusal';
  }
}

/** A parameter not applied by the live event queue; previous is the committed value. */
export interface UnappliedParameter { moduleId: number; paramId: string; previous?: number }

/** Optional local authored projection; never sent over the wire. */
export interface DataAuthoring {
  value: Record<string, unknown>;
  replaceConfig?: boolean;
  config?: unknown;
}
export interface EngineClient {
  // ---- the patch -------------------------------------------------------
  loadGraph(patch: PatchV2): Promise<void>;
  /** Uses the live whole-document command when advertised, otherwise loadGraph. */
  applyGraph(patch: PatchV2): Promise<void>;
  /** Restart the engine process; the open document is re-sent. Rejects if it does not come back. */
  restartEngine(): Promise<void>;
  onUnapplied?(cb: (items: UnappliedParameter[]) => void): () => void;
  addModule(id: number, type: string, params?: Record<string, number>): void;
  removeModule(id: number): void;
  connect(c: Connection): void;
  disconnect(c: Connection): void;
  setParam(moduleId: number, paramId: string, value: number): void;
  setModAmount(c: Connection, amount: number): void;
  /** Live complete-slot write; resolves only after the correlated accepted reply. */
  setData?(moduleId: number, slot: string, value: Record<string, unknown>, authored?: DataAuthoring): Promise<void>;

  // ---- playing ---------------------------------------------------------
  noteOn(note: number, velocity: number): void;
  noteOff(note: number): void;
  panic(): void;

  // ---- live values -----------------------------------------------------
  /** Release-safe, current-generation stopped Apply gate; ACK alone is insufficient. */
  canApplyGroove?(moduleId: number): boolean;
  onTelemetry(cb: (t: Telemetry) => void): () => void;
  onStatus(cb: (s: SystemStatus) => void): () => void;
  /** Async refusals of optimistic real-engine edits (FakeEngine remains synchronous). */
  onRefusal?(cb: (r: { requestId: string; type: string; detail: EngineError; gen: string }) => void): () => void;

  // ---- devices ---------------------------------------------------------
  listAudioDevices(): Promise<Device[]>;
  selectAudioDevice(id: string): void;
  listMidiDevices(): Promise<Device[]>;
  setMidiEnabled(id: string, on: boolean): void;
  /** Capability-gated. Single engine-side armed observation, no DSP/document state. */
  midiLearn?(armed: boolean): void;

  /**
   * Capability-gated (`controllerStream`). Sets the session's stream; `kinds: []` stops it.
   * The client keeps the last setting and re-sends it after every `hello`.
   * Set `oscUnmatched` only while OSC learn is armed.
   */
  controllerStream?(setting: ControllerStreamSetting): void;
  onController?(cb: (events: ControllerEvent[]) => void): () => void;

  // ---- optional (phase 5): engines may omit these; the UI hides what's missing
  /** Capability-gated (`transport`). Resolves when the engine accepted (queued) the change. */
  setTransport?(t: TransportCommand): Promise<void>;
  setSampleRate?(hz: number): void;
  setBufferFrames?(frames: number): void;
  /** Capability-gated (`outputChannels`): how many device channels to open, 2..16; the engine clamps to the device. */
  setOutputChannels?(channels: number): void;
  /** Capability-gated (`outputGain`, workshop): live device output level in dB, -40..+12; 0 = unity. No restart. */
  setOutputGain?(db: number): void;
  setOsc?(cfg: Partial<Pick<OscStatus, 'enabled' | 'port' | 'allowNetwork'>>): void;
}
