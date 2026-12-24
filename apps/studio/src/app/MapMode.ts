// SPDX-License-Identifier: GPL-3.0-only
/**
 * Map mode (0024 §3.7, §3.4; 0026 §4.1). A toolbar toggle; Esc leaves. Two ways round:
 * click an output first, then every parameter it should move (a click on the card itself lists all of its
 * parameters); or click a parameter, then an output, or move a controller. Clicking a free parameter arms it:
 * a moved MIDI CC goes through the existing `midiLearn` bar (30 s engine timeout), and an OSC message
 * comes from the controller stream (`oscUnmatched` only while armed, `kinds: []` when disarmed). There is
 * no hidden-Monitor fallback: without the capability OSC learn is disabled with a reason.
 */
import type { ControllerEvent, EngineClient } from '../engine/EngineClient';
import type { Endpoint } from '../patch/types';
import { el } from './dom';
import type { Mapping, OscLearnEvent, TargetState } from './mappings';

const START = 'Click an output, then the parameters it should move. Or click a parameter first.';

/** Every parameter control on a card: knobs, number fields, segments and toggles (not param ports). */
export const PARAM_CONTROL = '.module[data-id] [data-param]:not(.port)';
export const OSC_LEARN_UNAVAILABLE = 'OSC learn is unavailable: this engine has no controller stream.';
export const OSC_LEARN_NO_INPUT = 'OSC learn needs an OSC In listening on a port; add one first.';

export interface MapModeHost {
  engine(): EngineClient;
  targetState(target: Endpoint): TargetState;
  label(target: Endpoint): string;
  /** Ports with an OSC In route the engine reports as listening. */
  oscPorts(): number[];
  ccLearnAvailable(): boolean;
  beginCcLearn(target: Endpoint): void;
  cancelCcLearn(): void;
  /** What this address already moves; such a message is offered, never taken by itself. */
  oscAlreadyMoves(ev: OscLearnEvent): string[];
  commitOsc(target: Endpoint, ev: OscLearnEvent): void;
  selectOwned(owner: Mapping): void;
  changed(): void;
  /** Map an output to a parameter, drawn as a label. */
  connect(from: Endpoint, to: Endpoint): void;
  /** A card was clicked beside its controls: choose from all of its parameters. */
  pickParam(e: MouseEvent, module: number, pick: (param: string) => void): void;
}

/** Hello capability, as RealEngine and FakeEngine expose it. */
export function hasControllerStream(engine: EngineClient): boolean {
  const caps = (engine as { capabilities?: unknown }).capabilities;
  return typeof engine.controllerStream === 'function' && (!Array.isArray(caps) || caps.includes('controllerStream'));
}

export class MapMode {
  readonly root = el('div', 'map-bar');
  private message = el('span', 'map-message');
  /** Offered when the only OSC arriving already moves something else. */
  private share = el('button', 'learn-btn') as HTMLButtonElement;
  private shared: OscLearnEvent | null = null;
  private on = false;
  private target: Endpoint | null = null;
  private source: { at: Endpoint; jack: HTMLElement; name: string } | null = null;
  private oscArmed = false;
  private offController: (() => void) | null = null;

  constructor(private readonly h: MapModeHost, readonly button: HTMLButtonElement) {
    this.root.dataset.testid = 'map-bar';
    this.root.setAttribute('role', 'status');
    this.root.hidden = true;
    const done = el('button', 'learn-btn', 'Done') as HTMLButtonElement;
    done.type = 'button';
    done.addEventListener('click', () => this.toggle(false));
    this.share.type = 'button'; this.share.hidden = true; this.share.dataset.testid = 'map-share';
    this.share.addEventListener('click', () => { if (this.shared) this.takeOsc(this.shared); });
    this.root.append(el('strong', 'map-title', 'Map mode'), this.message, this.share, done);
    button.setAttribute('aria-pressed', 'false');
  }

  get active(): boolean { return this.on; }

  toggle(on = !this.on): void {
    if (on === this.on) return;
    this.on = on;
    this.button.setAttribute('aria-pressed', String(on));
    document.body.classList.toggle('map-mode', on);
    this.root.hidden = !on;
    if (on) {
      this.say(START);
      window.addEventListener('pointerdown', this.onPointer, true);
      window.addEventListener('keydown', this.onKey, true);
    } else {
      this.disarm(true);
      this.dropSource();
      window.removeEventListener('pointerdown', this.onPointer, true);
      window.removeEventListener('keydown', this.onKey, true);
    }
    this.h.changed();
  }

  /** The CC path committed or closed through the learn bar: drop the OSC half of the arm. */
  learnDone(): void { if (this.target) { this.disarm(false); this.say(START); } }

  private dropSource(): void { this.source?.jack.classList.remove('map-armed'); this.source = null; }

  private say(text: string): void { this.message.textContent = text; }

  private onKey = (e: KeyboardEvent) => {
    if (e.key !== 'Escape') return;
    e.preventDefault(); e.stopImmediatePropagation();
    this.toggle(false);
  };

  private onPointer = (e: PointerEvent) => {
    if (e.button !== 0) return;
    const hit = e.target as HTMLElement;
    const jack = hit.closest<HTMLElement>('.port[data-direction="output"][data-kind="signal"]');
    if (jack) {
      e.preventDefault(); e.stopPropagation();
      const at = { module: Number(jack.dataset.module), port: jack.dataset.port! }, name = jack.title.replace(/^Output: /, '').split(' · ')[0];
      if (this.target) {
        const to = this.target;
        this.disarm(true);
        this.h.connect(at, to);
        this.say(START);
        return;
      }
      const same = this.source?.jack === jack;
      this.dropSource();
      if (same) { this.say(START); return; }
      this.source = { at, jack, name };
      jack.classList.add('map-armed');
      this.say(`Click what ${name} should move, or a module for the list of all its parameters.`);
      return;
    }
    const knob = hit.closest<HTMLElement>(PARAM_CONTROL), card = hit.closest<HTMLElement>('.module');
    if (this.source && card && !hit.closest('.module-header')) {
      const module = Number(card.dataset.id), from = this.source.at;
      if (knob || !hit.closest('button, select, input')) {
        e.preventDefault(); e.stopPropagation();
        if (!knob) { this.h.pickParam(e, module, port => this.h.connect(from, { module, port })); return; }
        const to = { module, port: knob.dataset.param! }, st = this.h.targetState(to);
        if (st.state === 'setparam-only') this.say(this.h.label(to) + ': ' + st.reason);
        else this.h.connect(from, to);
        return;
      }
    }
    if (!knob) return;
    e.preventDefault(); e.stopPropagation();
    const target = { module: Number(knob.closest<HTMLElement>('.module')!.dataset.id), port: knob.dataset.param! };
    const st = this.h.targetState(target);
    if (st.state === 'setparam-only') { this.say(this.h.label(target) + ': ' + st.reason); return; }
    if (st.state === 'owned') { this.h.selectOwned(st.owner); this.say(this.h.label(target) + ' is mapped to ' + st.owner.source.label + '.'); return; }
    this.arm(target);
  };

  private arm(target: Endpoint): void {
    this.disarm(true);
    this.target = target;
    const ways: string[] = ['click an output'];
    let note = '';
    if (this.h.ccLearnAvailable()) { ways.push('move a MIDI CC'); this.h.beginCcLearn(target); }
    const engine = this.h.engine();
    if (!hasControllerStream(engine)) note = OSC_LEARN_UNAVAILABLE;
    else if (!this.h.oscPorts().length) note = OSC_LEARN_NO_INPUT;
    else {
      ways.push('send an OSC message');
      this.offController = engine.onController?.(events => this.onController(events)) ?? null;
      engine.controllerStream!({ kinds: ['osc'], oscUnmatched: true });
      this.oscArmed = true;
    }
    this.say('Mapping ' + this.h.label(target) + (ways.length ? ': ' + ways.join(', or ') + '.' : '.') + (note ? ' ' + note : ''));
  }

  private onController(events: ControllerEvent[]): void {
    const target = this.target;
    if (!target || !this.oscArmed) return;
    const ports = this.h.oscPorts();
    // A running sequencer streams OSC all the time. Its addresses already move something, so taking the
    // first one would silently tie this parameter to that one; keep listening and offer it instead.
    for (const e of events) {
      if (e.kind !== 'osc' || !ports.includes(e.port)) continue;
      const ev = { port: e.port, address: e.address };
      const moves = this.h.oscAlreadyMoves(ev);
      if (!moves.length) { this.takeOsc(ev); return; }
      if (this.shared?.address === ev.address && this.shared.port === ev.port) continue;
      this.shared = ev;
      this.share.hidden = false;
      this.share.textContent = `Use ${ev.address} too`;
      this.share.title = `${ev.address} already moves ${moves.join(', ')}. Using it here ties them together.`;
    }
  }

  private takeOsc(ev: OscLearnEvent): void {
    const target = this.target;
    if (!target) return;
    this.disarm(true);
    this.say(START);
    this.h.commitOsc(target, ev);
  }

  private disarm(cancelCc: boolean): void {
    this.shared = null; this.share.hidden = true;
    if (this.oscArmed) {
      this.oscArmed = false;
      this.offController?.(); this.offController = null;
      this.h.engine().controllerStream?.({ kinds: [] });
    }
    if (this.target && cancelCc) this.h.cancelCcLearn();
    this.target = null;
  }
}
