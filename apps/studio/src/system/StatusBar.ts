// SPDX-License-Identifier: GPL-3.0-only
import type { SystemStatus } from '../engine/EngineClient';
import { el } from '../app/dom';

export interface StatusBarHooks {
  onPanic(): void;
  onOpenSettings(): void;
  /** TR3: host transport (0008 decision 9). Resolves when the engine accepted the change. */
  onTransport?(change: { bpm?: number; playing?: boolean }): Promise<void>;
  /** #769: clicking a MIDI chip switches that input on or off. */
  onMidiToggle?(deviceId: string, on: boolean): void;
  /** Developer action next to the engine chip; the App owns the restart logic. */
  onRestartEngine?(): void;
}

const RESTART_LABEL = 'RESTART ENGINE';

const AUDIO_TEXT: Record<SystemStatus['audio']['state'], string> = {
  'starting': 'STARTING',
  'running': 'RUNNING',
  'no-device': 'NO DEVICE',
  'device-lost': 'DEVICE LOST',
  'reconnecting': 'RECONNECTING',
};

export class StatusBar {
  readonly root: HTMLElement;
  private audio: HTMLElement;
  private engineMode: HTMLElement;
  private audioDetail: HTMLElement;
  private cpu: HTMLElement;
  private drop: HTMLElement;
  private midi: HTMLElement;
  private osc: HTMLElement;
  private tempo: HTMLInputElement;
  private play: HTMLButtonElement;
  private restart: HTMLButtonElement;
  private last: SystemStatus | null = null;

  /** While a restart runs the button is disabled and says RESTARTING…. */
  setRestartBusy(busy: boolean): void {
    this.restart.disabled = busy;
    this.restart.textContent = busy ? 'RESTARTING…' : RESTART_LABEL;
  }

  constructor(private readonly hooks: StatusBarHooks) {
    this.root = el('footer', 'statusbar');
    this.root.dataset.testid = 'statusbar';

    const left = el('div', 'status-left');
    this.engineMode = el('span', 'status-chip', 'engine: simulated');
    this.engineMode.dataset.testid = 'status-engine';
    this.audio = el('span', 'status-chip');
    this.audio.dataset.testid = 'status-audio';
    this.audioDetail = el('span', 'status-detail');
    this.audioDetail.dataset.testid = 'status-audio-detail';
    this.cpu = el('span', 'status-detail');
    this.cpu.dataset.testid = 'status-cpu';
    this.drop = el('span', 'status-detail');
    this.drop.dataset.testid = 'status-dropouts';
    this.restart = el('button', 'status-btn status-restart', RESTART_LABEL) as HTMLButtonElement;
    this.restart.type = 'button';
    this.restart.title = 'Restart engine (stops the sound for a few seconds; your patch is kept)';
    this.restart.dataset.testid = 'reload-engine';
    this.restart.addEventListener('click', () => hooks.onRestartEngine?.());
    if (!hooks.onRestartEngine) this.restart.style.display = 'none';
    left.append(this.engineMode, this.restart, this.audio, this.audioDetail, this.cpu, this.drop);

    const right = el('div', 'status-right');
    this.osc = el('span', 'status-detail status-osc');
    this.osc.dataset.testid = 'status-osc';
    this.osc.style.display = 'none';
    this.midi = el('span', 'status-midi');
    this.midi.dataset.testid = 'status-midi';
    // TR3: one host transport. Shown only while the engine reports `status.transport`
    // (capability `transport`); the values are the engine's, never an optimistic guess.
    this.tempo = el('input', 'status-tempo') as HTMLInputElement;
    this.tempo.type = 'number'; this.tempo.min = '20'; this.tempo.max = '300'; this.tempo.step = '1';
    this.tempo.title = 'Host tempo (BPM)';
    this.tempo.setAttribute('aria-label', 'Host tempo in BPM');
    this.tempo.dataset.testid = 'transport-bpm';
    this.tempo.style.display = 'none';
    const commitTempo = () => {
      const bpm = Number(this.tempo.value);
      if (this.tempo.value !== '' && Number.isFinite(bpm) && bpm >= 20 && bpm <= 300 && bpm !== this.last?.transport?.bpm)
        this.send({ bpm });
      else this.showTransport();
    };
    this.tempo.addEventListener('change', commitTempo);
    this.tempo.addEventListener('keydown', e => {
      if (e.key === 'Enter') { e.preventDefault(); commitTempo(); this.tempo.blur(); }
      if (e.key === 'Escape') { this.showTransport(); this.tempo.blur(); }
    });
    this.play = el('button', 'status-btn', 'STOP') as HTMLButtonElement;
    this.play.type = 'button';
    this.play.dataset.testid = 'transport-play';
    this.play.style.display = 'none';
    this.play.addEventListener('click', () => this.send({ playing: !(this.last?.transport?.playing ?? true) }));
    const panic = el('button', 'status-btn danger', 'PANIC') as HTMLButtonElement;
    panic.type = 'button';
    panic.title = 'Stop all notes';
    panic.dataset.testid = 'panic';
    panic.addEventListener('click', () => hooks.onPanic());
    const settings = el('button', 'status-btn', 'SETTINGS') as HTMLButtonElement;
    settings.type = 'button';
    settings.dataset.testid = 'open-settings';
    settings.addEventListener('click', () => hooks.onOpenSettings());
    right.append(this.tempo, this.play, this.osc, this.midi, panic, settings);

    this.root.append(left, right);
    // Non-modal, passive banner above the status bar. It never captures focus
    // or pointer input and does not change the engine/document state.
    const banner = el('div', '', '');
    banner.dataset.testid = 'engine-restart-banner';
    banner.setAttribute('role', 'status');
    banner.setAttribute('aria-live', 'polite');
    banner.hidden = true;
    Object.assign(banner.style, {
      position: 'fixed', left: '50%', bottom: 'calc(var(--foot-h) + 8px)',
      transform: 'translateX(-50%)', zIndex: '390', maxWidth: 'calc(100vw - 24px)',
      padding: '8px 14px', background: 'var(--card)', color: 'var(--ink)',
      border: '1px solid var(--rust)', borderRadius: '4px', pointerEvents: 'none',
      fontSize: '12px', textAlign: 'center',
    });
    this.root.append(banner);
    const bridge = (window as Window & {
      wirescapeRestartPolicy?: { subscribe(cb: (message: Record<string, unknown>) => void): () => void };
    }).wirescapeRestartPolicy;
    bridge?.subscribe(message => {
      if (message.type !== 'app.engineRestartPolicy') return;
      banner.hidden = message.banner !== true;
      if (banner.hidden) { banner.textContent = ''; return; }
      const delay = typeof message.delayMs === 'number' ? message.delayMs : 0;
      banner.textContent = message.phase === 'waiting'
        ? 'Engine exited repeatedly. Retrying in ' + (delay / 1000) + ' s. Your patch is kept.'
        : message.phase === 'recovering'
          ? 'Engine restarted. Monitoring recovery; your patch is kept.'
          : 'Engine exited repeatedly. Restarting; your patch is kept.';
    });
  }

  setEngineState(state: 'real' | 'simulated' | 'restarting'): void {
    this.engineMode.textContent = 'engine: ' + state;
    this.engineMode.dataset.state = state;
    if (state === 'restarting') {
      // Stale callback metrics must not survive a sidecar exit.
      this.last = null;
      this.audio.textContent = 'DISCONNECTED';
      this.audio.dataset.state = 'no-device';
      this.audioDetail.textContent = 'no output';
      this.cpu.textContent = 'CPU not available';
      this.drop.textContent = 'dropouts not available';
      this.midi.replaceChildren();
      this.showTransport();
      this.osc.style.display = 'none';
    }
  }

  private sending = false;
  private send(change: { bpm?: number; playing?: boolean }): void {
    if (this.sending) return; // Enter then blur must not send one tempo twice
    this.sending = true;
    const done = () => { this.sending = false; this.showTransport(); };
    // A refusal reaches the user through the engine's refusal channel; the display stays on the host value.
    void (this.hooks.onTransport?.(change) ?? Promise.resolve()).then(done, done);
  }

  private showTransport(): void {
    const t = this.last?.transport;
    const on = !!t && !!this.hooks.onTransport;
    this.tempo.style.display = on ? '' : 'none';
    this.play.style.display = on ? '' : 'none';
    if (!t) return;
    if (document.activeElement !== this.tempo) this.tempo.value = String(Math.round(t.bpm * 100) / 100);
    this.play.textContent = t.playing ? 'STOP' : 'PLAY';
    this.play.setAttribute('aria-pressed', String(t.playing));
  }

  update(s: SystemStatus): void {
    this.last = s;
    const a = s.audio;
    this.audio.textContent = AUDIO_TEXT[a.state];
    this.audio.dataset.state = a.state;
    this.audioDetail.textContent = a.state === 'running' || a.state === 'reconnecting'
      ? `${a.deviceName} · ${(a.sampleRate / 1000).toFixed(1)} kHz · ${a.bufferFrames} frames · ${a.state === 'running' ? a.latencyMs.toFixed(1) + ' ms est.' : 'latency not available'}`
      : 'no output';
    const cpuAvailable = a.state === 'running' && Number.isFinite(a.cpuPercent) && a.cpuPercent >= 0;
    this.cpu.textContent = cpuAvailable ? `CPU ${a.cpuPercent.toFixed(0)}%` : 'CPU not available';
    this.cpu.classList.toggle('warn', cpuAvailable && a.cpuPercent > 80);
    this.drop.textContent = `${a.dropouts} dropouts`;
    this.drop.classList.toggle('warn', a.dropouts > 0);

    this.midi.replaceChildren();
    for (const d of s.midi.devices) {
      const chip = el('span', `midi-chip${d.enabled ? '' : ' off'}`);
      chip.dataset.testid = `midi-${d.id}`;
      const dot = el('i', 'midi-dot');
      dot.style.opacity = String(s.midi.activity[d.id] ?? 0);
      chip.append(dot, document.createTextNode(d.name));
      chip.title = `${d.name} — ${d.enabled ? 'enabled' : 'disabled'}; click to ${d.enabled ? 'disable' : 'enable'}`;
      chip.setAttribute('role', 'button');
      chip.tabIndex = 0;
      const toggle = () => this.hooks.onMidiToggle?.(d.id, !d.enabled);
      chip.addEventListener('click', toggle);
      chip.addEventListener('keydown', e => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); toggle(); } });
      this.midi.append(chip);
    }

    if (s.osc?.enabled) {
      this.osc.style.display = '';
      const last = s.osc.recent?.[0];
      const network = s.osc.allowNetwork ?? s.osc.lan ?? false;
      this.osc.textContent = `OSC ${s.osc.port} · ${network ? 'NETWORK' : 'LOCAL'}`;
      this.osc.title = last ? `Last: ${last.address} ${last.args.join(' ')}` : 'OSC listening; open the OSC In card for route counters.';
      this.osc.classList.toggle('warn', network);
    } else {
      this.osc.style.display = 'none';
    }

    this.showTransport();
  }
}
