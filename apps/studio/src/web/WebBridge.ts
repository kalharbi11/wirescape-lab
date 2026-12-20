// SPDX-License-Identifier: GPL-3.0-only
/**
 * Web demo bridge: the same five-member surface Electron's preload exposes,
 * backed by the real engine compiled to WebAssembly inside an AudioWorklet.
 * RealEngine speaks protocol v0 to it unchanged. MIDI comes from Web MIDI
 * (Chrome, Edge, Firefox) once the user connects it; no OSC, audio device choice or files.
 * The worklet measures its render load; it reaches Studio as `status` pushes.
 */
import type { WebMidiControl, WirescapeBridge } from '../engine/RealEngine';
import { listPatches, readPatch, validName, writePatch } from './library';
import { askSave } from './saveDialog';

type Message = Record<string, unknown>;
type Reply = { ok: boolean; gen: string; code?: string; message?: string; result?: unknown };
type MidiInput = {
  id: string; name: string | null; state: string;
  onmidimessage: ((e: { data: Uint8Array | null }) => void) | null;
};
type MidiAccess = { inputs: Map<string, MidiInput>; onstatechange: (() => void) | null };
type Input = { input: MidiInput; source: number; enabled: boolean; handler: (e: { data: Uint8Array | null }) => void };

const NO_DEVICES = new Set(['listAudioDevices']);
const IGNORED = new Set(['selectAudioDevice', 'setSampleRate', 'setBufferFrames', 'setOutputChannels', 'setOsc']);
/** Capabilities the engine itself may declare (wsw_catalogue's `capabilities`); an older wasm declares none. */
const ENGINE_CAPABILITIES = new Set(['applyGraph', 'telemetry.readouts', 'transport', 'outputGain']);
/** Commands after which the engine's status (transport, output level) is asked for at once. */
const STATUS_AFTER = new Set(['setTransport', 'setOutputGain', 'loadGraph', 'applyGraph']);
/** The page's own requests to the worklet (restoring the saved output level); their replies stay here. */
const INTERNAL = 'web-internal-';
/** Where the output level is kept between visits (the desktop keeps audio.outputGainDb in its settings). */
const GAIN_KEY = 'wirescape.web.outputGainDb';
type EngineStatus = { transport?: Message; outputGainDb?: number };
/** The engine routes at most 16 inputs, like the desktop MIDI service. */
const MAX_INPUTS = 16;

export class WebBridge implements WirescapeBridge {
  readonly platform = 'linux' as const;
  readonly web = true;
  private listeners = new Set<(m: Message) => void>();
  private node?: AudioWorkletNode;
  private context?: AudioContext;
  private session = 'web-' + Math.random().toString(36).slice(2, 10);
  private gen = '0';
  private hello?: Message;
  private module?: WebAssembly.Module;
  /** What this engine implements beyond the bridge's base list. */
  private engineCapabilities: string[] = [];
  /** The engine's half of status pushes (wsw_status): transport and output level. */
  private engineStatus: EngineStatus = {};
  private encoder = new TextEncoder();
  private base = '';
  /** Size of Sound Field's recordings file this engine needs (0: compiled in, nothing to fetch). */
  private recordingsBytes = 0;
  private recordingsSent = false;
  private fetchingRecordings = false;
  private noticeCbs = new Set<(text: string) => void>();
  private decoder = new TextDecoder();
  /** The hello's audio block; `status` pushes repeat it with the latest measured load. */
  private audio?: Message & { cpuPercent: number; dropouts: number };
  private started = Date.now();
  private tick = 0;
  /** Last output peak (0..1+), for tests and the splash meter. */
  peak = 0;
  /** True only after suspend(): the page asked for silence, so taps must not resume it. */
  private held = false;
  private audioStateCbs = new Set<(running: boolean) => void>();
  /** True once the engine sends `status` messages (wsw_status); `load` alone then pushes nothing. */
  private statusFollows = false;
  private midiState: WebMidiControl['state'] =
    typeof navigator !== 'undefined' && typeof (navigator as { requestMIDIAccess?: unknown }).requestMIDIAccess === 'function'
      ? 'idle' : 'unsupported';
  private midiAccess?: MidiAccess;
  private midiConnecting?: Promise<void>;
  /** Connected inputs by Web MIDI port id; source numbers stay stable for the page's life. */
  private inputs = new Map<string, Input>();
  private sourceOf = new Map<string, number>();
  private enabledOf = new Map<string, boolean>();
  readonly webMidi: WebMidiControl = (() => {
    const bridge = this; // eslint-disable-line @typescript-eslint/no-this-alias
    return { get state() { return bridge.midiState; }, connect: () => bridge.connectMidi() };
  })();

  /** Must run from a user gesture: browsers only start audio after a click or key. */
  async start(base: string, options: { readyTimeoutMs?: number; processorUrl?: string } = {}): Promise<void> {
    // Plaits Macro Oscillator is prepared only at 48 kHz. Ask the browser to
    // resample at the device boundary, not inside the module DSP. Unsupported
    // requested-rate constructors fall back to the device's real sample rate.
    // iOS: the default Web Audio session is "ambient", which the ringer (silent) switch mutes and
    // other audio interrupts. "playback" plays like a media app. Safari 16.4+; elsewhere absent.
    const session = (navigator as { audioSession?: { type?: string } }).audioSession;
    if (session && 'type' in session) { try { session.type = 'playback'; } catch { /* read-only */ } }
    let context: AudioContext;
    try {
      context = new AudioContext({ latencyHint: 'interactive', sampleRate: 48000 });
    } catch {
      context = new AudioContext({ latencyHint: 'interactive' });
    }
    // iOS Safari needs resume() invoked during the original tap, not after
    // asynchronous WASM compilation or worklet installation has consumed it.
    // Keep the promise pending until the processor is connected below.
    const resumed = context.resume();
    void resumed.catch(() => undefined);
    let node: AudioWorkletNode | undefined;
    let timer: ReturnType<typeof setTimeout> | undefined;
    let catalogue: Message = {};
    // One deadline covers the whole attempt: fetch, worklet load, resume and the ready handshake.
    const deadline = new Promise<never>((_, reject) => {
      timer = setTimeout(() => reject(new Error('the engine did not answer in time')), options.readyTimeoutMs ?? 10_000);
    });
    const within = <T>(p: Promise<T>): Promise<T> => Promise.race([p, deadline]);
    try {
      const processorUrl = options.processorUrl ?? base + 'web/ws-processor.js';
      const [module] = await within(Promise.all([
        WebAssembly.compileStreaming(fetch(base + 'web/wirescape.wasm')),
        context.audioWorklet.addModule(processorUrl),
      ]));
      this.module = module;
      this.base = base;
      const created = this.createNode(context, module);
      node = created.node;
      created.node.connect(context.destination);
      await within(resumed);
      catalogue = await within(created.ready);
    } catch (error) {
      // A failed attempt leaves nothing running, so "Try again" starts clean.
      if (node) { node.port.onmessage = null; node.onprocessorerror = null; node.disconnect(); }
      await context.close().catch(() => undefined);
      throw error;
    } finally {
      clearTimeout(timer);
    }
    this.context = context;
    this.keepRunning(context);
    this.adopt(node);
    const latencyMs = Math.round(((context.baseLatency || 0) + (context.outputLatency || 0)) * 10000) / 10;
    // CPU 0 until the worklet's first load window (~0.5 s) arrives as a status push.
    this.audio = {
      state: 'running', deviceId: 'browser', deviceName: 'Browser audio', sampleRate: context.sampleRate,
      bufferFrames: 128, latencyMs, cpuPercent: 0, dropouts: this.underruns(),
    };
    this.announce(catalogue);
    // A returning visitor who already allowed MIDI gets it back without a click. Automated
    // browsers never auto-connect, so tests cannot open a real device.
    const permissions = (navigator as { permissions?: { query(d: { name: string }): Promise<{ state: string }> } }).permissions;
    if (this.midiState === 'idle' && !navigator.webdriver && permissions) {
      void permissions.query({ name: 'midi' }).then(p => { if (p.state === 'granted') void this.connectMidi(); }, () => undefined);
    }
    // Hidden pages draw nothing: the worklet stops building telemetry until the page is visible again.
    document.addEventListener('visibilitychange', () =>
      this.node?.port.postMessage({ kind: 'telemetryOn', on: document.visibilityState !== 'hidden' }));
  }

  /** A worklet node running a fresh engine instance of the compiled module; `ready` is its catalogue. */
  private createNode(context: AudioContext, module: WebAssembly.Module): { node: AudioWorkletNode; ready: Promise<Message> } {
    const node = new AudioWorkletNode(context, 'wirescape-engine', {
      numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2], processorOptions: { module },
    });
    const ready = new Promise<Message>((resolve, reject) => {
      node.onprocessorerror = () => reject(new Error('the audio engine stopped while starting'));
      node.port.onmessage = e => {
        const m = e.data as Message;
        if (m.kind === 'ready') {
          this.recordingsBytes = Number(m.recordingsBytes) || 0;
          resolve(m.catalogue && typeof m.catalogue === 'object' ? m.catalogue as Message : {});
        }
        else if (m.kind === 'failed') reject(new Error(String(m.message)));
      };
    });
    return { node, ready };
  }
  private adopt(node: AudioWorkletNode): void {
    this.node = node;
    node.onprocessorerror = () =>
      this.emit({ v: 0, type: 'app.engineExited', session: this.session, message: 'Audio engine stopped.' });
    node.port.onmessage = e => this.receive(e.data as Message);
    if (document.visibilityState === 'hidden') node.port.postMessage({ kind: 'telemetryOn', on: false });
  }
  /** hello for a (re)started engine, then the page state the engine needs: MIDI inputs and output level. */
  private announce(catalogue: Message): void {
    // The engine lists what it implements next to its modules; hello carries the modules alone.
    const { capabilities: declared, ...modules } = catalogue;
    this.engineCapabilities = Array.isArray(declared)
      ? declared.filter((c): c is string => typeof c === 'string' && ENGINE_CAPABILITIES.has(c)) : [];
    this.engineStatus = {};
    const db = this.savedGain();
    if (db !== 0 && this.engineCapabilities.includes('outputGain')) {
      this.engineStatus.outputGainDb = db;
      this.post({ type: 'setOutputGain', db }, INTERNAL + 'gain');
    }
    this.hello = {
      v: 0, type: 'hello', session: this.session, protocol: 0,
      engine: { version: 'web', sha: 'wasm' },
      capabilities: ['telemetry.playhead', ...this.engineCapabilities],
      catalogue: modules,
      audio: this.audioStatus(),
      midi: { devices: this.midiDevices(), activity: {} },
    };
    this.emit(this.hello);
    this.postMidiSources();
  }
  private savedGain(): number {
    try {
      const db = Number(localStorage.getItem(GAIN_KEY) ?? 0);
      return Number.isFinite(db) && db >= -40 && db <= 12 ? db : 0;
    } catch { return 0; }
  }
  private audioStatus(): Message {
    const audio: Message = { ...this.audio };
    const db = this.engineStatus.outputGainDb;
    if (typeof db === 'number' && db !== 0) audio.outputGainDb = db;
    return audio;
  }
  private emitStatus(gen: string): void {
    if (!this.audio) return;
    const status: Message = { audio: this.audioStatus(), midi: { devices: this.midiDevices(), activity: {} } };
    if (this.engineStatus.transport && this.engineCapabilities.includes('transport')) status.transport = this.engineStatus.transport;
    this.emit({ v: 0, type: 'status', session: this.session, gen, status });
  }
  /** One protocol command to the worklet as UTF-8 bytes: the audio thread never encodes JSON text. */
  private post(command: Message, id: string): void {
    const bytes = this.encoder.encode(JSON.stringify(command));
    this.node?.port.postMessage({ kind: 'command', id, bytes }, [bytes.buffer]);
  }
  private parse(bytes: unknown): Message | undefined {
    if (!(bytes instanceof Uint8Array)) return undefined;
    try { return JSON.parse(this.decoder.decode(bytes)) as Message; } catch { return undefined; }
  }

  /**
   * app.restartEngine: a new worklet node with a fresh instance of the compiled engine, in the same
   * AudioContext. The old node is dropped (its wasm memory with it), and a new hello starts a new
   * session, as the desktop's restarted sidecar does; Studio then loads the patch again.
   */
  private async restart(): Promise<void> {
    const context = this.context, module = this.module;
    if (!context || !module) throw new Error('Audio has not started.');
    const old = this.node;
    this.node = undefined;
    if (old) { old.port.onmessage = null; old.onprocessorerror = null; old.disconnect(); }
    const created = this.createNode(context, module);
    let timer: ReturnType<typeof setTimeout> | undefined;
    try {
      const catalogue = await Promise.race([created.ready, new Promise<never>((_, reject) => {
        timer = setTimeout(() => reject(new Error('the engine did not answer in time')), 10_000);
      })]);
      created.node.connect(context.destination);
      this.adopt(created.node);
      this.session = 'web-' + Math.random().toString(36).slice(2, 10);
      this.gen = '0';
      this.recordingsSent = false; // a fresh instance has an empty buffer
      this.announce(catalogue);
    } catch (error) {
      created.node.port.onmessage = null;
      created.node.disconnect();
      this.emit({ v: 0, type: 'app.engineExited', session: this.session, message: 'Audio engine did not restart.' });
      throw error;
    } finally { clearTimeout(timer); }
  }

  /** Asks the browser for MIDI input access. Call from a user gesture; resolves when answered. */
  private connectMidi(): Promise<void> {
    if (this.midiAccess || this.midiState === 'unsupported') return Promise.resolve();
    const request = (navigator as unknown as { requestMIDIAccess(o: { sysex: boolean }): Promise<MidiAccess> }).requestMIDIAccess;
    this.midiConnecting ??= request.call(navigator, { sysex: false }).then(access => {
      this.midiAccess = access;
      this.midiState = 'granted';
      access.onstatechange = () => this.refreshMidi();
      this.refreshMidi();
    }, () => { this.midiState = 'denied'; }).finally(() => { this.midiConnecting = undefined; });
    return this.midiConnecting;
  }
  /** Re-reads the connected inputs (hot-plug). New inputs start enabled: the user asked for MIDI. */
  private refreshMidi(): void {
    if (!this.midiAccess) return;
    const seen = new Set<string>();
    for (const input of this.midiAccess.inputs.values()) {
      if (input.state === 'disconnected') continue;
      seen.add(input.id);
      const known = this.inputs.get(input.id);
      if (known) { known.input = input; continue; }
      let source = this.sourceOf.get(input.id);
      if (source === undefined) this.sourceOf.set(input.id, source = this.sourceOf.size + 1);
      const s = source;
      this.inputs.set(input.id, {
        input, source: s, enabled: this.enabledOf.get(input.id) ?? true,
        handler: e => this.midiMessage(s, e.data),
      });
    }
    for (const [id, entry] of this.inputs) {
      if (seen.has(id)) continue;
      entry.input.onmidimessage = null;
      this.inputs.delete(id);
    }
    this.applyMidi();
  }
  /** Opens enabled inputs, closes the rest, and tells the engine which sources it may route. */
  private applyMidi(): void {
    let open = 0;
    for (const entry of this.inputs.values()) {
      const on = entry.enabled && open < MAX_INPUTS;
      if (on) open++;
      entry.input.onmidimessage = on ? entry.handler : null;
    }
    this.postMidiSources();
    this.emit({ v: 0, type: 'devices', session: this.session, gen: this.gen, audioDevices: [], midiDevices: this.midiDevices() });
  }
  private postMidiSources(): void {
    const sources = [...this.inputs.values()].filter(e => e.input.onmidimessage)
      .map(e => ({ source: e.source, name: inputName(e.input), system_name: e.input.id }));
    this.node?.port.postMessage({ kind: 'midiSources', sources });
  }
  private midiDevices(): Message[] {
    return [...this.inputs.values()].map(e => ({
      id: inputName(e.input) + '|' + e.input.id, name: inputName(e.input), system_name: e.input.id,
      kind: 'midi', enabled: e.enabled,
    }));
  }
  /** One MIDI 1.0 message to the worklet; SysEx is not routed (as on desktop). */
  private midiMessage(source: number, data: Uint8Array | null): void {
    if (!this.node || !data || data.length < 1 || data.length > 3) return;
    this.node.port.postMessage({ kind: 'midi', source, bytes: data[0]! | (data[1] ?? 0) << 8 | (data[2] ?? 0) << 16, size: data.length });
  }
  private setMidiEnabled(id: string, deviceId: unknown, on: unknown): void {
    const entry = [...this.inputs.values()].find(e => inputName(e.input) + '|' + e.input.id === deviceId);
    if (!entry || typeof on !== 'boolean') {
      return this.reply(id, { ok: false, gen: this.gen, code: entry ? 'invalid' : 'not-found', message: entry ? 'Invalid command' : 'No such MIDI input' });
    }
    if (on && !entry.enabled && [...this.inputs.values()].filter(e => e.enabled).length >= MAX_INPUTS) {
      return this.reply(id, { ok: false, gen: this.gen, code: 'limit', message: 'Too many MIDI inputs' });
    }
    entry.enabled = on;
    this.enabledOf.set(entry.input.id, on);
    this.applyMidi();
    this.reply(id, { ok: true, gen: this.gen });
  }

  send(obj: Message): void {
    const id = String(obj.id ?? '');
    const type = String(obj.type ?? '');
    if (NO_DEVICES.has(type)) return this.reply(id, { ok: true, gen: this.gen }, { result: { devices: [] } });
    if (type === 'listMidiDevices') return this.reply(id, { ok: true, gen: this.gen }, { result: { devices: this.midiDevices() } });
    if (type === 'setMidiEnabled') return this.setMidiEnabled(id, obj.deviceId, obj.on);
    if (IGNORED.has(type)) return this.reply(id, { ok: true, gen: this.gen });
    if (type === 'setOutputGain') {
      if (!this.engineCapabilities.includes('outputGain')) return this.reply(id, { ok: true, gen: this.gen });
      if (typeof obj.db === 'number' && obj.db >= -40 && obj.db <= 12) {
        try { localStorage.setItem(GAIN_KEY, String(obj.db)); } catch { /* private mode: this visit only */ }
      }
    }
    if (type === 'app.restartEngine') {
      if (!this.module) return this.reply(id, { ok: false, gen: this.gen, code: 'unavailable', message: 'Audio has not started.' });
      this.reply(id, { ok: true, gen: this.gen });
      void this.restart().catch(() => undefined);
      return;
    }
    if (!this.node) {
      return this.reply(id, { ok: false, gen: this.gen, code: 'unavailable', message: 'Audio has not started.' });
    }
    const { v: _v, id: _id, ...command } = obj;
    const text = JSON.stringify(command);
    if (this.recordingsBytes && !this.recordingsSent && text.includes('"essentials.sound_field"')) void this.fetchRecordings();
    const bytes = this.encoder.encode(text);
    this.node.port.postMessage({ kind: 'command', id, bytes }, [bytes.buffer]);
    if (STATUS_AFTER.has(type)) this.node.port.postMessage({ kind: 'status' });
  }
  /**
   * Sound Field's recordings (wirescape-recordings.bin, 4.5 MB) are fetched the first time a command
   * names the module. Commands do not wait: the engine reads a silent buffer until the samples are
   * copied into it. A failed or stalled download says so, and the next such command tries again.
   */
  private async fetchRecordings(): Promise<void> {
    if (this.fetchingRecordings) return;
    this.fetchingRecordings = true;
    const size = this.recordingsBytes;
    const abort = new AbortController();
    const timer = setTimeout(() => abort.abort(), 120_000);
    try {
      const r = await fetch(this.base + 'web/wirescape-recordings.bin', { signal: abort.signal });
      if (!r.ok) throw new Error('HTTP ' + r.status);
      const buffer = await r.arrayBuffer();
      if (buffer.byteLength !== size) throw new Error('recordings do not match the engine');
      // During a restart there is no node: the next command fetches again (from the HTTP cache).
      if (this.node) {
        this.node.port.postMessage({ kind: 'recordings', bytes: buffer }, [buffer]);
        this.recordingsSent = true;
      }
    } catch {
      for (const cb of [...this.noticeCbs]) cb('Sound Field recordings did not download. Reload the patch to try again.');
    } finally {
      clearTimeout(timer);
      this.fetchingRecordings = false;
    }
  }

  /** Short messages for the person using the page. */
  onNotice(cb: (text: string) => void): () => void {
    this.noticeCbs.add(cb);
    return () => this.noticeCbs.delete(cb);
  }

  onMessage(cb: (m: Message) => void): () => void {
    this.listeners.add(cb);
    // RealEngine may subscribe after audio started; it still needs the handshake.
    if (this.hello) queueMicrotask(() => { if (this.listeners.has(cb)) cb(this.hello!); });
    return () => this.listeners.delete(cb);
  }

  /** The library patch Save writes to (the desktop's opened file); null asks for a name. */
  private target: string | null = null;
  /** The name the Save dialog suggests: the last opened or saved patch. */
  private suggestion = 'Untitled.json';
  private known: string[] = [];

  /**
   * No request: the browser's file picker (nothing leaves the machine; resolves null when cancelled).
   * A library request reads the browser's patch library (library.ts), as the desktop's patches folder.
   */
  async openPatch(request?: { library: 'list' | 'read' | 'reset'; name?: string }): Promise<{ text: string; name: string } | null> {
    if (request) {
      if (request.library === 'reset') { this.target = null; return null; }
      if (request.library === 'list') {
        this.known = await listPatches();
        return { name: 'User patches', text: JSON.stringify(this.known) };
      }
      const name = request.name ?? '';
      if (request.library !== 'read' || !validName(name)) throw new Error('Could not access user patch.');
      const text = await readPatch(name);
      if (text === null) throw new Error('Could not access user patch.');
      this.target = this.suggestion = name;
      return { name, text };
    }
    const picked = await new Promise<{ text: string; name: string } | null>(resolve => {
      const input = document.createElement('input');
      input.type = 'file';
      input.accept = '.json,application/json';
      input.addEventListener('change', () => {
        const file = input.files?.[0];
        if (!file || file.size > 2 * 1024 * 1024) { resolve(null); return; }
        void file.text().then(text => resolve({ text, name: file.name.replace(/\.(wirescape\.)?json$/i, '') }),
          () => resolve(null));
      });
      input.addEventListener('cancel', () => resolve(null));
      input.click();
    });
    if (picked) { this.target = null; this.suggestion = picked.name + '.json'; }
    return picked;
  }
  /**
   * Save: to the opened library patch, else (and for Save As) the Save dialog asks for a name, or
   * downloads a .json file instead. Returns the saved name, which marks the document clean.
   */
  async savePatch(text: string, options?: { saveAs?: boolean }): Promise<{ name: string } | null> {
    if (!options?.saveAs && this.target) {
      await writePatch(this.target, text);
      return { name: this.target };
    }
    this.known = await listPatches().catch(() => this.known);
    const choice = await askSave(this.target ?? this.suggestion, name => this.known.includes(name));
    if (!choice) return null;
    if (choice.kind === 'download') {
      // A download can still be cancelled (the iOS share sheet): the patch stays marked unsaved.
      this.downloadPatch(text, choice.name);
      return null;
    }
    await writePatch(choice.name, text);
    this.target = this.suggestion = choice.name;
    return { name: choice.name };
  }
  /** Downloads the patch as a .json file. */
  downloadPatch(text: string, name = 'wirescape-patch.json'): void {
    const url = URL.createObjectURL(new Blob([text], { type: 'application/json' }));
    const a = document.createElement('a');
    a.href = url;
    a.download = name;
    a.click();
    setTimeout(() => URL.revokeObjectURL(url), 10_000);
  }

  private emit(m: Message): void { for (const cb of [...this.listeners]) cb(m); }
  private reply(id: string, r: Reply, extra: Message = {}): void {
    if (/^\d+$/.test(r.gen)) this.gen = r.gen;
    const body: Message = { v: 0, session: this.session, re: id, ok: r.ok, gen: this.gen, ...extra };
    if (!r.ok) { body.code = r.code ?? 'refused'; body.message = r.message ?? 'Refused by the engine.'; }
    queueMicrotask(() => this.emit(body));
  }
  /** Use the worklet's graph generation; never relabel an older sample with a newer reply's generation. */
  private current(gen: unknown): gen is string {
    return typeof gen === 'string' && /^\d+$/.test(gen) && BigInt(gen) >= BigInt(this.gen);
  }
  /** Output underruns where the browser counts them (Chrome's AudioContext.playbackStats); else 0. */
  private underruns(): number {
    const events = (this.context as { playbackStats?: { underrunEvents?: unknown } } | undefined)?.playbackStats?.underrunEvents;
    return typeof events === 'number' && Number.isFinite(events) && events >= 0 ? events : 0;
  }
  private receive(m: Message): void {
    if (m.kind === 'reply') {
      // applyGraph's {path, replaced, unapplied} travels in `result`, as from the sidecar.
      const r = (this.parse(m.bytes) ?? m.reply) as Reply | undefined;
      if (!r || String(m.id).startsWith(INTERNAL)) { if (r && /^\d+$/.test(String(r.gen))) this.gen = String(r.gen); return; }
      this.reply(String(m.id), r, r.ok && r.result !== undefined ? { result: r.result } : {});
    } else if (m.kind === 'load') {
      // The worklet's measured render load over its last ~0.5 s window (ws-processor.js): one
      // protocol status push per window, the way the sidecar reports callback load. An engine with
      // wsw_status follows each load with a `status` message, which sends the push instead.
      const cpu = Number(m.cpu);
      if (!this.audio || !this.current(m.gen) || !Number.isFinite(cpu) || cpu < 0) return;
      this.audio.cpuPercent = Math.round(cpu * 10) / 10;
      this.audio.dropouts = this.underruns();
      if (!this.statusFollows) this.emitStatus(String(m.gen));
    } else if (m.kind === 'status') {
      const status = this.parse(m.bytes);
      if (!status) return;
      this.statusFollows = true;
      this.engineStatus = {
        ...(status.transport && typeof status.transport === 'object' ? { transport: status.transport as Message } : {}),
        ...(typeof status.outputGainDb === 'number' ? { outputGainDb: status.outputGainDb } : {}),
      };
      if (this.current(m.gen)) this.emitStatus(String(m.gen));
    } else if (m.kind === 'telemetry') {
      if (!this.current(m.gen)) return;
      this.peak = Number(m.peak) || 0;
      const t = (this.parse(m.bytes) ?? m.telemetry ?? {}) as Message;
      this.emit({
        v: 0, type: 'telemetry', session: this.session, gen: m.gen,
        telemetry: {
          tick: ++this.tick, time: (Date.now() - this.started) / 1000,
          effective: t.effective ?? {}, phase: t.phase ?? {}, envelope: t.envelope ?? {},
          scope: t.scope ?? {}, eventActivity: t.eventActivity ?? {}, meters: t.meters ?? {},
          heldNotes: t.heldNotes ?? [],
          outputs: t.outputs ?? {},
          playhead: t.playhead ?? {}, groove: t.groove ?? {},
          ...(t.readouts ? { readouts: t.readouts } : {}),
        },
      });
    } else if (m.kind === 'failed') {
      this.emit({ v: 0, type: 'app.engineExited', session: this.session, message: m.message });
    }
  }

  async suspend(): Promise<void> { this.held = true; await this.context?.suspend(); }

  /** Called with false when the browser has paused audio (tap to resume) and true once it runs again. */
  onAudioState(cb: (running: boolean) => void): () => void {
    this.audioStateCbs.add(cb);
    return () => this.audioStateCbs.delete(cb);
  }

  /**
   * Browsers, iOS above all, stop an AudioContext on their own: switching apps, locking the
   * screen, a call, Siri or another tab's audio leave it "suspended" or "interrupted", or
   * "running" with a frozen clock, and nothing restarts it. Resume when the page is visible
   * again and on the next tap or key (iOS only allows resume() inside a gesture), and tell the
   * page while it is paused.
   */
  private keepRunning(context: AudioContext): void {
    let stalled = false, reported = true, markTime = 0, markAt = 0;
    const mark = () => { markTime = context.currentTime; markAt = performance.now(); };
    mark();
    const report = () => {
      const running = context.state === 'running' && !stalled;
      if (running === reported || this.held || context.state === 'closed') return;
      reported = running;
      for (const cb of [...this.audioStateCbs]) cb(running);
    };
    const resume = () => {
      if (this.held || context.state === 'closed' || (context.state === 'running' && !stalled)) return;
      // "Running" with a frozen clock: resume() alone is a no-op, so cycle it. Both calls are
      // made here, synchronously, to stay inside the tap.
      if (context.state === 'running') void context.suspend().catch(() => undefined);
      void context.resume().catch(() => undefined);
    };
    for (const type of ['pointerdown', 'touchend', 'mousedown', 'keydown']) {
      window.addEventListener(type, resume, { capture: true, passive: true });
    }
    document.addEventListener('visibilitychange', () => {
      mark();
      if (document.visibilityState === 'visible') resume();
    });
    window.addEventListener('pageshow', resume);
    window.addEventListener('focus', resume);
    context.addEventListener('statechange', () => {
      mark();
      if (context.state !== 'running' && document.visibilityState === 'visible') resume();
      report();
    });
    setInterval(() => {
      if (document.visibilityState !== 'visible' || context.state !== 'running') { mark(); return; }
      // Only a moving clock ends a stall; a fresh mark is too recent to prove one.
      if (context.currentTime !== markTime) { stalled = false; mark(); }
      else if (!stalled && performance.now() - markAt > 900) {
        stalled = true;
        resume(); // one try without a tap; after that the notice asks for one
      }
      report();
    }, 1000);
    report();
  }
}

function inputName(input: MidiInput): string { return (input.name || 'MIDI input').slice(0, 200); }
