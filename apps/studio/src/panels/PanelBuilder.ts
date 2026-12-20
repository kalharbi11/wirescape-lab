// SPDX-License-Identifier: GPL-3.0-only
import type { ModuleDescriptor, ModuleParam } from '../modules/types';
import type { Device } from '../engine/EngineClient';
import type { Connection, Endpoint } from '../patch/types';
import type { PatchDoc, RouteEdit } from '../patch/PatchDoc';
import type { Ticker } from '../runtime/Ticker';
import type { ModuleRegistry } from '../modules/registry';
import { findParam, formatValue } from '../modules/registry';
import { resolveLayout, sectionParams, sectionRows, isSliderRun, SLIDER_W, type KnobTier, type PanelOverride, type PanelSection, type ResolvedLayout } from './layouts';
import { el } from '../app/dom';
import {
  MODULE_PRESETS, buildPresetFile, deleteUserPreset, describeMerge, mergeUserPresets, onUserPresetsChanged,
  parsePresetFile, matchingPreset, resolvePreset, saveUserPreset, userPresets,
} from '../app/modulePresets';
import { downloadTextFile, pickTextFile } from '../app/presetFiles';
import { Knob } from './widgets/Knob';
import { MacroKnob } from './widgets/MacroKnob';
import { sourceSpan } from '../app/mappings';
import { Segmented } from './widgets/Segmented';
import { Selector } from './widgets/Selector';
import { Toggle } from './widgets/Toggle';
import { NumberBox } from './widgets/NumberBox';
import { Fader } from './widgets/Fader';
import { Slider } from './widgets/Slider';
import { buildPane, type Pane } from './panes';
import { ReadoutsPane, readoutsOf } from './widgets/Readouts';
import type { GrooveHost } from './widgets/GroovePane';
import type { DataSlotHost } from './dataSlot';

export interface PanelHost {
  doc: PatchDoc;
  ticker: Ticker;
  registry: ModuleRegistry;
  /** Write a parameter through the engine; rolls back if it refuses. */
  commitParam(moduleId: number, paramId: string, value: number, commit: boolean): void;
  /** Bundle existing setParam commands into one undoable gesture. */
  applyModulePreset(moduleId: number, values: Readonly<Record<string, number>>): void;
  toast(message: string, tone?: 'info' | 'error'): void;
  commitModAmount(c: Connection, amount: number, commit: boolean): void;
  /** Open the mapping editor for one parameter, next to `anchor`. */
  editMappings?(target: Endpoint, anchor: HTMLElement): void;
  /** Show one hidden mapping cable while its label is under the pointer; null hides it again. */
  peekCable?(c: Connection | null): void;
  listMidiDevices(): Promise<Device[]>;
  setModuleEndpoint(moduleId: number, endpoint: string, systemName?: string): void;
  describeSource(c: Connection): string;
  /** The cable's user-picked colour, as a CSS colour. */
  cableColor(c: Connection): string;
  /** Device-channel routing (patch `outputs`) as one undoable graph edit; absent hosts show no channel picker. */
  editRoutes?(edit: RouteEdit): void;
  /** Device channels the engine opened (`status.audio.outputChannels`); undefined while no device stream runs. */
  outputChannels?(): number | undefined;
  /** Asks the engine to open `channels` device channels; undefined when it lacks capability `outputChannels`. */
  openOutputChannels?(): ((channels: number) => void) | undefined;
  /** Groove draft/Apply services (#498); absent hosts get no Groove editor. */
  groove?: GrooveHost;
  /** Module data slots (read from the patch, write undoable + live); absent hosts get no data-slot panes. */
  data?: DataSlotHost;
}

interface Widget { root: HTMLElement; refresh(): void; destroy(): void }

/**
 * Builds a module's panel from its descriptor. No module-specific code
 * lives here: a new entry in the catalogue gets a working panel with no
 * change to this file. Displays first, then the hero, primaries in a row,
 * trims and selectors last (DESIGN §7).
 */
export class Panel {
  readonly root: HTMLElement;
  readonly layout: ResolvedLayout;
  /** Elements the card puts in its header (e.g. the KNOBS/GRAPH switch). */
  readonly headerEls: HTMLElement[] = [];
  private widgets = new Map<string, Widget>();
  private panes: Pane[] = [];
  private readouts?: ReadoutsPane;
  private sections: { row: HTMLElement; label?: HTMLElement; params: string[] }[] = [];

  constructor(
    private readonly host: PanelHost,
    private readonly moduleId: number,
    private readonly d: ModuleDescriptor,
    ov: PanelOverride | undefined,
    private readonly onLayoutChanged?: () => void,
  ) {
    this.layout = resolveLayout(d, ov);
    this.root = el('div', `panel-core shape-${this.layout.shape}`);

    const displays = el('div', 'panel-displays');
    for (const kind of this.layout.panes) {
      const pane = buildPane(kind, {
        moduleId, ticker: host.ticker, descriptor: d, doc: host.doc,
        param: pid => findParam(d, pid),
        getValue: pid => this.value(pid),
        setValue: (pid, v, commit = true) => host.commitParam(moduleId, pid, v, commit),
        options: this.layout.paneOptions[kind] ?? {},
        knob: (pid, tier, name, look) => {
          const p = findParam(d, pid);
          return p ? this.buildKnob(name ? { ...p, name } : p, tier, undefined, look) : null;
        },
        groove: host.groove,
        data: host.data,
        layoutChanged: () => requestAnimationFrame(() => { if (this.root.isConnected) this.onLayoutChanged?.(); }),
      });
      if (!pane) continue;
      this.panes.push(pane);
      displays.append(pane.root);
      if (pane.headerEl) this.headerEls.push(pane.headerEl);
    }
    if (this.panes.length) this.root.append(displays);

    const controls = el('div', 'panel-controls');
    for (const s of this.layout.sections) this.buildSection(s, controls);
    if (d.id === 'midi.in') {
      const row = el('div', 'control-row select-row');
      const sel = el('select', 'input-select') as HTMLSelectElement;
      sel.dataset.testid = `midi-endpoint-${moduleId}`;
      sel.setAttribute('aria-label', 'MIDI input device');
      const sysOf = (d: Device) => d.system_name ?? (d.id.includes('|') ? d.id.slice(d.id.indexOf('|') + 1) : '');
      const ALL = 'all_enabled';
      const SAVED = '\u0000saved';
      let devices: Device[] = [];
      const saved = () => {
        const cfg = host.doc.modules.get(moduleId)?.config as Record<string, unknown> | undefined;
        const endpoint = cfg && typeof cfg.endpoint === 'string' ? cfg.endpoint : ALL;
        const systemName = cfg && typeof cfg.system_name === 'string' ? cfg.system_name : '';
        return { endpoint, systemName };
      };
      const refresh = async () => {
        try { devices = await host.listMidiDevices(); } catch { /* keep saved choice */ }
        if (!sel.isConnected) return;
        const { endpoint, systemName } = saved();
        const items = [{ value: ALL, label: 'All enabled devices' },
          ...devices.map(d => ({ value: d.id, label: d.name }))];
        let selected = ALL;
        if (endpoint !== ALL) {
          const match = devices.find(d => d.name === endpoint && sysOf(d) === systemName);
          if (match) selected = match.id;
          else {
            selected = SAVED;
            items.push({ value: SAVED, label: `${endpoint} (not connected)` });
          }
        }
        sel.replaceChildren(...items.map(item => {
          const option = document.createElement('option');
          option.value = item.value; option.textContent = item.label;
          return option;
        }));
        sel.value = selected;
      };
      sel.addEventListener('change', () => {
        if (sel.value === SAVED) return;
        if (sel.value === ALL) { host.setModuleEndpoint(moduleId, ALL); return; }
        const d = devices.find(x => x.id === sel.value);
        if (d) host.setModuleEndpoint(moduleId, d.name, sysOf(d));
      });
      row.append(el('div', 'control-caption', 'MIDI input'), sel);
      controls.append(row);
      void refresh();
      this.widgets.set('config.endpoint', { root: row, refresh: () => { void refresh(); },
        destroy() { /* contained by the card */ } });
    }
    if (d.parameters.length) {
      // Shipped presets (A154) then the user's own; the select appears once there is at least one.
      // Save stores every parameter's current value under a name typed inline (window.prompt is not
      // available in the desktop app); delete removes the user preset the card currently matches.
      const wrap = el('div', 'module-presets');
      const label = el('span', 'module-preset-label', 'Presets');
      const select = el('select', 'module-preset-select') as HTMLSelectElement;
      select.dataset.testid = 'module-presets-' + moduleId;
      select.setAttribute('aria-label', 'Presets for ' + d.name);
      const save = el('button', 'module-preset-btn', '+') as HTMLButtonElement;
      save.type = 'button';
      save.title = 'Save preset…';
      save.setAttribute('aria-label', 'Save preset for ' + d.name);
      save.dataset.testid = 'preset-save-' + moduleId;
      const del = el('button', 'module-preset-btn', '×') as HTMLButtonElement;
      del.type = 'button';
      del.dataset.testid = 'preset-delete-' + moduleId;
      const nameInput = el('input', 'module-preset-name') as HTMLInputElement;
      nameInput.type = 'text';
      nameInput.placeholder = 'Preset name';
      nameInput.maxLength = 64;
      nameInput.setAttribute('aria-label', 'New preset name for ' + d.name);
      nameInput.dataset.testid = 'preset-name-' + moduleId;
      const option = (name: string, value: string) => {
        const o = el('option', '', name) as HTMLOptionElement;
        o.value = value; return o;
      };
      const USER = 'user:';
      const params = () => host.doc.modules.get(moduleId)?.parameters ?? {};
      let naming = false;
      // File menu: export this module's / all presets, import from a file (workshop preset-files).
      const more = el('button', 'module-preset-btn', '\u22EF') as HTMLButtonElement;
      more.type = 'button';
      more.title = 'Export or import presets';
      more.setAttribute('aria-label', 'Preset files for ' + d.name);
      more.dataset.testid = 'preset-menu-' + moduleId;
      let popover: HTMLElement | null = null;
      const closeMenu = () => { popover?.remove(); popover = null; document.removeEventListener('pointerdown', outside, true); };
      const outside = (e: Event) => { if (popover && !popover.contains(e.target as Node) && e.target !== more) closeMenu(); };
      const exportFile = (all: boolean) => {
        const doc = buildPresetFile(all ? undefined : d.id);
        if (!doc) { host.toast(all ? 'You have no saved presets to export.' : `No saved presets for ${d.name} to export.`, 'error'); return; }
        const n = Object.values(doc.modules).reduce((a, l) => a + l.length, 0);
        downloadTextFile(all ? 'wirescape-presets.wirescape-presets.json' : `${d.id.replace(/[^\w.-]+/g, '-')}.wirescape-presets.json`,
          JSON.stringify(doc, null, 2));
        host.toast(`Exported ${n} preset${n === 1 ? '' : 's'}.`);
      };
      const importFile = async () => {
        const text = await pickTextFile();
        if (text === null) return;
        try {
          const report = mergeUserPresets(parsePresetFile(text), id => host.registry.get(id));
          host.toast(describeMerge(report), report.added || report.unchanged ? 'info' : 'error');
        } catch (error) {
          host.toast(error instanceof Error ? error.message : 'Could not import presets.', 'error');
        }
      };
      more.addEventListener('click', () => {
        if (popover) { closeMenu(); return; }
        popover = el('div', 'module-preset-menu');
        popover.setAttribute('role', 'menu');
        popover.dataset.testid = 'preset-menu-list-' + moduleId;
        const item = (text: string, testid: string, run: () => void, disabled = false) => {
          const b = el('button', 'module-preset-menu-item', text) as HTMLButtonElement;
          b.type = 'button'; b.setAttribute('role', 'menuitem'); b.disabled = disabled;
          b.dataset.testid = testid + '-' + moduleId;
          b.addEventListener('click', () => { closeMenu(); run(); });
          return b;
        };
        popover.append(
          item('Export this module\u2019s presets', 'preset-export', () => exportFile(false), userPresets(d.id).length === 0),
          item('Export all my presets', 'preset-export-all', () => exportFile(true), buildPresetFile() === null),
          item('Import presets from file\u2026', 'preset-import', () => void importFile()));
        const r = more.getBoundingClientRect();
        popover.style.top = `${Math.round(r.bottom + 2)}px`;
        popover.style.right = `${Math.max(4, Math.round(window.innerWidth - r.right))}px`;
        document.body.append(popover);
        document.addEventListener('pointerdown', outside, true);
      });
      more.addEventListener('keydown', e => { if (e.key === 'Escape') closeMenu(); });
      const refreshPreset = () => {
        const shipped = MODULE_PRESETS[d.id] ?? [];
        const own = userPresets(d.id);
        select.replaceChildren(option('Custom', ''), ...shipped.map(p => option(p.name, p.name)));
        if (own.length) {
          const group = el('optgroup', '') as HTMLOptGroupElement;
          group.label = 'My presets';
          group.append(...own.map(p => option(p.name, USER + p.name)));
          select.append(group);
        }
        let match: string | null = null;
        try { match = matchingPreset(d, params()); }
        catch { match = null; } // Invalid preset data must not break card refresh.
        const mine = match !== null && !shipped.some(p => p.name === match);
        select.value = match === null ? '' : mine ? USER + match : match;
        del.hidden = !mine;
        del.title = mine ? `Delete preset "${match}"` : '';
        del.setAttribute('aria-label', del.title || 'Delete preset');
        const any = shipped.length + own.length > 0;
        wrap.replaceChildren(...(naming ? [label, nameInput] : any ? [label, select, save, del, more] : [save, more]));
      };
      select.addEventListener('change', () => {
        const value = select.value;
        const preset = value.startsWith(USER)
          ? userPresets(d.id).find(p => USER + p.name === value)
          : (MODULE_PRESETS[d.id] ?? []).find(p => p.name === value);
        if (!preset) { refreshPreset(); return; }
        let values: Readonly<Record<string, number>>;
        try {
          // Only invalid metadata is caught here; engine/application failures
          // must not be misreported as validation errors after a partial edit.
          values = resolvePreset(d, preset);
        } catch (error) {
          host.toast(error instanceof Error ? error.message : 'Invalid module preset.', 'error');
          refreshPreset();
          return;
        }
        host.applyModulePreset(moduleId, values);
        refreshPreset();
      });
      const finishNaming = (commit: boolean) => {
        if (!naming) return;
        naming = false;
        const name = nameInput.value;
        if (commit && name.trim()) {
          try {
            const saved = saveUserPreset(d, name, params());
            host.toast(`Saved preset "${saved.name}".`);
          } catch (error) {
            host.toast(error instanceof Error ? error.message : 'Could not save preset.', 'error');
          }
        }
        refreshPreset();
      };
      save.addEventListener('click', () => {
        naming = true;
        nameInput.value = '';
        refreshPreset();
        nameInput.focus();
      });
      nameInput.addEventListener('keydown', e => {
        if (e.key === 'Enter') { e.preventDefault(); finishNaming(true); }
        else if (e.key === 'Escape') { e.preventDefault(); finishNaming(false); }
        e.stopPropagation(); // typing a name must not trigger canvas shortcuts
      });
      nameInput.addEventListener('blur', () => finishNaming(false));
      del.addEventListener('click', () => {
        const value = select.value;
        if (!value.startsWith(USER)) return;
        const name = value.slice(USER.length);
        try {
          if (deleteUserPreset(d.id, name)) host.toast(`Deleted preset "${name}".`);
        } catch (error) {
          host.toast(error instanceof Error ? error.message : 'Could not delete preset.', 'error');
        }
        refreshPreset();
      });
      this.headerEls.push(wrap);
      this.widgets.set('preset.header', {
        root: wrap, refresh: refreshPreset, destroy() { closeMenu(); stopListening(); },
      });
      const stopListening = onUserPresetsChanged(() => { if (!naming) refreshPreset(); });
      refreshPreset();
    }

    this.root.append(controls);
    // Declared readouts (0029 §5): rows appear only once a value arrives, so a static card is unchanged.
    const decls = readoutsOf(d);
    if (decls.length) {
      this.readouts = new ReadoutsPane(moduleId, decls, host.ticker, this.root, this.layout.readoutRows);
    }
    this.refreshVisibility();
  }

  /**
   * One section into `into`: a label, then either its rows of controls or, for a grid
   * section, its cells side by side (each built the same way). A `band` section is wrapped
   * in an inset surface. Every row and grid registers for visibility like a flat section.
   */
  private buildSection(s: PanelSection, into: HTMLElement): void {
    if (s.tone === 'band') {
      const band = el('div', 'panel-band');
      into.append(band);
      into = band;
    }
    const grid = !!s.cells?.length;
    const label = s.label ? el('div', grid ? 'section-label group-label' : 'section-label', s.label) : undefined;
    if (label) into.append(label);
    if (grid) {
      const cells = el('div', 'panel-cells');
      const total = s.cells!.reduce((n, c) => n + (c.grow ?? 1), 0);
      for (const c of s.cells!) {
        const cell = el('div', 'panel-cell');
        cell.style.flex = `0 0 ${((c.grow ?? 1) / total) * 100}%`;
        this.buildSection(c, cell);
        cells.append(cell);
      }
      into.append(cells);
      this.sections.push({ row: cells, label, params: sectionParams(s) });
      return;
    }
    sectionRows(s).forEach((ids, i) => {
      const row = el('div', 'panel-row');
      if (isSliderRun(ids, this.layout.widgets)) {
        row.classList.add('slider-stack');
        row.style.gridTemplateColumns = `repeat(${Math.min(s.columns ?? 1, ids.length)}, ${SLIDER_W}px)`;
      } else if (s.columns) row.style.maxWidth = `${s.columns * 92}px`;
      for (const id of ids) {
        const p = findParam(this.d, id);
        if (!p) continue;
        const w = this.buildWidget(p, !!s.hero);
        if (w) { this.widgets.set(id, w); row.append(w.root); }
      }
      into.append(row);
      this.sections.push({ row, label: i === 0 ? label : undefined, params: ids });
    });
  }

  /** Re-read every value from the document (after undo, load, or refusal). */
  refresh(): void {
    for (const w of this.widgets.values()) w.refresh();
    this.refreshVisibility();
    for (const p of this.panes) p.refresh?.();
  }
  /** Repaint one parameter's widget, if it has one. */
  refreshParam(id: string): void {
    this.widgets.get(id)?.refresh();
    // A manual knob/CC edit changes the current preset match even though
    // the header selector is not a widget for that parameter ID.
    this.widgets.get('preset.header')?.refresh();
    this.refreshVisibility();
    for (const p of this.panes) p.refresh?.();
  }

  /** Read base document values, never transient DSP modulation. Keep widgets and rails alive. */
  private refreshVisibility(): void {
    let changed = false;
    const show = (node: HTMLElement, visible: boolean) => {
      const display = visible ? '' : 'none';
      if (node.style.display !== display) { node.style.display = display; changed = true; }
    };
    for (const p of this.d.parameters) {
      const w = this.widgets.get(p.id);
      if (!w) continue;
      const gate = p.visibleWhen;
      // Malformed/future metadata must not silently discard an otherwise usable control.
      const valid = gate && typeof gate.param === 'string' && findParam(this.d, gate.param)
        && Array.isArray(gate.values) && gate.values.every(v => typeof v === 'number' && Number.isFinite(v));
      show(w.root, !valid || gate.values.includes(this.value(gate.param)));
    }
    for (const s of this.sections) {
      const visible = s.params.some(id => {
        const w = this.widgets.get(id);
        return w && w.root.style.display !== 'none';
      });
      show(s.row, visible);
      if (s.label) show(s.label, visible);
    }
    if (changed && this.root.isConnected) this.onLayoutChanged?.();
  }

  destroy(): void {
    for (const w of this.widgets.values()) w.destroy();
    for (const p of this.panes) p.destroy();
    this.readouts?.destroy();
  }

  private value(id: string): number {
    return this.host.doc.param(this.moduleId, id) ?? findParam(this.d, id)?.default ?? 0;
  }

  private buildWidget(p: ModuleParam, heroSection: boolean): Widget | null {
    const L = this.layout;
    const kind = L.widgets[p.id] ?? 'knob';
    const label = L.short[p.id] ?? p.name;
    const named: ModuleParam = { ...p, name: label };
    const moduleId = this.moduleId;
    const get = () => this.value(p.id);
    const set = (v: number, commit = true) => this.host.commitParam(moduleId, p.id, v, commit);

    switch (kind) {
      case 'segmented': return new Segmented({ param: named, moduleId, getValue: get, setValue: v => set(v) });
      case 'select': return new Selector({ param: named, moduleId, getValue: get, setValue: v => set(v) });
      case 'toggle': return new Toggle({
        param: named, moduleId, getValue: get, setValue: v => set(v), ticker: this.host.ticker,
        getMods: () => this.host.doc.modsInto(moduleId, p.id),
      });
      case 'number': {
        const nb = new NumberBox({ param: named, moduleId, getValue: get, setValue: set });
        // A number in the hero role (e.g. tempo) is drawn large, like the kit's clock (DESIGN §4.2).
        if (L.roles[p.id] === 'hero') nb.root.classList.add('big');
        return nb;
      }
      case 'slider': return new Slider({ param: named, moduleId, getValue: get, setValue: set, ticker: this.host.ticker });
      case 'fader': return new Fader({ param: named, moduleId, getValue: get, setValue: set, ticker: this.host.ticker });
      case 'readout': {
        const root = el('div', 'control-number static');
        const val = el('div', 'control-readout');
        root.append(el('div', 'control-label', label), val);
        const refresh = () => {
          const f = formatValue(p, get());
          val.textContent = f.unit === "%" ? `${f.text}%` : f.unit ? `${f.text} ${f.unit}` : f.text;
        };
        refresh();
        return { root, refresh, destroy() { /* static */ } };
      }
      default: {
        let tier = L.tiers[p.id] ?? 'M';
        if (heroSection && tier === 'S' && L.roles[p.id] !== 'trim') tier = 'M';
        const musical = this.d.id === 'essentials.vco' && p.id === 'frequency' ? 'vco'
          : this.d.id === 'ports.macro_oscillator' && p.id === 'coarse' ? 'macro-coarse' : undefined;
        const knob = this.buildKnob(named, tier, musical);
        if (L.accent && L.roles[p.id] === 'hero') knob.root.dataset.accent = L.accent;
        if (kind === 'macro') return new MacroKnob(knob, {
          param: named, moduleId, doc: this.host.doc, registry: this.host.registry,
          describeSource: c => this.host.describeSource(c),
          layoutChanged: () => this.onLayoutChanged?.(),
          editMappings: (t, anchor) => this.host.editMappings?.(t, anchor),
          peekCable: c => this.host.peekCable?.(c),
        });
        return knob;
      }
    }
  }
  private buildKnob(param: ModuleParam, tier: KnobTier, musical?: 'vco' | 'macro-coarse',
    look?: { size?: number; bare?: boolean }): Knob {
    const moduleId = this.moduleId, t = this.host.ticker;
    return new Knob({
      param, moduleId, tier, ticker: t, musical, size: look?.size, bare: look?.bare,
      pitchConnected: musical === 'vco' ? () => this.host.doc.connections.some(c =>
        c.to.module === moduleId && c.to.port === 'pitch') : undefined,
      getValue: () => this.value(param.id),
      setValue: (v, commit) => this.host.commitParam(moduleId, param.id, v, commit),
      getMods: () => this.host.doc.modsInto(moduleId, param.id),
      describeSource: c => this.host.describeSource(c),
      cableColor: c => this.host.cableColor(c),
      sourceSpan: c => sourceSpan(this.host.doc.view(), this.host.registry, c.from),
      sourceValue: c => t.last?.outputs?.[`${c.from.module}:${c.from.port}`] ?? 0,
    });
  }
}
