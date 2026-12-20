// SPDX-License-Identifier: GPL-3.0-only
import { connKey } from './../patch/types';
import { ModuleRegistry, findParam, findPort } from '../modules/registry';
import { PanelOverrides } from '../panels/layouts';
import { ioObject } from '../patch/ioProjection';
import { PatchDoc, type RouteEdit } from '../patch/PatchDoc';
import { History, type HistoryCheckpoint } from '../patch/History';
import type { Connection, Endpoint, PatchUi, PatchV2 } from '../patch/types';
import { MAPPING_SOURCE_MODULES, deriveMappings, mappingSource, ownerRefusal, planMappingRange, planAddMapping, planRemoveMapping, planAddMacroPage, planOscLearn, alsoMovedByCc, replacesKnob, type MappingView, oscAlreadyMoves, moduleName, paramName, targetState, type MappingGraphEdit, type OscLearnEvent } from './mappings';
import { MappingsPanel } from './MappingsPanel';
import { MappingEditor } from '../canvas/MappingEditor';
import { MapMode, PARAM_CONTROL } from './MapMode';
import { FakeEngine } from '../engine/FakeEngine';
import { RealEngine, sameConfig, type DeferredCompletion } from '../engine/RealEngine';
import { EngineRefusal, type SystemStatus, type EngineClient, type Device } from '../engine/EngineClient';
import { Ticker } from '../runtime/Ticker';
import { PatchCanvas, type Selection } from '../canvas/PatchCanvas';
import { findFreeSpot, type Rect } from '../canvas/freeSpot';
import { CanvasPane } from '../panels/widgets/canvasBase';
import type { PortDirection } from '../modules/types';
import { Library } from './Library';
import { SelectionBar } from './SelectionBar';
import { QuickAdd } from './QuickAdd';
import { Toasts } from '../system/Toasts';
import { StatusBar } from '../system/StatusBar';
import { ComputerKeyboard, isTyping } from './Keyboard';
import { OnScreenKeyboard } from './OnScreenKeyboard';
import { DevPanel } from './DevPanel';
import { Modal, field, select, switchButton } from './Modal';
import { showBundleExport } from './bundleExportDialog';
import { showOscEditor, genericOscDefaults, readOscConfig, type OscConfig, type OscRow } from './OscEditor';
import { showOscOutEditor, genericOscOutDefaults, type OscOutConfig } from './OscOutEditor';
import { readOscRaw } from './oscCapture';
import { readScriptLink, type ScriptLink, type ScriptLinkNotice, type ScriptingApi, type ScriptFilesApi } from './scriptLink';
import { oscEditorSource, oscConstructionChanged, splitOscEditorSave } from './ioData';
import { STARTERS, BUNDLED_STARTERS, DEFAULT_STARTER, type Starter } from './starters';
import { CURATED_PATCHES } from './curated';
import { sharedPatches } from './SharedPatches';
import { playableStarters } from '../web/starters';
import { loadPrefs, savePrefs, applyPrefs, detectSlowDevice, type Preferences } from '../theme/theme';
import { el } from './dom';
import { GrooveSession } from '../groove/GrooveSession';
import type { GrooveConfig } from '../groove/pattern';
import { GROOVE, newGrooveConfig } from '../groove/pattern';
import { MidiLearn } from './MidiLearn';
import { MODULE_PRESETS, describeMerge, loadModulePresets, mergeUserPresets, userPresetsForModules } from './modulePresets';
import { commitLearn, forgetLearn, learnedCables, type LearnCapture, type LearnServices, type LearnTarget } from './ccLearn';
import demoChaos from '../../../../host/examples/class_demo_1_chaos.json' with { type: 'json' };
import demoSub from '../../../../host/examples/class_demo_2_subtractive.json' with { type: 'json' };
import demoMacro from '../../../../host/examples/class_demo_3_macro.json' with { type: 'json' };

const AUTOSAVE_KEY = 'wirescape.autosave.v2';
const ACTIVE_SESSION_KEY = 'wirescape.session.active.v1';
/** Copied modules survive a reload and a patch change, so paste works between patches. */
const CLIPBOARD_KEY = 'wirescape.clipboard.v1';

interface ClipModule { id: number; module: string; parameters: Record<string, number>; pos: [number, number]; label?: string; extra: Record<string, unknown> }
interface Clip { modules: ClipModule[]; connections: Connection[]; colors: Record<string, string>;
  /** How each modulation was drawn (`ui.mappingView`); absent in an older clipboard. */
  views?: Record<string, MappingView> }
type PlayingDocument = {
  patch: PatchV2; name: string; bundled: boolean; dirty: boolean;
  restoreHistory?: HistoryCheckpoint;
  configReconciliations?: { before: PatchV2; after: PatchV2 }[];
};

/** A101 has already restored either the prior patch or the actual acknowledged graph. */
class MappingAckRefusal extends Error {}

/** 0008 decision 8: tempo source of newly created Clock modules (Groove: see the Result). One constant; the owner may overrule it. */
const NEW_MODULE_TEMPO_DEFAULT: 'host' | 'internal' = 'host';

export class App {
  readonly root: HTMLElement;
  private doc = new PatchDoc();
  /** Applied vs draft Groove patterns; every whole-graph load is projected through it (#498). */
  private readonly grooves = new GrooveSession(this.doc);
  private ticker = new Ticker();
  private engine: FakeEngine | RealEngine;
  private maxModuleId = 0;
  private canvas!: PatchCanvas;
  private mappingsPanel!: MappingsPanel;
  private mappingEditor!: MappingEditor;
  private mapMode!: MapMode;
  private library!: Library;
  private libraryScrim!: HTMLButtonElement;
  private menuBtn!: HTMLButtonElement;
  private quick!: QuickAdd;
  private toasts = new Toasts();
  private statusBar!: StatusBar;
  private keyboard!: ComputerKeyboard;
  private selectionBar!: SelectionBar;
  private piano!: OnScreenKeyboard;
  private devPanel!: DevPanel;
  private settings = new Modal('settings-modal');
  private oscEditor = new Modal('osc-editor');
  private shortcuts = new Modal('shortcuts-modal');
  private patchBrowser = new Modal('patch-browser');
  private bundleExport = new Modal('bundle-export');
  private bundledPatch = false;
  private recovery = new Modal('recovery-modal');
  private recoveryPending = false;
  private prefs: Preferences;
  private patchName = 'Untitled';
  private zoomLabel!: HTMLElement;
  private dirtyDot!: HTMLElement;
  private nameEl!: HTMLElement;
  private draftLabel!: HTMLElement;
  private learnApplyingEl!: HTMLElement;
  private learnRestartPrompt: HTMLElement | null = null;
  private learnSettled: Promise<void> | null = null;
  private openDraftButton!: HTMLButtonElement;
  private applyDraftButton!: HTMLButtonElement;
  private backToPlayingButton!: HTMLButtonElement;
  private readonly draftEngine: FakeEngine;
  private refusedDraft: { patch: PatchV2; name: string; bundled: boolean } | null = null;
  private draftVisible = false;
  private documentBusy = false;
  private mappingGraphEngine: EngineClient | null = null;
  private viewEpoch = 0;
  private readEpoch = 0;
  private playingSnapshot: PlayingDocument | null = null;
  /** During an explicit namespace load, a terminal still belongs to the
   * old playing document until the load ACK, never to the opening patch. */
  private openingPatch: { previous?: PlayingDocument } | null = null;
  private octaveEl!: HTMLElement;
  private lastStatus: SystemStatus | null = null;
  private learn!: MidiLearn;
  private learnEpoch = -1;
  private fileInput!: HTMLInputElement;
  private history!: History;
  private snapshotRollback?: HistoryCheckpoint;
  /** One authoritative document/dirty/history anchor for all pending graph
   * snapshots. Incremental requests must drain before the first anchor opens. */
  private graphChain: {
    epoch: number; pending: number; refused: boolean;
    anchor: { patch: PatchV2; dirty: boolean; restoreHistory: HistoryCheckpoint };
    /** Saved cursors are copied at authoring time, before preceding ACKs.
     * Keep only cursors in this in-flight chain, not unrelated history. */
    checkpoints: Set<HistoryCheckpoint>;
    deferredEvents: DeferredCompletion[];
  } | null = null;
  private undoBtn!: HTMLButtonElement;
  private redoBtn!: HTMLButtonElement;
  private clip: Clip | null = null;
  private starterSelect?: HTMLSelectElement;
  private publishedStarters: Starter[] = [];
  private get selectableStarters(): Starter[] {
    return [...STARTERS.filter(s => !CURATED_PATCHES.some(p => p.id === s.id)), ...this.publishedStarters];
  }
  private pasteCount = 0;

  constructor(
    private readonly registry: ModuleRegistry,
    private readonly overrides: PanelOverrides,
  ) {
    this.prefs = loadPrefs();
    if (detectSlowDevice() && this.prefs.profile === 'normal') this.prefs.profile = 'pi';
    applyPrefs(this.prefs);
    this.engine = window.wirescape
      ? new RealEngine(window.wirescape, () => this.draftVisible && this.playingSnapshot
        ? this.playingSnapshot.patch : this.doc.toJSON(), registry)
      : new FakeEngine(registry);
    // Never started: edits to a refused draft must not reach the playing graph.
    this.draftEngine = new FakeEngine(registry);
    // Unapplied Groove drafts never ride along with a reload, an undo or an engine restart.
    const load = this.engine.loadGraph.bind(this.engine);
    const apply = this.engine.applyGraph.bind(this.engine);
    this.engine.loadGraph = (patch: PatchV2) => load(this.grooves.project(patch));
    this.engine.applyGraph = (patch: PatchV2) => apply(this.grooves.project(patch));
    if (this.engine instanceof RealEngine) {
      const applyLive = this.engine.applyGraphLive.bind(this.engine);
      this.engine.applyGraphLive = (patch: PatchV2) => applyLive(this.grooves.project(patch));
    }
    this.root = el('div', 'app');
    this.root.dataset.testid = 'app';
  }

  static async boot(mount: HTMLElement): Promise<App> {
    const [registry, overrides] = await Promise.all([
      ModuleRegistry.load(),
      PanelOverrides.load(),
      loadModulePresets(),
      // Card heights are measured once, so the faces must be ready first.
      Promise.all(['400 11px "IBM Plex Mono"', '500 11px "IBM Plex Mono"', '600 10px "IBM Plex Mono"',
        '400 13px "IBM Plex Sans"', '500 11px "IBM Plex Sans"'].map(f => document.fonts.load(f))).catch(() => undefined),
    ]);
    const app = new App(registry, overrides);
    app.build();
    mount.append(app.root);
    await app.startup();
    return app;
  }

  // ---- construction -----------------------------------------------------

  private build(): void {
    this.selectionBar = new SelectionBar({
      duplicate: () => this.duplicate(),
      copy: () => this.copy(),
      cut: () => this.cut(),
      paste: () => this.paste(),
      remove: () => this.deleteSelection(),
      selectAll: () => this.canvas.selectAll(),
      deselect: () => this.canvas.select({ kind: 'none' }),
      setAdditive: on => { this.canvas.additive = on; },
      canPaste: () => this.hasClipboard(),
    });

    this.library = new Library(this.registry, {
      add: async type => { this.setLibraryOpen(false); await this.addModuleCentred(type); },
      addAt: async (type, x, y) => { this.setLibraryOpen(false); await this.addModuleAt(type, x, y); },
    });

    this.quick = new QuickAdd(this.registry);

    this.learn = new MidiLearn({
      engine: this.engine,
      label: t => this.learnLabel(t),
      deviceName: id => this.lastStatus?.midi.devices.find(d => d.id === id)?.name ?? id.split('|')[0] ?? id,
      commit: (t, c, any) => { this.mapMode.learnDone(); this.commitLearn(t, c, any); },
      toast: (m, tone) => this.toasts.show(m, tone),
    });

    this.canvas = new PatchCanvas({
      midiLearn: {
        available: () => this.learn.available(),
        begin: (m, p) => { this.learnEpoch = this.viewEpoch; this.learn.begin(m, p); },
        mapped: (m, p) => learnedCables(this.doc, { module: m, param: p }).length > 0,
        forget: (m, p) => this.forgetLearn({ module: m, param: p }),
      },
      doc: this.doc,
      canEdit: () => !this.documentBusy,
      ticker: this.ticker,
      registry: this.registry,
      overrides: this.overrides,
      commitParam: (m, p, v, c) => this.commitParam(m, p, v, c),
      applyModulePreset: (m, values) => this.applyModulePreset(m, values),
      commitModAmount: (c, a, commit) => this.commitModAmount(c, a, commit),
      editMappings: (t, anchor) => this.mappingEditor.open(t, anchor),
      peekCable: c => this.canvas.peekCable(c),
      listMidiDevices: () => this.engine.listMidiDevices(),
      setModuleEndpoint: (id, endpoint, sys) => this.setMidiEndpoint(id, endpoint, sys),
      editRoutes: e => this.editRoutes(e),
      outputChannels: () => this.lastStatus?.audio.outputChannels,
      openOutputChannels: () => this.engine.setOutputChannels
        ? n => this.engine.setOutputChannels?.(n) : undefined,
      describeSource: c => this.describeSource(c),
      cableColor: c => `var(--cable-${this.doc.cableColor(connKey(c)) ?? 'ink'})`,
      toast: (m, tone) => this.toasts.show(m, tone),
      quickAdd: (world, need, then) => this.openQuickAdd(world, need, then),
      holdEdits: () => (!this.draftVisible && this.engine instanceof RealEngine) ? this.engine.holdEdits() : () => {},
      stereoStep: () => this.history.joinStep(),
      onSelectionChange: s => this.onSelectionChange(s),
      moduleHold: () => this.selectionBar.request(),
      blankMenu: world => this.blankMenu(world),
      rename: id => this.renameModule(id),
      onEditOsc: id => this.openOscEditor(id),
      onOscKind: (id, row, kind) => this.quickOscKind(id, row, kind),
      oscStatus: () => this.lastStatus?.osc,
      connectMapping: c => {
        if (c.kind !== 'modulation') return false;
        const type = this.doc.modules.get(c.from.module)?.module;
        if (!MAPPING_SOURCE_MODULES.includes(type ?? '')) return false;
        void this.addMapping(c.from, c.to).catch(err => {
          this.toasts.show(err instanceof Error ? err.message : 'Mapping refused.', 'error');
          this.canvas.shake(c.to.module);
        });
        return true;
      },
      disconnectMapping: c => this.removeMappingFromCanvas(c),
      isMapping: c => this.isMapping(c),
      reconnectMapping: (old, next) => {
        void this.reconnectMapping(old, next).catch(err => {
          this.toasts.show(err instanceof Error ? err.message : 'Mapping reconnect refused.', 'error');
          this.canvas.shake(next.to.module);
        });
      },
      engineConnect: c => {
        this.editEngine().connect(c);
        this.trackRollback(() => { this.doc.disconnect(c); this.canvas.shake(c.to.module); });
      },
      groove: {
        config: id => this.groovePatternEnabled() ? this.grooves.editorConfig(id) : this.doc.modules.get(id)?.config,
        clockPatched: id => this.doc.connections.some(c => c.to.module === id && c.to.port === 'clock'),
        setConfig: (id, cfg: GrooveConfig, track) => {
          if (this.documentBusy) return;
          if (track !== undefined && this.groovePatternEnabled()) this.grooves.noteTrackEdit(id, track);
          this.doc.setModuleConfig(id, cfg);
        },
        liveApply: id => this.groovePatternEnabled() && this.grooves.isDraft(id) && this.grooves.classify(id)?.kind === 'pattern',
        canApply: id => !this.draftVisible && !this.documentBusy && this.engine.canApplyGroove(id),
        isDraft: id => this.grooves.isDraft(id),
        appliedRaw: id => this.groovePatternEnabled() ? this.grooves.appliedEditorConfig(id) : this.grooves.appliedRaw(id),
        apply: id => this.applyGroove(id),
        revert: id => {
          if (this.documentBusy) return;
          if (this.groovePatternEnabled()) {
            const fields = this.grooves.revertFields(id);
            if (fields) this.doc.setIoFields(id, fields.config, fields.data);
          } else this.doc.setModuleConfig(id, this.grooves.appliedRaw(id));
        },
        command: (id, param) => this.grooveCommand(id, param),
        undo: () => this.undo(), redo: () => this.redo(),
        canUndo: () => !!this.history?.canUndo, canRedo: () => !!this.history?.canRedo,
        onChange: cb => this.grooves.onChange(cb),
        scale: id => this.doc.grooveScale(id),
        setScale: (id, root, scale) => this.doc.setGrooveScale(id, root, scale), // UI-only: no engine load
      },
      data: {
        get: (id, slot) => ioObject(this.doc.modules.get(id)?.data)[slot],
        set: (id, slot, value) => {
          if (this.documentBusy) return;
          const m = this.doc.modules.get(id);
          if (!m) return;
          this.doc.setModuleData(id, { ...ioObject(m.data), [slot]: structuredClone(value) });
          const send = this.editEngine().setData?.bind(this.editEngine());
          // The document edit stands; a refused live write is repaired by the next graph apply.
          void send?.(id, slot, value, { value: structuredClone(value) }).catch(e =>
            this.toasts.show(e instanceof Error ? e.message : 'The engine refused that edit.', 'error'));
        },
      },
      engineDisconnect: c => {
        this.editEngine().disconnect(c);
        this.trackRollback(() => { if (!this.doc.has(c)) this.doc.connect(c); });
      },
    });
    this.canvas.bindActivity();

    this.statusBar = new StatusBar({
      onPanic: () => { this.keyboard.releaseAll(); this.engine.panic(); this.toasts.show('All notes stopped.'); },
      onOpenSettings: () => this.openSettings(),
      onTransport: change => this.setTransport(change),
      onMidiToggle: (deviceId, on) => this.engine.setMidiEnabled(deviceId, on),
      onRestartEngine: () => void this.reloadEngine(),
    });

    this.keyboard = new ComputerKeyboard(this.engine);
    this.keyboard.setEnabled(this.prefs.computerKeyboardPlays);
    this.piano = new OnScreenKeyboard(this.keyboard);
    this.keyboard.onOctaveChange = o => { this.octaveEl.textContent = `OCT ${o}`; this.piano.refresh(); };
    this.devPanel = new DevPanel(this.engine, this.ticker);
    this.mappingEditor = new MappingEditor({
      doc: this.doc, registry: this.registry,
      commitModAmount: (c, a, commit) => this.commitModAmount(c, a, commit),
      flip: c => this.flipMapping(c),
      remove: c => this.removeModulation(c),
      setView: (c, view) => { if (!this.documentBusy) this.doc.setMappingView(c, view); },
      addSource: to => this.canvas.beginMapping({ to: { module: to.module, param: to.port } }),
      peek: c => this.canvas.peekCable(c),
    });
    this.canvas.setShowMappings(this.prefs.showMappingCables);
    this.mappingsPanel = new MappingsPanel({
      doc: this.doc, registry: this.registry,
      editRange: (c, end, n) => this.editMappingRange(c, end, n),
      removeMapping: async c => this.removeModulation(c),
      setAmount: (c, a) => this.commitModAmount(c, a, true),
      flip: c => this.flipMapping(c),
      setView: (c, view) => { if (!this.documentBusy) this.doc.setMappingView(c, view); },
      showCables: this.prefs.showMappingCables,
      addPage: () => this.addMacroPage(),
      selectModule: id => this.canvas.selectModule(id, false),
      setShowMappings: on => { this.setPref({ showMappingCables: on }); this.canvas.setShowMappings(on); this.markMappedTargets(); },
      fail: err => this.toasts.show(err instanceof Error ? err.message : 'Mapping edit refused.', 'error'),
    });
    this.mapMode = new MapMode({
      engine: () => this.editEngine(),
      targetState: t => targetState(this.doc.toJSON(), this.registry, t),
      label: t => this.learnLabel({ module: t.module, param: t.port }),
      oscPorts: () => (this.lastStatus?.osc?.routes ?? []).filter(r => r.state === 'listening' &&
        this.doc.modules.get(Number(r.module))?.module === 'osc.in').map(r => r.port),
      ccLearnAvailable: () => this.learn.available(),
      beginCcLearn: t => { this.learnEpoch = this.viewEpoch; this.learn.begin(t.module, t.port); },
      cancelCcLearn: () => this.learn.cancel(),
      oscAlreadyMoves: ev => oscAlreadyMoves(this.doc.view(), this.registry, ev),
      commitOsc: (t, ev) => void this.commitOscLearn(t, ev).catch(err =>
        this.toasts.show(err instanceof Error ? err.message : 'OSC learn refused.', 'error')),
      selectOwned: owner => { this.mappingsPanel.toggle(true); this.mappingsPanel.selectRow(connKey(owner.connection)); },
      changed: () => this.markMappedTargets(),
      connect: (from, to) => this.canvas.commitMapping(from, { module: to.module, param: to.port }, undefined, 'label'),
      pickParam: (e, id, pick) => this.canvas.pickParam(e, id, pick),
    }, this.action('MAP', () => this.mapMode.toggle(), 'map-mode-btn'));
    this.doc.on(() => queueMicrotask(() => this.markMappedTargets()));

    const main = el('div', 'main');
    main.append(this.buildTopBar(), this.canvas.root, this.selectionBar.root, this.piano.root, this.statusBar.root);

    this.fileInput = el('input') as HTMLInputElement;
    this.fileInput.type = 'file';
    this.fileInput.accept = '.json,application/json';
    this.fileInput.hidden = true;
    this.fileInput.dataset.testid = 'file-input';
    this.fileInput.addEventListener('change', () => void this.importFile());

    this.libraryScrim = el('button', 'library-scrim') as HTMLButtonElement;
    this.libraryScrim.type = 'button';
    this.libraryScrim.hidden = true;
    this.libraryScrim.dataset.testid = 'library-backdrop';
    this.libraryScrim.setAttribute('aria-label', 'Close module library');
    this.libraryScrim.addEventListener('click', () => this.setLibraryOpen(false));

    this.root.append(
      this.library.root, main, this.libraryScrim, this.toasts.root, this.quick.root,
      this.devPanel.root, this.mappingsPanel.root, this.mappingEditor.root, this.mapMode.root, this.learn.root, this.settings.root, this.oscEditor.root, this.shortcuts.root, this.patchBrowser.root, this.bundleExport.root, this.recovery.root, this.fileInput,
    );

    this.attachDropTarget();
    this.attachShortcuts();
    this.buildShortcutSheet();
  }

  private buildTopBar(): HTMLElement {
    const bar = el('header', 'topbar');
    bar.dataset.testid = 'topbar';

    const left = el('div', 'topbar-left');
    const menuBtn = this.menuBtn = this.action('☰', () =>
      this.setLibraryOpen(!this.root.classList.contains('library-open')), 'menu-toggle');
    menuBtn.classList.add('icon-only', 'menu-btn');
    menuBtn.setAttribute('aria-label', 'Show module library');
    menuBtn.setAttribute('aria-expanded', 'false');
    menuBtn.setAttribute('aria-controls', 'module-library');
    this.nameEl = el('span', 'patch-name', this.patchName);
    this.nameEl.dataset.testid = 'patch-name';
    this.nameEl.title = 'Click to rename the patch';
    this.nameEl.addEventListener('click', () => this.renamePatch());
    this.dirtyDot = el('span', 'dirty-dot');
    this.dirtyDot.dataset.testid = 'dirty-dot';
    this.dirtyDot.title = 'Unsaved changes';
    const path = el('div', 'patch-path');
    this.draftLabel = el('span', 'patch-prefix', 'DRAFT · NOT RUNNING');
    this.draftLabel.dataset.testid = 'draft-not-running';
    this.learnApplyingEl = el('span', 'patch-prefix', 'Applying MIDI Learn…');
    this.learnApplyingEl.dataset.testid = 'midi-learn-applying';
    this.learnApplyingEl.hidden = true;
    this.learnApplyingEl.style.display = 'none';
    path.append(el('span', 'patch-prefix', 'PATCH /'), this.nameEl, this.dirtyDot, this.draftLabel, this.learnApplyingEl);
    left.append(menuBtn, path);

    const right = el('div', 'topbar-right');

    const starters = el('select', 'input-select starter-select') as HTMLSelectElement;
    starters.dataset.testid = 'starter-select';
    starters.setAttribute('aria-label', 'Starter patches');
    const blank = document.createElement('option');
    blank.value = ''; blank.textContent = 'Starter patches…';
    starters.append(blank);
    this.starterSelect = starters;
    this.fillStarters();
    starters.addEventListener('change', () => {
      const s = this.selectableStarters.find(x => x.id === starters.value);
      if (s) { void this.loadBundledPatch(s.patch(), s.name); this.toasts.show(`${s.name} loaded.`); }
      starters.value = '';
    });

    this.octaveEl = el('span', 'octave-tag', 'OCT 4');
    this.octaveEl.dataset.testid = 'octave';
    this.octaveEl.title = 'Computer keyboard octave · Z and X shift it';

    const zoomGroup = el('div', 'zoom-group');
    zoomGroup.append(
      this.action('−', () => this.canvas.viewport.zoomBy(1 / 1.15), 'zoom-out'),
      (this.zoomLabel = (() => {
        const o = el('output', 'zoom-label', '100%');
        o.dataset.testid = 'zoom-label';
        return o;
      })()),
      this.action('+', () => this.canvas.viewport.zoomBy(1.15), 'zoom-in'),
      this.action('⌗', () => this.canvas.fit(), 'zoom-fit'),
    );
    this.canvas.viewport.on(v => { this.zoomLabel.textContent = `${Math.round(v.s * 100)}%`; });

    const tools = el('div', 'toolbar');
    const keys = this.action('KEYS', () => {
      keys.setAttribute('aria-expanded', String(this.piano.toggle()));
      this.canvas.updateVisibility();
    }, 'toggle-keyboard');
    keys.setAttribute('aria-expanded', 'false');
    keys.setAttribute('aria-controls', this.piano.root.id);
    keys.title = 'Show or hide the playable keyboard';
    this.undoBtn = this.action('↶', () => this.undo(), 'undo');
    this.redoBtn = this.action('↷', () => this.redo(), 'redo');
    this.undoBtn.title = 'Undo (Ctrl/Cmd + Z)';
    this.redoBtn.title = 'Redo (Ctrl/Cmd + Shift + Z)';
    const history = el('div', 'zoom-group history-group');
    history.append(this.undoBtn, this.redoBtn);
    this.openDraftButton = this.action('OPEN REFUSED DRAFT', () => void this.openRefusedDraft(), 'open-refused-draft');
    this.applyDraftButton = this.action('APPLY DRAFT', () => void this.applyRefusedDraft(), 'apply-refused-draft');
    this.backToPlayingButton = this.action('BACK TO PLAYING', () => this.backToPlaying(), 'back-to-playing');
    tools.append(
      this.openDraftButton, this.applyDraftButton, this.backToPlayingButton,
      keys,
      this.action('NEW', () => this.newPatch(), 'new-patch'),
      this.action('OPEN', () => void this.openPatchFile(), 'open-patch'),
      this.action('PATCHES', () => void this.openPatchBrowser(), 'open-patch-browser'),
      this.action('MAPPINGS', () => { this.mappingsPanel.toggle(); this.markMappedTargets(); }, 'mappings-btn'),
      this.mapMode.button,
      this.action('SAVE', () => void this.savePatchFile(), 'save-patch'),
      this.action('?', () => this.shortcuts.open('Keyboard shortcuts'), 'shortcuts-btn'),
    );

    // Keep zoom at the start of the scrollable mobile toolbar, after patches.
    right.append(starters, this.octaveEl, zoomGroup, history, tools);
    bar.append(left, right);
    this.refreshDraftControls();
    return bar;
  }

  private setLibraryOpen(open: boolean): void {
    this.root.classList.toggle('library-open', open);
    this.libraryScrim.hidden = !open;
    this.menuBtn.setAttribute('aria-expanded', String(open));
    this.menuBtn.setAttribute('aria-label', open ? 'Hide module library' : 'Show module library');
  }

  /** The web demo only lists starters its engine can play; desktop lists them all. */
  private fillStarters(): void {
    const select = this.starterSelect;
    if (!select) return;
    while (select.options.length > 1) select.remove(1);
    const list = window.wirescape?.web ? playableStarters(this.selectableStarters, this.registry) : this.selectableStarters;
    for (const s of list) {
      const o = document.createElement('option');
      o.value = s.id; o.textContent = s.name; o.title = s.note;
      select.append(o);
    }
  }

  /** Restart the engine only; document, history and selection are never touched. */
  private reloadErrorPanel: HTMLElement | null = null;
  private async reloadEngine(): Promise<void> {
    this.reloadErrorPanel?.remove();
    this.reloadErrorPanel = null;
    this.statusBar.setRestartBusy(true);
    try {
      await this.engine.restartEngine();
      this.toasts.show('Engine restarted.');
    } catch (err) {
      const panel = el('div', 'reload-engine-error',
        `${err instanceof Error ? err.message : 'Engine did not come back.'} `);
      panel.dataset.testid = 'reload-engine-error';
      panel.setAttribute('role', 'alert');
      Object.assign(panel.style, { position: 'fixed', inset: 'auto 1rem 1rem auto', zIndex: '10000',
        padding: '1rem', background: '#211d1a', color: '#fff', border: '1px solid #e58b58' });
      const retry = el('button', 'action', 'Retry') as HTMLButtonElement;
      retry.type = 'button';
      retry.dataset.testid = 'reload-engine-retry';
      retry.addEventListener('click', () => void this.reloadEngine());
      const dismiss = el('button', 'action', 'Dismiss') as HTMLButtonElement;
      dismiss.type = 'button';
      dismiss.dataset.testid = 'reload-engine-dismiss';
      dismiss.addEventListener('click', () => {
        panel.remove();
        if (this.reloadErrorPanel === panel) this.reloadErrorPanel = null;
      });
      panel.append(retry, dismiss);
      document.body.append(panel);
      this.reloadErrorPanel = panel;
    } finally {
      this.statusBar.setRestartBusy(false);
    }
  }

  private action(label: string, fn: () => void, testid: string): HTMLButtonElement {
    const b = el('button', 'action', label) as HTMLButtonElement;
    b.type = 'button';
    b.dataset.testid = testid;
    b.addEventListener('click', fn);
    return b;
  }

  // ---- startup ----------------------------------------------------------

  private async startup(): Promise<void> {
    try {
      this.publishedStarters = (await sharedPatches()).map(e => ({
        id: e.id, name: e.name, note: 'Shared patch · read only',
        patch: () => structuredClone(e.patch),
      }));
    } catch { /* Offline/missing library must not block saved patches or the default voice. */ }
    this.fillStarters();
    this.history = new History(this.doc, p => this.restoreSnapshot(p));
    this.history.onChange(() => { this.refreshHistory(); this.grooves.changed(); });
    this.ticker.throttleHz = this.prefs.profile === 'pi' ? 30 : 0;
    this.ticker.start();
    this.engine.onTelemetry(t => { if (!this.draftVisible) this.ticker.push(t); });
    this.engine.onStatus(s => {
      const opened = this.lastStatus?.audio.outputChannels;
      this.announceStatus(this.lastStatus, s); this.lastStatus = s;
      this.statusBar.update(s); this.canvas.updateOscStatus(s.osc);
      if (opened !== s.audio.outputChannels) this.canvas.refreshRoutes();
    });
    this.engine.onRefusal?.(r => this.toasts.show(r.detail.message, 'error'));
    this.engine.onUnapplied?.(items => {
      // A101 owns whole-graph compensation for mapping transactions.
      if (this.mappingGraphEngine === this.engine) return;
      // Live graph committed, but these parameter events were not queued.
      // Restore the actual old values to the editable document and panel.
      for (const { moduleId, paramId, previous } of items) {
        const module = this.doc.modules.get(moduleId);
        if (!module) continue;
        if (previous === undefined) {
          if (module.parameters) delete module.parameters[paramId];
          this.doc.markDirty();
        } else this.doc.setParam(moduleId, paramId, previous);
        this.canvas.cardFor(moduleId)?.panel?.refreshParam(paramId);
      }
      this.refreshDirty();
      this.toasts.show('Some parameter values were not applied; previous values were kept.', 'error');
    });
    if (this.engine instanceof RealEngine) {
      this.engine.onDeferredConfig(event => this.reconcileDeferredConfig(event));
      this.engine.onConnection(state => {
        this.statusBar.setEngineState(state);
        if (state === 'restarting') { this.ticker.resetTelemetry(); this.lastStatus = null; }
      });
      this.engine.onGraphError(e => this.toasts.show(e.message, 'error'));
      this.engine.onCatalogue(() => { this.library.refresh(); this.canvas.rebuild(); this.fillStarters(); });
      window.wirescape?.onMessage(m => {
        // RS: the desktop supervisor owns engine-crash recovery; app-startup recovery is unchanged.
        if (m.type === 'app.engineExited' && m.expected !== true &&
            !(window as Window & { wirescapeRestartPolicy?: unknown }).wirescapeRestartPolicy)
          this.offerRecovery('engine');
        if (m.type === 'app.menuOpenPatch') void this.openPatchFile();
        if (m.type === 'app.menuSavePatch') void this.savePatchFile(m.saveAs === true);
      });
    } else this.statusBar.setEngineState('simulated');
    this.startFrameWatchdog();
    this.engine.start();
    this.keyboard.attach();

    let unclean = false;
    try {
      unclean = localStorage.getItem(ACTIVE_SESSION_KEY) === '1';
      localStorage.setItem(ACTIVE_SESSION_KEY, '1');
    } catch { /* storage unavailable: keep ordinary startup usable */ }
    const saved = unclean ? this.readAutosave() : null;
    this.recoveryPending = !!saved;
    const restored = !saved && await this.restoreAutosave();
    if (!restored) await this.loadPatch(DEFAULT_STARTER.patch(), DEFAULT_STARTER.name);
    if (saved) this.offerRecovery('app', saved);

    requestAnimationFrame(() => { this.canvas.fit(); this.canvas.invalidateAnchors(); });
    window.addEventListener('resize', () => {
      this.canvas.updateVisibility();
      if (window.innerWidth > 1060) this.setLibraryOpen(false);
    });
    setInterval(() => this.autosave(), 4000);
    window.addEventListener('pagehide', () => {
      if (this.recoveryPending) return; // Keep the original snapshot across an unanswered offer.
      this.autosave(true);
      try { localStorage.removeItem(ACTIVE_SESSION_KEY); } catch { /* storage unavailable */ }
    });
    this.doc.on(() => this.refreshDirty());
  }

  private readAutosave(): { name: string; patch: PatchV2 } | null {
    try {
      const raw = localStorage.getItem(AUTOSAVE_KEY);
      if (!raw) return null;
      const saved = JSON.parse(raw) as { name?: string; patch: PatchV2 };
      if (!saved?.patch || !Array.isArray(saved.patch.modules) || !Array.isArray(saved.patch.connections)) return null;
      if (saved.patch.format !== 'wirescape.native.patch' || saved.patch.version !== 2) return null;
      const check = PatchDoc.from(saved.patch);
      if (check.modules.size !== saved.patch.modules.length || check.connections.length !== saved.patch.connections.length) return null;
      return { patch: saved.patch, name: typeof saved.name === 'string' ? saved.name : 'Untitled' };
    } catch { return null; }
  }

  private async restoreAutosave(): Promise<boolean> {
    const saved = this.readAutosave();
    if (!saved) return false;
    await this.loadPatch(saved.patch, saved.name);
    this.toasts.show('Restored your last patch.');
    return true;
  }

  private offerRecovery(reason: 'app' | 'engine', saved = this.readAutosave()): void {
    if (!saved || this.recovery.isOpen) return;
    this.recoveryPending = true;
    this.keyboard.releaseAll();
    const b = this.recovery.body;
    b.replaceChildren(el('p', '', `${reason === 'app' ? 'The previous session ended unexpectedly.' : 'The engine disconnected.'} Restore the last autosave of “${saved.name}”? Your saved patch file will not be changed.`));
    const restore = el('button', 'btn', 'Restore autosave') as HTMLButtonElement;
    const decline = el('button', 'btn', 'Keep current patch') as HTMLButtonElement;
    restore.dataset.testid = 'recovery-restore';
    decline.dataset.testid = 'recovery-decline';
    let restoring = false;
    restore.addEventListener('click', () => {
      restoring = true;
      this.recovery.close();
      void this.loadPatch(saved.patch, saved.name);
    });
    decline.addEventListener('click', () => this.recovery.close());
    b.append(restore, decline);
    this.recovery.open('Recover patch', () => {
      this.recoveryPending = false;
      if (!restoring) this.autosave(true);
    });
  }

  private autosave(force = false): void {
    if (this.recoveryPending) return;
    // A newly selected clean patch still replaces the previous recovery snapshot.
    if (!force && !this.doc.dirty) return;
    try {
      localStorage.setItem(AUTOSAVE_KEY, JSON.stringify({ name: this.patchName, patch: this.doc.toJSON() }));
    } catch { /* storage full or unavailable */ }
  }

  // ---- patch lifecycle --------------------------------------------------

  /** Patch edits are simulated while the real sidecar keeps the previous graph running. */
  private editEngine(): EngineClient {
    return this.draftVisible ? this.draftEngine : this.engine;
  }

  private refreshDraftControls(): void {
    const show = (button: HTMLButtonElement, visible: boolean) => {
      button.hidden = !visible;
      button.style.display = visible ? '' : 'none';
    };
    show(this.openDraftButton, !!this.refusedDraft && !this.draftVisible);
    show(this.applyDraftButton, this.draftVisible);
    show(this.backToPlayingButton, this.draftVisible);
    this.draftLabel.hidden = !this.draftVisible;
    this.draftLabel.style.display = this.draftVisible ? '' : 'none';
    this.refreshDirty();
  }

  /** Reframe the newly displayed document without changing its saved viewport. */
  private restoreDraftView(): void {
    const ui = this.doc.ui;
    const view = ui.view;
    const restore = () => {
      if (this.doc.ui !== ui) return;
      const before = this.doc.ui.view;
      if (view?.zoom) this.canvas.viewport.setView(view.x, view.y, view.zoom);
      else this.canvas.fit();
      if (before === undefined) delete this.doc.ui.view;
      else this.doc.ui.view = before;
    };
    if (view?.zoom) restore();
    else requestAnimationFrame(restore);
  }

  private beginDocumentOperation(): void {
    this.documentBusy = true;
    this.root.inert = true;
    this.quick.close(true);
    ++this.readEpoch; // invalidate reads/dialogs started for an earlier document operation
    this.keyboard.releaseAll();
  }
  private endDocumentOperation(): void { this.documentBusy = false; this.root.inert = false; }
  private async settlePlayingEdits(): Promise<void> {
    if (this.engine instanceof RealEngine) await this.engine.whenEditsSettled();
  }

  /** Q16: do not author the next whole-graph edit while incremental ACKs
   * are outstanding. Other graph editors also wait for an active graph chain;
   * undo/redo snapshots alone may overlap and share its rollback anchor. */
  private async waitBeforeGraphAuthoring(): Promise<boolean> {
    const engine = this.editEngine();
    if (!(engine instanceof RealEngine) || (!engine.hasUnconfirmedEdits() && !this.graphChain))
      return true;
    const epoch = this.viewEpoch;
    // Suspend the 350 ms history timer before an outstanding edit can ACK.
    // On refusal its inverse runs first, before history is made authoritative.
    const releaseHistory = this.history.holdPending();
    this.beginDocumentOperation();
    try {
      if (this.graphChain) await engine.whenEditsSettled();
      else await engine.whenIncrementalEditsSettled();
      return epoch === this.viewEpoch;
    } finally {
      releaseHistory();
      this.endDocumentOperation();
    }
  }

  /** Terminal pushes reconcile just the correlated config, never another
   * module or a newer authored value. Keep the chain's rollback anchor valid
   * even when a terminal arrives while a second snapshot is in flight. */
  private reconcileDeferredConfig(event: DeferredCompletion): void {
    if (event.overlay && event.module === 'sequencing.groove') {
      const result = this.grooves.finishConstruction(event.moduleId, event.desired, event.outcome);
      if (result) event = { ...event, desired: result.desired.config, actual: result.actual.config };
    }
    if (!event.overlay || event.outcome === 'applied') return;
    const normalize = (patch: PatchV2): PatchV2 | undefined => {
      const next = structuredClone(patch);
      const node = next.modules.find(m => m.id === event.moduleId && m.module === event.module);
      if (!node || !sameConfig(node.config, event.desired)) return;
      if (event.actual === undefined) delete node.config;
      else node.config = structuredClone(event.actual);
      return next;
    };
    const updateSaved = (saved?: PlayingDocument | null) => {
      if (!saved) return;
      const normalized = normalize(saved.patch);
      if (!normalized) return;
      // A checkpoint's reconcile also changes live History. Delay that
      // until this saved document is visible again.
      (saved.configReconciliations ??= []).push({ before: saved.patch, after: normalized });
      saved.patch = normalized;
      saved.dirty = true;
    };
    if (this.openingPatch) {
      updateSaved(this.openingPatch.previous);
      return;
    }
    const chain = this.graphChain;
    if (chain && chain.epoch === this.viewEpoch && !this.draftVisible) {
      const previous = chain.anchor.patch, normalized = normalize(previous);
      if (normalized) {
        for (const checkpoint of chain.checkpoints) checkpoint.reconcile(previous, normalized);
        chain.anchor.patch = normalized;
      }
      // A later snapshot may explicitly commit the formerly pending value.
      // Reconcile its visible config only after that exact ACK/refusal.
      chain.deferredEvents.push(event);
      return;
    }
    if (this.draftVisible) {
      updateSaved(this.playingSnapshot);
      return;
    }
    const before = this.doc.toJSON(), after = normalize(before);
    if (!after) return;
    const history = this.history.checkpoint();
    const next = after.modules.find(m => m.id === event.moduleId)!;
    this.doc.setModuleConfig(event.moduleId, next.config);
    history.reconcile(before, after);
    this.history.flush();
    this.refreshDirty();
    if (event.outcome === 'failed')
      this.toasts.show('Queued configuration could not be applied; the running value was restored.', 'error');
  }

  private applyAuthoredGraph(
    before: { patch: PatchV2; dirty: boolean; restoreHistory: HistoryCheckpoint },
    submitted: PatchV2,
    strictLive = false,
  ): Promise<void> {
    const engine = this.editEngine(), epoch = this.viewEpoch;
    let chain = this.graphChain;
    if (!chain || chain.epoch !== epoch) {
      chain = { epoch, pending: 0, refused: false, anchor: before,
        checkpoints: new Set<HistoryCheckpoint>(), deferredEvents: [] };
      this.graphChain = chain;
    }
    const activeChain = chain;
    // Save the authored history *now*, before a second snapshot can advance it.
    const after = { patch: structuredClone(submitted), dirty: this.doc.dirty,
      restoreHistory: this.history.checkpoint() };
    // B and C may capture A's optimistic values before A's partial ACK.
    // Both before/after saved cursors must be normalized when A confirms.
    activeChain.checkpoints.add(before.restoreHistory);
    activeChain.checkpoints.add(after.restoreHistory);
    activeChain.pending++;
    const request = strictLive && engine instanceof RealEngine ? engine.applyGraphLive(submitted) : engine.applyGraph(submitted);
    return request.then(() => {
      if (this.graphChain !== activeChain || activeChain.refused || epoch !== this.viewEpoch) return;
      // RealEngine's correlated ACK has already updated 'confirmed', including
      // native 'unapplied'; never derive a rollback target from optimistic B.
      const confirmed = engine instanceof RealEngine ? (engine.confirmedAuthoredDocument() ?? after.patch) : after.patch;
      // A later request's saved rollback cursor may predate this ACK.
      // Reconcile every same-chain cursor, as well as live History, using
      // History's exact non-UI graph match. A distinct B value is untouched.
      for (const checkpoint of activeChain.checkpoints)
        checkpoint.reconcile(after.patch, confirmed);
      activeChain.anchor = { ...after, patch: confirmed };
    }).catch(err => {
      // A refusal of A also rejects queued B. Only the first rejection restores
      // the latest engine-confirmed anchor; B must never roll back to optimistic A.
      if (this.graphChain === activeChain && !activeChain.refused && epoch === this.viewEpoch) {
        activeChain.refused = true;
        const anchor = activeChain.anchor, view = this.doc.ui.view;
        const restored = structuredClone(anchor.patch);
        if (view !== undefined) (restored.ui ??= {}).view = view;
        else if (restored.ui) delete restored.ui.view;
        this.doc.replace(restored);
        if (!anchor.dirty) this.doc.markClean();
        else this.doc.markDirty();
        anchor.restoreHistory();
        this.canvas.invalidateAnchors();
        this.refreshDirty();
      }
      throw err;
    }).finally(() => {
      activeChain.pending--;
      if (this.graphChain === activeChain && activeChain.pending === 0) {
        this.graphChain = null;
        if (epoch !== this.viewEpoch || !(engine instanceof RealEngine)) return;
        const confirmed = engine.confirmedAuthoredDocument();
        for (const event of activeChain.deferredEvents) {
          const actual = confirmed?.modules.find(m => m.id === event.moduleId && m.module === event.module);
          if (actual && !sameConfig(actual.config, event.desired))
            this.reconcileDeferredConfig({ ...event, actual: actual.config });
        }
      }
    });
  }

  /** The playing patch is untouched: only the editor and its fake edit target change. */
  private async openRefusedDraft(): Promise<void> {
    if (!this.refusedDraft || this.draftVisible || this.documentBusy) return;
    this.beginDocumentOperation();
    try {
      await this.settlePlayingEdits();
      this.playingSnapshot = { patch: this.doc.toJSON(), name: this.patchName,
        dirty: this.doc.dirty, bundled: this.bundledPatch, restoreHistory: this.history.checkpoint() };
      const draft = this.refusedDraft;
      this.draftVisible = true;
      ++this.viewEpoch;
      this.doc.replace(draft.patch);
      this.patchName = draft.name;
      this.nameEl.textContent = draft.name;
      this.bundledPatch = true; // Electron has one target; every view switch requires Save As.
      this.maxModuleId = Math.max(0, ...(draft.patch.modules ?? []).map(m => m.id));
      void this.draftEngine.loadGraph(this.doc.toJSON());
      this.doc.markDirty(); // A draft must never appear clean, even after Save.
      this.history.reset();
      this.ticker.resetTelemetry();
      this.canvas.select({ kind: 'none' });
      this.restoreDraftView();
      this.canvas.invalidateAnchors();
      this.refreshDraftControls();
    } finally { this.endDocumentOperation(); }
  }

  private backToPlaying(): void {
    if (!this.draftVisible || !this.playingSnapshot || this.documentBusy) return;
    this.refusedDraft = { patch: this.doc.toJSON(), name: this.patchName, bundled: this.bundledPatch };
    const playing = this.playingSnapshot;
    this.draftVisible = false;
    this.playingSnapshot = null;
    ++this.viewEpoch; ++this.readEpoch;
    this.doc.replace(playing.patch);
    this.patchName = playing.name;
    this.nameEl.textContent = playing.name;
    this.bundledPatch = true; // Never inherit the draft's native Save target.
    this.maxModuleId = Math.max(0, ...(playing.patch.modules ?? []).map(m => m.id));
    this.doc.markClean();
    if (playing.dirty) this.doc.markDirty();
    this.history.reset();
    this.restorePlayingHistory(playing);
    this.ticker.resetTelemetry();
    this.canvas.select({ kind: 'none' });
    this.restoreDraftView();
    this.canvas.invalidateAnchors();
    this.refreshDraftControls();
  }

  private restorePlayingHistory(saved: PlayingDocument): void {
    saved.restoreHistory?.();
    const checkpoint = this.history.checkpoint();
    for (const pair of saved.configReconciliations ?? [])
      checkpoint.reconcile(pair.before, pair.after);
  }

  private async applyRefusedDraft(): Promise<void> {
    if (!this.draftVisible || this.documentBusy) return;
    this.beginDocumentOperation();
    this.applyDraftButton.disabled = true;
    const epoch = this.viewEpoch, candidate = this.doc.toJSON(), name = this.patchName;
    const bytes = JSON.stringify(candidate);
    const restoreGrooves = this.grooves.checkpoint();
    try {
      this.grooves.forget();
      await this.engine.loadGraph(candidate);
      // Only this immutable submitted document may become labelled running.
      if (this.viewEpoch !== epoch || JSON.stringify(this.doc.toJSON()) !== bytes) {
        this.playingSnapshot = { patch: candidate, name, bundled: true, dirty: true };
        this.toasts.show('Submitted version is running; newer draft edits are not running.');
        return;
      }
      this.draftVisible = false;
      this.refusedDraft = null;
      this.playingSnapshot = null;
      this.doc.markDirty();
      this.history.reset();
      this.ticker.resetTelemetry();
      this.autosave(true);
      this.refreshDraftControls();
      this.toasts.show(`${name} is now running.`);
    } catch (e) {
      // Rejected candidate never became the playing Groove, even when IDs overlap.
      restoreGrooves();
      this.toasts.show(e instanceof Error ? e.message : 'Draft could not run; still playing the previous patch.', 'error');
    } finally {
      this.endDocumentOperation();
      this.applyDraftButton.disabled = false;
    }
  }

  /** The patch with the user's presets for the module types it uses, under `ui.modulePresets` (Studio-only; the engine and desktop host keep it as an unknown `ui` field). */
  withPresets(patch: PatchV2): PatchV2 {
    const own = userPresetsForModules(patch.modules.map(m => m.module));
    const ui: PatchUi = { ...(patch.ui ?? {}) };
    if (Object.keys(own).length) ui.modulePresets = own;
    else if (ui.modulePresets === undefined) return patch;
    else delete ui.modulePresets;
    return { ...patch, ui };
  }

  /** Merges presets a patch carries into the user's own; renames on a clash and says what happened. */
  private mergePatchPresets(patch: PatchV2): void {
    const carried = patch.ui?.modulePresets;
    if (!carried || typeof carried !== 'object' || Array.isArray(carried)) return;
    try {
      const r = mergeUserPresets(carried as Record<string, unknown>, id => this.registry.get(id));
      if (r.added) this.toasts.show(`${describeMerge(r)} (from the patch)`);
    } catch (e) { this.toasts.show(e instanceof Error ? e.message : 'Could not add the patch\u2019s presets.', 'error'); }
  }

  async loadPatch(patch: PatchV2, name = 'Untitled', forceSaveAs = true, restoring = false): Promise<void> {
    if (this.documentBusy && !restoring) return;
    if (!restoring) this.mergePatchPresets(patch);
    if (this.draftVisible) this.backToPlaying();
    const coordinated = this.engine instanceof RealEngine;
    if (!restoring && coordinated) this.beginDocumentOperation();
    let opening: { previous?: PlayingDocument } | undefined;
    try {
      if (coordinated) await this.settlePlayingEdits();
      ++this.viewEpoch;
      // What is showing (and, if it ran, still sounding) before this load.
      const previous: PlayingDocument | undefined = restoring ? undefined : { patch: this.doc.toJSON(), name: this.patchName,
        dirty: this.doc.dirty, bundled: this.bundledPatch, restoreHistory: this.history?.checkpoint() };
      if (coordinated) {
        opening = { previous };
        this.openingPatch = opening;
      }
      this.ticker.resetTelemetry();
      this.doc.replace(patch);
      this.patchName = name;
      this.nameEl.textContent = name;
      this.maxModuleId = Math.max(0, ...(patch.modules ?? []).map(m => m.id));
      this.grooves.forget();
      const running = this.engine.loadGraph(this.doc.toJSON());
      const v = patch.ui?.view;
      // Restoring/fitting the viewport is presentation, not a source-document edit.
      const loadedUi = this.doc.ui;
      const restoreView = () => {
        if (this.doc.ui !== loadedUi) return;
        const view = this.doc.ui.view;
        if (v && v.zoom) this.canvas.viewport.setView(v.x, v.y, v.zoom);
        else this.canvas.fit();
        if (view === undefined) delete this.doc.ui.view;
        else this.doc.ui.view = view;
      };
      if (v && v.zoom) restoreView();
      else requestAnimationFrame(restoreView);
      requestAnimationFrame(() => this.canvas.invalidateAnchors());
      this.doc.markClean();
      this.refreshDirty();
      this.history?.reset();
      this.autosave(true);
      this.pasteCount = 0;
      this.bundledPatch = forceSaveAs || restoring;
      try {
        await running;
        if (!restoring) {
          this.refusedDraft = null;
          this.playingSnapshot = null;
          this.refreshDraftControls();
        }
      } catch (e) {
        // The engine refused to switch (audio swap, busy) and kept the previous graph.
        // Never leave this patch on screen while the previous one sounds and takes MIDI.
        if (previous && e instanceof EngineRefusal && e.detail.engine &&
            (e.detail.code === 'unavailable' || e.detail.code === 'busy')) {
          this.refusedDraft = { patch: this.doc.toJSON(), name, bundled: forceSaveAs };
          this.toasts.show(`${name} could not start: ${e.message}. Still playing ${previous.name}. Open the refused draft to edit it.`, 'error');
          if (this.openingPatch === opening) this.openingPatch = null;
          await this.loadPatch(previous.patch, previous.name, previous.bundled, true);
          this.restorePlayingHistory(previous);
          if (previous.dirty) { this.doc.markDirty(); this.refreshDirty(); }
          this.refreshDraftControls();
          return;
        }
        this.toasts.show(e instanceof Error ? e.message : 'Patch could not run; the editable document was kept.', 'error');
      }
    } finally {
      if (this.openingPatch === opening) this.openingPatch = null;
      if (!restoring && coordinated) this.endDocumentOperation();
    }
  }

  // ---- system (phase 5) ---------------------------------------------------

  /** Toasts for things that change under the user: devices coming and going, audio dropping. */
  private announceStatus(prev: SystemStatus | null, s: SystemStatus): void {
    if (!prev) return;
    const before = new Map(prev.midi.devices.map(d => [d.id, d]));
    const after = new Map(s.midi.devices.map(d => [d.id, d]));
    for (const [id, d] of after) if (!before.has(id)) this.toasts.show(`MIDI: ${d.name} connected.`);
    for (const [id, d] of before) if (!after.has(id)) this.toasts.show(`MIDI: ${d.name} disconnected.`);
    const a = prev.audio.state, b = s.audio.state;
    if (a !== b) {
      if (b === 'device-lost') this.toasts.show(`Audio device lost: ${s.audio.deviceName ?? 'output'}. Reconnecting when it returns.`, 'error');
      else if (b === 'no-device') this.toasts.show('No audio device. Pick one in Settings.', 'error');
      else if (b === 'running' && (a === 'reconnecting' || a === 'device-lost' || a === 'no-device')) this.toasts.show('Audio is back.');
    }
  }

  /**
   * The Pi profile switches itself on (once a session) when frames stay below
   * 40 fps for 5 seconds in a row, unless the user turned that off.
   */
  private startFrameWatchdog(): void {
    let slowFor = 0;
    let fired = false;
    setInterval(() => {
      if (fired || !this.prefs.autoProfile || this.prefs.profile === 'pi' || document.hidden) { slowFor = 0; return; }
      const fps = this.devPanel.simulateSlow ? 20 : this.ticker.fps;
      slowFor = fps > 0 && fps < 40 ? slowFor + 1 : 0;
      if (slowFor >= 5) {
        fired = true;
        this.setPref({ profile: 'pi' });
        this.toasts.show('Frames were slow, so the Pi profile is on. You can change this in Settings.');
      }
    }, 1000);
  }

  private checkForUpdates(btn: HTMLButtonElement, out: HTMLElement): void {
    btn.disabled = true;
    out.textContent = 'Checking…';
    // Stub: the real app asks its update channel. Nothing leaves the machine here.
    setTimeout(() => {
      btn.disabled = false;
      out.textContent = `Up to date · ${__APP_VERSION__} · checked ${new Date().toLocaleTimeString([], { hour: '2-digit', minute: '2-digit' })}`;
    }, 600);
  }

  // ---- undo / redo --------------------------------------------------------

  undo(): void {
    if (this.documentBusy) return;
    const engine = this.editEngine();
    if (engine instanceof RealEngine && engine.hasUnconfirmedEdits()) {
      // Delay even history's pointer movement until an outstanding setParam
      // either confirms or runs its inverse. No edits are authored while held.
      void this.waitBeforeGraphAuthoring().then(ok => { if (ok) this.undo(); });
      return;
    }
    this.snapshotRollback = this.history.checkpoint();
    if (!this.history.undo()) {
      this.snapshotRollback = undefined;
      this.toasts.show('Nothing to undo.');
    }
  }

  redo(): void {
    if (this.documentBusy) return;
    const engine = this.editEngine();
    if (engine instanceof RealEngine && engine.hasUnconfirmedEdits()) {
      void this.waitBeforeGraphAuthoring().then(ok => { if (ok) this.redo(); });
      return;
    }
    this.snapshotRollback = this.history.checkpoint();
    if (!this.history.redo()) {
      this.snapshotRollback = undefined;
      this.toasts.show('Nothing to redo.');
    }
  }

  /** Put a history snapshot back, keeping the view where it is. */
  private restoreSnapshot(p: PatchV2): void {
    if (this.documentBusy) return;
    const engine = this.editEngine();
    if (engine instanceof RealEngine && engine.hasUnconfirmedEdits()) {
      void this.waitBeforeGraphAuthoring().then(ok => { if (ok) this.restoreSnapshot(p); });
      return;
    }
    const before = { patch: this.doc.toJSON(), dirty: this.doc.dirty,
      restoreHistory: this.snapshotRollback ?? this.history.checkpoint() };
    this.snapshotRollback = undefined;
    const view = this.doc.ui.view;
    this.canvas.select({ kind: 'none' });
    this.ticker.resetTelemetry();
    this.doc.replace({ ...p, ui: { ...(p.ui ?? {}), view } });
    void this.applyAuthoredGraph(before, this.doc.toJSON()).catch(e => {
      this.toasts.show(e instanceof Error ? e.message : 'The snapshot could not run.', 'error');
    });
    requestAnimationFrame(() => this.canvas.invalidateAnchors());
    this.refreshDirty();
  }

  private refreshHistory(): void {
    this.undoBtn.disabled = !this.history.canUndo;
    this.redoBtn.disabled = !this.history.canRedo;
  }

  // ---- copy / paste --------------------------------------------------------

  private copySelection(): boolean {
    if (this.documentBusy) return false;
    const s = this.canvas.currentSelection;
    if (s.kind !== 'modules' || !s.ids.length) return false;
    const ids = new Set(s.ids);
    const modules: ClipModule[] = s.ids.map(id => {
      const m = this.doc.modules.get(id)!;
      const { id: _id, module, parameters, ...extra } = m as typeof m & Record<string, unknown>;
      return { id, module, parameters: { ...(parameters ?? {}) }, pos: this.doc.position(id), label: this.doc.label(id), extra };
    });
    const connections = this.doc.connections
      .filter(c => ids.has(c.from.module) && ids.has(c.to.module))
      .map(c => JSON.parse(JSON.stringify(c)) as Connection);
    const colors: Record<string, string> = {};
    for (const c of connections) { const col = this.doc.cableColor(connKey(c)); if (col) colors[connKey(c)] = col; }
    const views: Record<string, MappingView> = {};
    for (const c of connections) if (c.kind === 'modulation') views[connKey(c)] = this.doc.mappingView(c);
    this.clip = { modules, connections, colors, views };
    this.pasteCount = 0;
    try { localStorage.setItem(CLIPBOARD_KEY, JSON.stringify(this.clip)); } catch { /* storage unavailable */ }
    return true;
  }

  private copy(): void {
    if (this.documentBusy) return;
    const s = this.canvas.currentSelection;
    if (!this.copySelection()) { this.toasts.show('Select modules to copy.'); return; }
    const n = s.kind === 'modules' ? s.ids.length : 0;
    this.toasts.show(`Copied ${n} module${n > 1 ? 's' : ''}.`);
  }

  private cut(): void {
    if (this.documentBusy) return;
    if (!this.copySelection()) { this.toasts.show('Select modules to cut.'); return; }
    this.deleteSelection();
  }

  private duplicate(): void {
    if (this.documentBusy) return;
    if (!this.copySelection()) { this.toasts.show('Select modules to duplicate.'); return; }
    this.paste();
  }

  /**
   * Paste the clipboard: new instance ids, cables between pasted modules
   * kept (with their colours), and a cascade offset so repeated pastes don't
   * stack. If the originals are off screen, the group lands in the middle
   * of the view. `at` (a held finger) puts the group's corner there instead.
   */
  paste(at?: { x: number; y: number }): void {
    if (this.documentBusy) return;
    let clip = this.clip;
    if (!clip) {
      try { clip = JSON.parse(localStorage.getItem(CLIPBOARD_KEY) ?? 'null') as Clip | null; } catch { clip = null; }
    }
    if (!clip?.modules.length) { this.toasts.show('Nothing to paste.'); return; }
    this.pasteCount++;
    const xs = clip.modules.map(m => m.pos[0]), ys = clip.modules.map(m => m.pos[1]);
    const minX = Math.min(...xs), minY = Math.min(...ys), maxX = Math.max(...xs), maxY = Math.max(...ys);
    const r = this.canvas.viewport.rect();
    const tl = this.canvas.viewport.toWorld(r.left, r.top), br = this.canvas.viewport.toWorld(r.right, r.bottom);
    const visible = minX < br.x && maxX > tl.x && minY < br.y && maxY > tl.y;
    let dx = 40 * this.pasteCount, dy = 40 * this.pasteCount;
    if (at) { dx = at.x - minX; dy = at.y - minY; }
    else if (!visible) {
      const cx = (tl.x + br.x) / 2, cy = (tl.y + br.y) / 2;
      dx = cx - (minX + maxX) / 2 - 150 + 24 * (this.pasteCount - 1);
      dy = cy - (minY + maxY) / 2 - 100 + 24 * (this.pasteCount - 1);
    }
    const copied: PatchV2 = { format: 'wirescape.native.patch', version: 2,
      modules: clip.modules.map(m => ({ ...m.extra, id: m.id, module: m.module, parameters: m.parameters })),
      connections: clip.connections };
    if (copied.connections.some(c => c.kind === 'modulation' && mappingSource(copied, c.from))) {
      void this.pasteMappedGraph(clip, dx, dy).catch(err =>
        this.toasts.show(err instanceof Error ? err.message : 'Mapping paste refused.', 'error'));
      return;
    }
    const map = new Map<number, number>();
    const skipped: string[] = [];
    for (const m of clip.modules) {
      const id = this.allocateId();
      const params = m.parameters ?? {};
      try { this.editEngine().addModule(id, m.module, params); }
      catch { skipped.push(m.module); continue; }
      this.doc.addModule(m.module, params, m.pos[0] + dx, m.pos[1] + dy, id);
      this.trackRollback(() => this.doc.removeModule(id));
      const added = this.doc.modules.get(id);
      if (added) Object.assign(added, m.extra);
      if (m.label) this.doc.setLabel(id, m.label);
      map.set(m.id, id);
    }
    for (const c of clip.connections) {
      const from = map.get(c.from.module), to = map.get(c.to.module);
      if (from === undefined || to === undefined) continue;
      const nc: Connection = { ...c, from: { ...c.from, module: from }, to: { ...c.to, module: to } };
      if (this.doc.has(nc)) continue;
      this.doc.connect(nc);
      try { this.editEngine().connect(nc); this.trackRollback(() => this.doc.disconnect(nc)); }
      catch { this.doc.disconnect(nc); continue; }
      if (clip.views?.[connKey(c)]) this.doc.setMappingView(nc, clip.views[connKey(c)]);
      const col = clip.colors[connKey(c)];
      if (col) this.doc.setCableColor(connKey(nc), col);
    }
    const ids = [...map.values()];
    this.canvas.select(ids.length ? { kind: 'modules', ids } : { kind: 'none' });
    this.canvas.invalidateAnchors();
    this.toasts.show(skipped.length
      ? `Pasted ${ids.length}; ${skipped.length} unknown module${skipped.length > 1 ? 's' : ''} skipped.`
      : `Pasted ${ids.length} module${ids.length > 1 ? 's' : ''}.`);
  }

  /** A copied graph preserves authored mapping ranges, but never creates a
   * second owner. All remapped IDs, module data, colours and cables commit together. */
  private async pasteMappedGraph(clip: Clip, dx: number, dy: number): Promise<void> {
    const map = new Map<number, number>();
    await this.mutateMappingGraph(() => {
      for (const m of clip.modules) {
        if (!this.registry.get(m.module)) throw new Error('Unknown module "' + m.module + '".');
        const id = this.allocateId();
        this.doc.addModule(m.module, m.parameters ?? {}, m.pos[0] + dx, m.pos[1] + dy, id);
        Object.assign(this.doc.modules.get(id)!, m.extra);
        if (m.label) this.doc.setLabel(id, m.label);
        map.set(m.id, id);
      }
      for (const c of clip.connections) {
        const from = map.get(c.from.module), to = map.get(c.to.module);
        if (from === undefined || to === undefined) continue;
        const nc = { ...c, from: { ...c.from, module: from }, to: { ...c.to, module: to } };
        if (this.doc.has(nc)) continue;
        this.doc.connect(nc);
        if (clip.views?.[connKey(c)]) this.doc.setMappingView(nc, clip.views[connKey(c)]);
        const col = clip.colors[connKey(c)];
        if (col) this.doc.setCableColor(connKey(nc), col);
      }
    });
    const ids = [...map.values()];
    this.canvas.select({ kind: 'modules', ids });
    this.canvas.invalidateAnchors();
    this.toasts.show(`Pasted ${ids.length} module${ids.length > 1 ? 's' : ''}.`);
  }

  private newPatch(): void {
    if (this.documentBusy) return;
    this.loadPatch({
      format: 'wirescape.native.patch', version: 2, modules: [], connections: [],
      ui: { positions: {}, labels: {}, view: { x: 0, y: 0, zoom: 1 } },
    }, 'Untitled');
    this.toasts.show('New patch.');
  }

  private exportPatch(): void {
    if (this.documentBusy) return;
    const json = JSON.stringify(this.withPresets(this.doc.toJSON()), null, 2);
    const blob = new Blob([json], { type: 'application/json' });
    const url = URL.createObjectURL(blob);
    const a = el('a') as HTMLAnchorElement;
    a.href = url;
    a.download = `${this.patchName.replace(/[^\w\-]+/g, '-').toLowerCase() || 'patch'}.wirescape.json`;
    a.click();
    setTimeout(() => URL.revokeObjectURL(url), 2000);
    this.doc.markClean();
    this.refreshDirty();
    this.autosave(true);
    this.toasts.show('Patch saved.');
  }

  private async importFile(): Promise<void> {
    const f = this.fileInput.files?.[0];
    if (!f) return;
    if (this.documentBusy) return;
    const request = ++this.readEpoch, view = this.viewEpoch;
    this.bundledPatch = true;
    try {
      const text = await f.text();
      if (this.documentBusy || request !== this.readEpoch || view !== this.viewEpoch) return;
      const patch = JSON.parse(text) as PatchV2;
      if (!Array.isArray(patch.modules) || !Array.isArray(patch.connections)) {
        throw new Error('That file is not a Wirescape patch.');
      }
      await this.loadPatch(patch, f.name.replace(/\.(wirescape\.)?json$/i, ''), true);
      const unknown = [...this.doc.modules.values()].filter(m => !this.registry.has(m.module));
      this.toasts.show(unknown.length
        ? `Patch opened. ${unknown.length} unknown module${unknown.length > 1 ? 's' : ''} kept as-is.`
        : 'Patch opened.');
    } catch (err) {
      this.toasts.show(err instanceof Error ? err.message : 'Could not open that file.', 'error');
    }
    this.fileInput.value = '';
  }

  private refreshDirty(): void {
    this.dirtyDot.classList.toggle('on', this.doc.dirty || this.draftVisible);
  }

  // ---- edits through the engine -----------------------------------------

  /**
   * The UI draws a change at once, sends it to the engine, and rolls back
   * with a message if the engine refuses.
   */
  private openOscEditor(id: number, notice?: ScriptLinkNotice): void {
    const mod = this.doc.modules.get(id);
    if (this.documentBusy || !mod) return;
    const w = window as unknown as { wirescapeScripting?: ScriptingApi; wirescapeScriptFiles?: ScriptFilesApi };
    if (mod.module === 'osc.in') showOscEditor(this.oscEditor, oscEditorSource(mod),
      async (config: OscConfig) => this.commitOscConfig(id, config, 'osc.in'),
      row => readOscRaw(this.doc, this.ticker.last, id, row),
      refresh => this.ticker.bindGlobal(refresh), {
        moduleId: id, link: readScriptLink(this.doc.ui.scriptLinks, id),
        scripting: w.wirescapeScripting, files: w.wirescapeScriptFiles, notice,
        cabledRows: this.cabledOscRows(id),
        apply: (link, rows) => this.applyScriptSync(id, link, rows),
        reopen: next => { if (this.oscEditor.isOpen) this.openOscEditor(id, next); },
        linkAnother: async link => {
          const added = await this.linkAnotherOscIn(id, link);
          if (added !== null) this.openOscEditor(added, { syncNow: true });
          return added !== null;
        },
      });
    else if (mod.module === 'osc.out') showOscOutEditor(this.oscEditor, oscEditorSource(mod),
      async (config: OscOutConfig) => this.commitOscConfig(id, config, 'osc.out'));
  }

  /** 0-based OSC In rows whose output `rowN` has a cable (A184). */
  private cabledOscRows(id: number): Set<number> {
    const rows = new Set<number>();
    for (const c of this.doc.connections) {
      const m = c.from.module === id ? /^row([1-8])$/.exec(c.from.port) : null;
      if (m) rows.add(Number(m[1]) - 1);
    }
    return rows;
  }

  /** SC6 (0025 §4.4): write or delete `ui.scriptLinks[id]` and commit synced rows as one undo step. */
  private async applyScriptSync(id: number, link: ScriptLink | null, rows: OscRow[] | null): Promise<boolean> {
    if (this.documentBusy || !await this.waitBeforeGraphAuthoring()) return false;
    const mod = this.doc.modules.get(id);
    if (this.documentBusy || mod?.module !== 'osc.in') return false;
    const epoch = this.viewEpoch, key = String(id);
    const prior = this.doc.ui.scriptLinks === undefined ? undefined : structuredClone(this.doc.ui.scriptLinks);
    const links = { ...(this.doc.ui.scriptLinks as Record<string, unknown> | undefined) };
    if (link) links[key] = { script: link.script, part: link.part }; else delete links[key];
    const write = (value: unknown) => {
      if (value === undefined || !Object.keys(value as object).length) delete this.doc.ui.scriptLinks;
      else this.doc.ui.scriptLinks = value;
    };
    this.history.flush();
    write(links);
    if (!rows) {
      // UI-only change: a same-value label write records it as its own undo step.
      this.doc.setLabel(id, this.doc.label(id) ?? '');
      this.history.flush();
      return true;
    }
    const { config } = readOscConfig(oscEditorSource(mod));
    config.rows = rows;
    const ok = await this.commitOscConfig(id, config, 'osc.in');
    if (!ok && epoch === this.viewEpoch) write(prior);
    return ok;
  }

  /** SC6 overflow: one OSC In beside `id`, on the same port, rows off, linked to `part + 1`. */
  private async linkAnotherOscIn(id: number, link: ScriptLink): Promise<number | null> {
    if (this.documentBusy || !await this.waitBeforeGraphAuthoring() || this.documentBusy) return null;
    const d = this.registry.get('osc.in'), mod = this.doc.modules.get(id);
    if (!d || mod?.module !== 'osc.in') return null;
    const params = Object.fromEntries(d.parameters.map(p => [p.id, p.default]));
    const config = genericOscDefaults();
    config.port = readOscConfig(oscEditorSource(mod)).config.port;
    config.rows.forEach(r => { r.enabled = false; }); // free rows for the script (0025 §4.4)
    this.history.flush();
    const before = { patch: this.doc.toJSON(), dirty: this.doc.dirty, restoreHistory: this.history.checkpoint() };
    const added = this.allocateId(), [x, y] = this.doc.position(id);
    this.beginDocumentOperation();
    try {
      this.doc.addModule('osc.in', params, x + (this.canvas.cardFor(id)?.width ?? 320) + 40, y, added);
      const edit = splitOscEditorSave(this.doc.modules.get(added)!, config);
      this.doc.ui.scriptLinks = { ...(this.doc.ui.scriptLinks as Record<string, unknown> | undefined),
        [String(added)]: { script: link.script, part: link.part + 1 } };
      this.doc.setIoFields(added, edit.authored.config, edit.authored.data);
      this.history.flush();
      await this.applyAuthoredGraph(before, this.doc.toJSON());
      this.canvas.invalidateAnchors();
      this.toasts.show(`OSC In added, linked to ${link.script} part ${link.part + 2}.`);
      return added;
    } catch (err) {
      this.toasts.show(err instanceof Error ? err.message : 'The engine refused that module.', 'error');
      return null;
    } finally { this.endDocumentOperation(); }
  }

  /** SC1 quick kind edit explicitly uses the acknowledged ordinary graph path. */
  private async quickOscKind(id: number, row: number, kind: OscRow['kind']): Promise<boolean> {
    const mod = this.doc.modules.get(id);
    if (this.documentBusy || mod?.module !== 'osc.in' || row < 0 || row >= 8) return false;
    const { config } = readOscConfig(oscEditorSource(mod));
    if (config.rows[row].kind === kind) return true;
    config.rows[row].kind = kind;
    return this.commitOscConfig(id, config, 'osc.in', true);
  }

  /** Row-only saves use live data; construction and explicit quick kind edits use a graph replan. */
  private async commitOscConfig(id: number, config: OscConfig | OscOutConfig,
    type: 'osc.in' | 'osc.out', forceGraph = false): Promise<boolean> {
    if (this.documentBusy || !await this.waitBeforeGraphAuthoring()) return false;
    const mod = this.doc.modules.get(id);
    if (!mod || mod.module !== type) return false;
    const epoch = this.viewEpoch;
    const before = { patch: this.doc.toJSON(), dirty: this.doc.dirty,
      restoreHistory: this.history.checkpoint() };
    this.history.flush();
    const edit = splitOscEditorSave(mod, config);
    if (!forceGraph && !oscConstructionChanged(mod, config)) {
      const running = this.editEngine();
      const pending = running instanceof RealEngine && running.hasPendingConfig(id);
      // A retained data write must not replace a pending construction intent.
      this.beginDocumentOperation();
      try {
        if (!running.setData) throw new Error('Live OSC data is unavailable.');
        const data = edit.authored.data as Record<string, Record<string, unknown>>;
        await running.setData(id, 'routes', edit.value, {
          value: data.routes, replaceConfig: !pending, config: edit.authored.config,
        });
        if (epoch !== this.viewEpoch) return false;
        if (pending) this.doc.setModuleData(id, edit.authored.data);
        else this.doc.setIoFields(id, edit.authored.config, edit.authored.data);
        this.history.flush();
        this.toasts.show(`${type === 'osc.out' ? 'OSC Out' : 'OSC'} addresses applied.`);
        return true;
      } catch (e) {
        if (epoch === this.viewEpoch)
          this.toasts.show(e instanceof Error ? e.message : 'OSC data refused.', 'error');
        return false;
      } finally { this.endDocumentOperation(); }
    }
    this.doc.setIoFields(id, edit.authored.config, edit.authored.data);
    try {
      await this.applyAuthoredGraph(before, this.doc.toJSON());
      if (epoch !== this.viewEpoch) return false;
      this.history.flush();
      const running = this.editEngine();
      this.toasts.show(running instanceof RealEngine && running.hasPendingConfig(id)
        ? 'Configuration queued until the previous transition finishes.'
        : `${type === 'osc.out' ? 'OSC Out' : 'OSC'} addresses applied.`);
      return true;
    } catch (e) {
      if (epoch === this.viewEpoch) {
        this.toasts.show(e instanceof Error ? e.message : 'OSC configuration refused.', 'error');
      }
      return false;
    }
  }

  /** One snapshot for the preset, each value still uses the normal engine setParam. */
  private applyModulePreset(moduleId: number, values: Readonly<Record<string, number>>): void {
    if (this.documentBusy) return;
    const module = this.doc.modules.get(moduleId);
    const d = module && this.registry.get(module.module);
    if (!module || !d) return;
    this.history.flush();
    for (const param of d.parameters) {
      const value = values[param.id];
      if (value !== undefined) this.commitParam(moduleId, param.id, value, true);
    }
    this.history.flush();
  }

  private commitParam(moduleId: number, paramId: string, value: number, commit: boolean): void {
    if (this.documentBusy) return;
    const before = this.doc.param(moduleId, paramId);
    const beforeDocument = this.doc.toJSON(), wasDirty = this.doc.dirty;
    this.doc.setParam(moduleId, paramId, value);
    try {
      this.editEngine().setParam(moduleId, paramId, value);
      this.trackRollback(() => {
        const m = this.doc.modules.get(moduleId);
        if (before === undefined && m?.parameters) delete m.parameters[paramId];
        else if (before !== undefined) this.doc.setParam(moduleId, paramId, before);
        // Refusal while Q16 holds the document cannot turn an originally
        // clean, unchanged patch into a dirty one.
        if (!wasDirty && JSON.stringify(this.doc.toJSON()) === JSON.stringify(beforeDocument))
          this.doc.markClean();
        this.canvas.cardFor(moduleId)?.panel?.refreshParam(paramId);
      });
    } catch (err) {
      if (before === undefined) {
        const m = this.doc.modules.get(moduleId);
        if (m?.parameters) delete m.parameters[paramId];
      } else {
        this.doc.setParam(moduleId, paramId, before);
      }
      if (!wasDirty && JSON.stringify(this.doc.toJSON()) === JSON.stringify(beforeDocument))
        this.doc.markClean();
      this.canvas.cardFor(moduleId)?.panel?.refreshParam(paramId);
      this.toasts.show(err instanceof EngineRefusal ? err.message : 'The engine refused that change.', 'error');
    }
    if (commit && paramId === 'bpm' && this.lastStatus) this.statusBar.update(this.lastStatus);
  }

  /**
   * Stopped Groove Apply (#498): only on a current-generation measured stop,
   * through the existing whole-graph load. The new graph starts stopped; a
   * refusal keeps the draft and never starts anything.
   */
  private groovePatternEnabled(): boolean {
    return this.engine instanceof RealEngine && this.engine.supportsGroovePattern();
  }

  private async applyGroove(id: number): Promise<boolean> {
    if (this.documentBusy || this.draftVisible || !this.engine.canApplyGroove(id)) return false;
    // Q16: a groove graph replan must not anchor ahead of an unconfirmed edit.
    if (!await this.waitBeforeGraphAuthoring() || this.documentBusy || this.draftVisible ||
        !this.engine.canApplyGroove(id)) return false;
    if (this.engine instanceof RealEngine && this.engine.supportsGroovePattern())
      return this.applyLiveGroove(id, this.engine);
    const unstage = this.grooves.stage(id);
    try {
      const before = { patch: this.doc.toJSON(), dirty: this.doc.dirty,
        restoreHistory: this.history.checkpoint() };
      await this.applyAuthoredGraph(before, this.doc.toJSON());
      this.toasts.show('Pattern loaded · press play to start from step 1.');
      return true;
    } catch (e) {
      unstage();
      this.toasts.show(`Pattern not applied, the draft is kept: ${e instanceof Error ? e.message : 'refused'}`, 'error');
      return false;
    }
  }

  /** A100: only descriptor-advertised pattern slots use the live path. */
  private async applyLiveGroove(id: number, engine: RealEngine): Promise<boolean> {
    const edit = this.grooves.classify(id), epoch = this.viewEpoch;
    if (!edit) {
      this.toasts.show('Invalid Groove draft; no pattern or construction was applied.', 'error');
      return false;
    }
    this.beginDocumentOperation();
    try {
      if (edit.kind === 'pattern') {
        const pending = engine.hasPendingConfig(id);
        await engine.setData(id, 'pattern', edit.pattern, {
          value: edit.saved.data.pattern as Record<string, unknown>,
          replaceConfig: !pending, config: edit.saved.config,
        });
        if (epoch !== this.viewEpoch) return false;
        this.grooves.acceptPattern(id, edit.saved);
        this.doc.setIoFields(id, edit.saved.config, edit.saved.data);
        this.history.flush();
        this.toasts.show('Groove pattern applied live; construction and transport retained.');
        return true;
      }
      if (!engine.hasApplyGraph()) throw new Error('Groove construction requires applyGraph.');
      const fields = this.grooves.constructionFields(id);
      if (!fields) throw new Error('Invalid Groove construction.');
      const before = { patch: this.doc.toJSON(), dirty: this.doc.dirty,
        restoreHistory: this.history.checkpoint() };
      this.history.flush();
      const unstage = this.grooves.stageFields(id, fields);
      try {
        this.doc.setIoFields(id, fields.config, fields.data);
        await this.applyAuthoredGraph(before, this.doc.toJSON());
        if (epoch !== this.viewEpoch) return false;
        if (engine.hasPendingConfig(id)) {
          unstage();
          this.grooves.queueConstruction(id, fields);
          this.toasts.show(`Groove construction (${edit.reason}) queued until the previous transition finishes.`);
        } else this.toasts.show(`Groove construction (${edit.reason}) applied through graph replacement.`);
        this.history.flush();
        return true;
      } catch (e) {
        unstage();
        throw e;
      }
    } catch (e) {
      if (epoch === this.viewEpoch)
        this.toasts.show(`Groove draft not applied: ${e instanceof Error ? e.message : 'refused'}`, 'error');
      return false;
    } finally {
      this.endDocumentOperation();
      this.grooves.changed();
    }
  }

  /** Rising-edge transport request: a high then low value on the engine only, never in the document. */
  /** Transport request as a 1 → 0 pulse; the engine acts on the rising edge, so 60 ms spans many blocks. */
  /** Rising-edge pulses in flight per `module:param`; a repeat press queues behind the falling edge, never merges into it. */
  private groovePulses = new Map<string, number>();
  /**
   * Sends one rising edge (`1`, then `0` after 60 ms). Presses of the same command queue: each reaches the
   * engine as its own low→high edge, in order, so a quick second press is neither dropped nor replayed.
   * Returns false when the press was refused (the pane must then not show a state change).
   */
  private grooveCommand(id: number, param: string): boolean {
    if (this.documentBusy || this.draftVisible) return false;
    const key = `${id}:${param}`;
    const fire = (): void => {
      try {
        this.engine.setParam(id, param, 1);
        setTimeout(() => {
          try { this.engine.setParam(id, param, 0); } catch { /* engine gone */ }
          const left = (this.groovePulses.get(key) ?? 1) - 1;
          if (left > 0) { this.groovePulses.set(key, left); fire(); } else this.groovePulses.delete(key);
        }, 60);
      } catch (e) {
        this.groovePulses.delete(key);
        this.toasts.show(e instanceof Error ? e.message : 'The engine refused that request.', 'error');
      }
    };
    const inFlight = this.groovePulses.get(key);
    if (inFlight !== undefined) { this.groovePulses.set(key, inFlight + 1); return true; }
    this.groovePulses.set(key, 1);
    fire();
    return this.groovePulses.has(key);
  }

  private learnLabel(t: LearnTarget): string {
    const patch = this.doc.view();
    return `${moduleName(patch, this.registry, t.module)} · ${paramName(patch, this.registry, { module: t.module, port: t.param })}`;
  }

  private learnServices(): LearnServices {
    return { doc: this.doc, allocateId: () => this.allocateId(), devices: () => this.lastStatus?.midi.devices ?? [],
      fullRangeBase: t => { // I6: modulatable targets only; the engine's minimum is the 0 % end
        const m = this.doc.modules.get(t.module), p = m && this.registry.get(m.module);
        const d = p && findParam(p, t.param);
        return d?.modulatable ? d.minimum : undefined;
      } };
  }

  /** MIDI Learn confirmed (#287): write the CC row, feed and cable onto the knob, one undo step. */
  private commitLearn(target: LearnTarget, capture: LearnCapture, anyChannel: boolean): void {
    if (this.learnEpoch !== this.viewEpoch) {
      this.toasts.show('The patch changed while learning; nothing was mapped.', 'error');
      return;
    }
    this.applyLearn(() => {
      const owner = deriveMappings(this.doc.toJSON(), this.registry).find(m =>
        m.connection.to.module === target.module && m.connection.to.port === target.param &&
        m.source.kind !== 'cc');
      if (owner) throw ownerRefusal(owner);
      const r = commitLearn(this.learnServices(), target, capture, anyChannel);
      const shared = alsoMovedByCc(this.doc.view(), this.registry, { module: target.module, port: target.param });
      if (shared.length) r.notes.push(`it also moves ${shared.join(' and ')}`);
      const note = r.notes.length ? ` (${r.notes.join('; ')})` : '';
      return { revert: r.revert, message: `CC ${capture.controller} learned${note}.` };
    }, 'MIDI Learn');
  }

  private forgetLearn(target: LearnTarget): void {
    this.applyLearn(() => {
      const patch = this.doc.toJSON();
      const owner = deriveMappings(patch, this.registry).find(m => m.source.kind === 'cc' &&
        m.connection.to.module === target.module && m.connection.to.port === target.param);
      const plan = owner && this.removalPlan(patch, owner.connection);
      const r = forgetLearn(this.learnServices(), target);
      if (r && plan) for (const w of plan.writes) this.doc.setParam(w.module, w.param, w.value);
      return r && { revert: r.revert, message: 'MIDI mapping forgotten.' };
    }, 'Forget MIDI mapping');
  }

  /** Keel #500: serialize Learn/Forget and its recovery replan with all document edits. */
  private applyLearn(change: () => { message: string } | null, what: string): void {
    if (this.documentBusy) return;
    const realForGate = this.editEngine();
    if (realForGate instanceof RealEngine && (realForGate.hasUnconfirmedEdits() || this.graphChain)) {
      void this.waitBeforeGraphAuthoring().then(ok => { if (ok) this.applyLearn(change, what); });
      return;
    }
    const restoreHistory = this.history.checkpoint();
    const previous = this.doc.toJSON(), wasDirty = this.doc.dirty;
    let result: { message: string } | null;
    try { result = change(); } catch (err) {
      this.doc.replace(previous);
      if (!wasDirty) this.doc.markClean();
      restoreHistory();
      this.refreshDirty();
      this.toasts.show(err instanceof Error ? err.message : `${what} failed.`, 'error');
      return;
    }
    if (!result) return;
    this.history.flush(); // one gesture, one undo step, even when confirmed with Enter
    const submitted = this.doc.toJSON();
    const epoch = this.viewEpoch, engine = this.editEngine();

    this.beginDocumentOperation(); // protects patch, cables, rows, labels, undo and Save
    this.learnApplyingEl.hidden = false;
    this.learnApplyingEl.style.display = '';
    this.toasts.show('Applying MIDI Learn…');
    const real = engine instanceof RealEngine ? engine : null;
    const gen0 = real?.generation();
    let phase: 'reply' | 'wait-gen' | 'applied' | 'not-applied' | 'restart-required' | 'restart' = 'reply';
    let genTimer = 0, pushTimer = 0, restored = false;
    let removeGen = () => {}, removeConnection = () => {};
    let clickRestart = () => {}, resolveRecovery = () => {};
    let restartClick = new Promise<void>(resolve => { clickRestart = resolve; });
    const recoveryDone = new Promise<void>(resolve => { resolveRecovery = resolve; });
    const restore = () => {
      if (restored) return;
      restored = true;
      const restoredPatch = structuredClone(previous), view = this.doc.ui.view;
      if (view !== undefined) (restoredPatch.ui ??= {}).view = view;
      else if (restoredPatch.ui) delete restoredPatch.ui.view;
      this.doc.replace(restoredPatch);
      if (!wasDirty) this.doc.markClean();
      restoreHistory();
      requestAnimationFrame(() => this.canvas.invalidateAnchors());
      this.refreshDirty();
    };
    const showRestart = () => {
      if (phase === 'reply' || phase === 'wait-gen') phase = 'restart-required';
      if (this.learnRestartPrompt || !real) return;
      const panel = el('div', 'learn-restart-prompt', 'Engine not responding. ');
      panel.dataset.testid = 'midi-learn-restart-prompt';
      panel.setAttribute('role', 'alert');
      Object.assign(panel.style, { position: 'fixed', inset: 'auto 1rem 1rem auto', zIndex: '10000',
        padding: '1rem', background: '#211d1a', color: '#fff', border: '1px solid #e58b58' });
      const button = el('button', 'learn-restart-button', 'Restart engine') as HTMLButtonElement;
      button.dataset.testid = 'midi-learn-restart';
      button.addEventListener('click', () => {
        button.disabled = true;
        this.learnRestartPrompt?.remove();
        this.learnRestartPrompt = null;
        phase = 'restart';
        clickRestart();
      });
      panel.append(button);
      document.body.append(panel);
      this.learnRestartPrompt = panel;
    };
    const recover = async () => {
      restore();
      while (true) {
        await restartClick;
        restartClick = new Promise<void>(resolve => { clickRestart = resolve; });
        try {
          await real!.restartEngine();
          phase = 'applied';
          this.toasts.show('Engine restarted; the pre-Learn patch is running.', 'error');
          resolveRecovery();
          return;
        } catch (err) {
          phase = 'restart-required';
          this.toasts.show(err instanceof Error ? err.message : 'Could not restart engine.', 'error');
          showRestart();
        }
      }
    };
    let recovering = false;
    const requireRestart = () => {
      if (phase === 'applied' || phase === 'not-applied') return;
      window.clearTimeout(genTimer); window.clearTimeout(pushTimer);
      removeGen(); removeConnection();
      showRestart();
      if (!recovering && real) { recovering = true; void recover(); }
    };
    if (real && gen0 !== undefined) {
      genTimer = window.setTimeout(() => { if (phase === 'reply') phase = 'wait-gen'; }, 3000);
      pushTimer = window.setTimeout(requireRestart, 10_000);
      removeGen = real.onGeneration(gen => {
        if (phase !== 'wait-gen') return;
        const applied = BigInt(gen) > BigInt(gen0);
        // A generation push proves a swap occurred, not that all live
        // parameter events were accepted. applyGraph must await its exact
        // correlated ACK (including 'unapplied'), or require recovery.
        if (!real.settleUnansweredLoad(applied)) return;
        phase = applied ? 'applied' : 'not-applied';
        window.clearTimeout(genTimer); window.clearTimeout(pushTimer); removeGen();
        if (!applied) restore();
      });
      removeConnection = real.onConnection(state => {
        if (state === 'restarting' && phase !== 'applied' && phase !== 'not-applied') requireRestart();
      });
    }
    const before = { patch: previous, dirty: wasDirty, restoreHistory };
    // Preserve the legacy Learn loadGraph protocol when no live capability
    // is advertised; current engines use the A101 mapping transaction.
    const request = real && !real.hasApplyGraph()
      ? this.applyAuthoredGraph(before, submitted) : this.applyMappingGraph(before, submitted);
    const pending = request.then(() => {
      if (phase !== 'not-applied' && phase !== 'restart-required' && phase !== 'restart') {
        phase = 'applied';
        this.toasts.show(result.message);
      }
    }).catch(async err => {
      window.clearTimeout(genTimer); window.clearTimeout(pushTimer);
      if (phase === 'not-applied') return;
      if (phase === 'restart-required' || phase === 'restart') { await recoveryDone; return; }
      if (this.viewEpoch !== epoch || this.editEngine() !== engine) return;
      if (err instanceof MappingAckRefusal) return; // A101 already reconciled model and history.
      const reason = err instanceof EngineRefusal && err.detail.engine
        ? `${what} was refused: ${err.message}` : (err instanceof Error ? err.message : `${what} failed.`);
      restore();
      if (err instanceof EngineRefusal && err.detail.engine) {
        this.toasts.show(`${reason}. It was taken back out of the patch.`, 'error');
      } else this.toasts.show(reason, 'error');
    }).finally(() => {
      window.clearTimeout(genTimer); window.clearTimeout(pushTimer);
      removeGen(); removeConnection();
      this.learnRestartPrompt?.remove(); this.learnRestartPrompt = null;
      this.learnSettled = null;
      this.learnApplyingEl.hidden = true;
      this.learnApplyingEl.style.display = 'none';
      this.endDocumentOperation();
    });
    this.learnSettled = pending;
  }

  private setMidiEndpoint(moduleId: number, endpoint: string, systemName?: string): void {
    if (this.documentBusy) return;
    void (async () => {
      if (!await this.waitBeforeGraphAuthoring()) return;
      const before = { patch: this.doc.toJSON(), dirty: this.doc.dirty,
        restoreHistory: this.history.checkpoint() };
      this.doc.setModuleEndpoint(moduleId, endpoint, systemName);
      try {
        await this.applyAuthoredGraph(before, this.doc.toJSON());
      } catch (err) {
        // Legacy loadGraph recovery is retained for absent capability only.
        const running = this.editEngine();
        if (!(running instanceof RealEngine && running.hasApplyGraph()))
          void running.loadGraph(before.patch);
        this.toasts.show(err instanceof Error ? err.message : 'MIDI endpoint change was refused.', 'error');
      }
    })();
  }

  /** Channel picker / Multi Out rail: route ports to device buses as one undoable graph edit. */
  private editRoutes(edit: RouteEdit): void {
    if (this.documentBusy) { this.canvas.refreshRoutes(); return; }
    // runtime_patch refuses an empty `outputs` array; keep the last route instead of sending it.
    if (edit.routes.length && this.doc.routeCountAfter(edit.module, edit.routes) === 0) {
      this.toasts.show('At least one output channel must stay on: a patch with no routed output does not play.', 'error');
      this.canvas.refreshRoutes();
      return;
    }
    void (async () => {
      if (!await this.waitBeforeGraphAuthoring()) { this.canvas.refreshRoutes(); return; }
      const before = { patch: this.doc.toJSON(), dirty: this.doc.dirty,
        restoreHistory: this.history.checkpoint() };
      if (edit.portsShown) this.doc.setPortsShown(edit.module, edit.portsShown.dir, edit.portsShown.count);
      for (const r of edit.routes) this.doc.setRoute(edit.module, r.port, r.buses);
      try {
        await this.applyAuthoredGraph(before, this.doc.toJSON());
      } catch (err) {
        const running = this.editEngine();
        if (!(running instanceof RealEngine && running.hasApplyGraph()))
          void running.loadGraph(before.patch);
        this.toasts.show(err instanceof Error ? err.message : 'The output routing change was refused.', 'error');
      }
    })();
  }

  private commitModAmount(c: Connection, amount: number, _commit: boolean): void {
    if (this.documentBusy) return;
    const previous = this.doc.connections.find(x => connKey(x) === connKey(c))?.amount;
    this.doc.setModAmount(c, amount);
    this.editEngine().setModAmount(c, amount);
    this.trackRollback(() => this.doc.setModAmount(c, previous ?? 0));
  }

  // ---- MM1 mappings model (the panel and map mode consume these in MM2/3) ----

  private async editMappingRange(c: Connection, end: 'min' | 'max', normalized: number): Promise<void> {
    if (this.documentBusy || !await this.waitBeforeGraphAuthoring() || this.documentBusy)
      throw new Error('The document is busy.');
    const before = this.doc.toJSON();
    const old = deriveMappings(before, this.registry).find(m => connKey(m.connection) === connKey(c));
    if (!old) throw new Error('The mapping no longer exists.');
    const edit = planMappingRange(before, this.registry, c, end, normalized);
    const engine = this.editEngine();
    const setBase = async (value: number) => {
      if (engine instanceof RealEngine) await engine.setParamConfirmed(c.to.module, c.to.port, value);
      else engine.setParam(c.to.module, c.to.port, value);
    };
    const setAmount = async () => {
      if (engine instanceof RealEngine) await engine.setModAmountConfirmed(edit.connection, edit.amount);
      else engine.setModAmount(edit.connection, edit.amount);
    };
    this.history.flush();
    this.beginDocumentOperation();
    let baseAccepted = false;
    try {
      if (edit.base !== undefined) { await setBase(edit.base); baseAccepted = true; }
      await setAmount();
      // Author one history gesture only after both live replies.
      if (edit.base !== undefined) this.doc.setParam(c.to.module, c.to.port, edit.base);
      this.doc.setModAmount(c, edit.amount);
      this.history.flush();
      this.refreshDirty();
    } catch (err) {
      if (baseAccepted) {
        try { await setBase(old.base); }
        catch {
          // A disconnect reloads the unchanged authored document. If the
          // same session still has a confirmed base, reflect that truth.
          const confirmed = engine instanceof RealEngine ? engine.confirmedDocument() : null;
          const value = confirmed?.modules.find(m => m.id === c.to.module)?.parameters?.[c.to.port];
          if (value !== undefined && value !== old.base) {
            this.doc.setParam(c.to.module, c.to.port, value);
            this.history.flush();
            this.refreshDirty();
          }
          this.toasts.show('Range edit and its live compensation were refused.', 'error');
        }
      }
      throw err;
    } finally { this.endDocumentOperation(); }
  }

  /** All mapping-bearing edits share the same graph/ACK/undo boundary. */
  private async mutateMappingGraph(author: (previous: PatchV2) => void): Promise<void> {
    if (this.documentBusy || !await this.waitBeforeGraphAuthoring() || this.documentBusy)
      throw new Error('The document is busy.');
    const engine = this.editEngine();
    if (engine instanceof RealEngine && !engine.hasApplyGraph())
      throw new Error('Live mapping requires an engine that supports applyGraph.');
    const previous = this.doc.toJSON();
    const before = { patch: previous, dirty: this.doc.dirty, restoreHistory: this.history.checkpoint() };
    this.beginDocumentOperation();
    try {
      try { author(previous); }
      catch (err) {
        this.doc.replace(previous);
        if (!before.dirty) this.doc.markClean();
        before.restoreHistory();
        this.refreshDirty();
        throw err;
      }
      this.history.flush();
      const submitted = this.doc.toJSON();
      if (JSON.stringify(submitted) === JSON.stringify(previous)) return;
      await this.applyMappingGraph(before, submitted);
      this.ticker.resetTelemetry();
      this.refreshDirty();
    } finally { this.endDocumentOperation(); }
  }

  private authorMapping(plan: MappingGraphEdit, adding: boolean): void {
    for (const w of plan.writes) this.doc.setParam(w.module, w.param, w.value);
    if (adding) this.doc.connect(plan.connection);
    else this.doc.disconnect(plan.connection);
  }

  private changeMappingGraph(build: (patch: PatchV2) => MappingGraphEdit, adding: boolean): Promise<void> {
    return this.mutateMappingGraph(patch => this.authorMapping(build(patch), adding));
  }

  /** A101: one correlated, serialized mapping graph transaction. Any partial
   * ACK refuses the entire gesture; only the prior graph may compensate it. */
  private async applyMappingGraph(
    before: { patch: PatchV2; dirty: boolean; restoreHistory: HistoryCheckpoint },
    submitted: PatchV2,
  ): Promise<void> {
    const engine = this.editEngine();
    this.mappingGraphEngine = engine;
    let partial = false;
    const off = engine.onUnapplied?.(items => { if (items.length) partial = true; });
    const confirmed = () => engine instanceof RealEngine ? engine.confirmedAuthoredDocument()
      : engine instanceof FakeEngine ? engine.confirmedDocument() : null;
    try {
      await this.applyAuthoredGraph(before, submitted, true);
      if (!partial) return;
      const firstAck = confirmed();
      let restored = false;
      partial = false;
      try {
        if (engine instanceof RealEngine) await engine.applyGraphLive(before.patch);
        else await engine.applyGraph(before.patch);
        restored = !partial;
      } catch { /* Refused compensation: the last ACK is authoritative. */ }
      if (restored) {
        this.doc.replace(before.patch);
        if (!before.dirty) this.doc.markClean();
        before.restoreHistory();
      } else {
        const actual = confirmed() ?? firstAck;
        if (actual) {
          this.history.checkpoint().reconcile(submitted, actual);
          if (firstAck) this.history.checkpoint().reconcile(firstAck, actual);
          this.doc.replace(actual);
          this.doc.markDirty();
        }
      }
      this.ticker.resetTelemetry();
      this.canvas.invalidateAnchors();
      this.refreshDirty();
      const message = restored ? 'Mapping refused: some parameter values were not applied.'
        : 'Mapping refused and compensation failed; the last acknowledged graph was restored.';
      this.toasts.show(message, 'error');
      throw new MappingAckRefusal(message);
    } finally {
      off?.();
      this.mappingGraphEngine = null;
    }
  }

  /** The next Macros module is one more node in free space below the last one: one applyGraph, one undo step (I1, I5, I7). */
  private addMacroPage(): Promise<void> {
    return this.mutateMappingGraph(previous => {
      const plan = planAddMacroPage(previous, this.registry); // refuses at the 65th node before any edit (A101)
      // Ordinary document edits (not replace, which resets history), so the page is one undo step (I7).
      const last = previous.modules.filter(m => m.module === 'essentials.macro').pop();
      const above = last && this.canvas.cardFor(last.id);
      const r = this.canvas.viewport.rect(), world = this.canvas.viewport.toWorld(r.left + 40, r.top + 40);
      const [x, y] = last ? this.doc.position(last.id) : [world.x, world.y];
      const at = y + (above ? above.height + 24 : 0);
      this.doc.addModule('essentials.macro', {}, x, at, plan.id);
      const card = this.canvas.cardFor(plan.id);
      if (card) this.placeInFreeSpace(plan.id, x, at, card.width, card.height);
    });
  }

  /** I2/I4: owned targets are greyed (not draggable); setParam-only ones dim while the panel is open. */
  private markMappedTargets(): void {
    const open = this.mappingsPanel.isOpen() || this.mapMode.active, mapping = this.mapMode.active;
    // Idle fast path: no mapping source cabled, panel closed, nothing marked. Stock documents pay nothing.
    if (!open && !this.canvas.root.querySelector('[data-mapped],[data-map-dim],[data-map-free]') &&
      !this.doc.connections.some(c => c.kind === 'modulation' &&
        MAPPING_SOURCE_MODULES.includes(this.doc.modules.get(c.from.module)?.module ?? ''))) return;
    const patch = this.doc.toJSON();
    for (const k of this.canvas.root.querySelectorAll<HTMLElement>(PARAM_CONTROL)) {
      const id = Number(k.closest<HTMLElement>('.module')!.dataset.id);
      const st = targetState(patch, this.registry, { module: id, port: k.dataset.param! });
      const owned = st.state === 'owned';
      // Only a control that sweeps the whole range locks the knob; a smaller amount leaves it as the starting point.
      if (owned && replacesKnob(st.owner)) { k.dataset.mapped = 'true'; k.title = 'Mapped to ' + st.owner.source.label; }
      else { delete k.dataset.mapped; if (k.title.startsWith('Mapped to ')) k.removeAttribute('title'); }
      if (mapping && st.state === 'free') k.dataset.mapFree = 'true'; else delete k.dataset.mapFree;
      if (mapping && owned) k.dataset.mapSource = st.owner.source.label; else delete k.dataset.mapSource;
      if (open && st.state === 'setparam-only') { k.dataset.mapDim = 'true'; k.title = st.reason; }
      else { delete k.dataset.mapDim; if (k.title === 'sets voices or structure; map it in the Player') k.removeAttribute('title'); }
    }
  }

  /** Map mode's OSC learn: the learned row and its mapping commit as one applyGraph (I1, I7). */
  private commitOscLearn(to: Endpoint, ev: OscLearnEvent): Promise<void> {
    return this.mutateMappingGraph(patch => {
      const plan = planOscLearn(patch, this.registry, to, ev, this.allocateId(), this.ticker.last?.effective[to.module]?.[to.port]);
      // Ordinary document edits (not replace), so the learn is one undo step (I7).
      for (const m of plan.patch.modules.filter(x => x.module === 'osc.in')) {
        const old = this.doc.modules.get(m.id);
        if (!old) {
          const [x, y] = this.doc.position(plan.connection.to.module);
          this.doc.addModule(m.module, {}, x - 380, y, m.id);
          this.doc.ui.mappingNodes = plan.patch.ui?.mappingNodes;
        } else if (JSON.stringify([old.config, old.data]) === JSON.stringify([m.config, m.data])) continue;
        this.doc.setIoFields(m.id, m.config, m.data);
      }
      this.authorMapping(plan, true);
    });
  }

  private addMapping(from: Endpoint, to: Endpoint): Promise<void> {
    return this.changeMappingGraph(patch => planAddMapping(patch, this.registry, from, to,
      this.ticker.last?.effective[to.module]?.[to.port]), true);
  }

  private removalPlan(patch: PatchV2, c: Connection, observed?: number): MappingGraphEdit {
    const m = deriveMappings(patch, this.registry).find(x => connKey(x.connection) === connKey(c));
    let value = observed ?? this.ticker.last?.outputs?.[c.from.module + ':' + c.from.port];
    if (value === undefined && m?.source.kind === 'macro') {
      const knob = 'knob' + m.source.row;
      const modulated = patch.connections.some(x => x.kind === 'modulation' &&
        x.to.module === c.from.module && x.to.port === knob);
      value = this.ticker.last?.effective[c.from.module]?.[knob];
      if (value === undefined && !modulated)
        value = patch.modules.find(x => x.id === c.from.module)?.parameters?.[knob] ?? 0;
    }
    return planRemoveMapping(patch, this.registry, c, value);
  }

  private removeMapping(c: Connection, observed?: number): Promise<void> {
    return this.changeMappingGraph(patch => this.removalPlan(patch, c, observed), false);
  }

  private isMapping(c: Connection): boolean {
    return deriveMappings(this.doc.toJSON(), this.registry).some(m => connKey(m.connection) === connKey(c));
  }

  private async reconnectMapping(old: Connection, next: Connection): Promise<void> {
    if (connKey(old) === connKey(next)) return;
    if (next.kind !== 'modulation') throw new Error('Reconnect a mapping to a modulatable parameter.');
    await this.mutateMappingGraph(patch => {
      const removed = this.removalPlan(patch, old);
      const added = planAddMapping(removed.patch, this.registry, next.from, next.to,
        this.ticker.last?.effective[next.to.module]?.[next.to.port]);
      this.authorMapping(removed, false);
      this.authorMapping(added, true);
    });
    this.toasts.show('Mapping reconnected.');
  }

  private async deleteMappedModules(ids: number[]): Promise<void> {
    const selected = new Set(ids);
    await this.mutateMappingGraph(patch => {
      for (const m of deriveMappings(patch, this.registry)) {
        if (selected.has(m.connection.from.module) && !selected.has(m.connection.to.module))
          this.authorMapping(this.removalPlan(this.doc.toJSON(), m.connection), false);
      }
      for (const id of ids) this.doc.removeModule(id);
    });
    this.canvas.select({ kind: 'none' });
    this.toasts.show(`${ids.length} module${ids.length > 1 ? 's' : ''} deleted.`);
  }

  private describeSource(c: Connection): string {
    const m = this.doc.modules.get(c.from.module);
    const d = m && this.registry.get(m.module);
    // A mapping source says which knob, CC or OSC address it is, not "Out 1" or "Row 1".
    const source = mappingSource(this.doc.view(), c.from);
    if (source) return source.kind === 'macro' ? source.label.replace(' · ', ' ') : source.label;
    const label = moduleName(this.doc.view(), this.registry, c.from.module);
    const port = d ? findPort(d, 'output', c.from.port)?.name ?? c.from.port : c.from.port;
    return `${label} ${port}`;
  }

  // ---- adding modules ---------------------------------------------------

  private addModuleCentred(type: string): number | null | Promise<number | null> {
    const r = this.canvas.viewport.rect();
    return this.addModuleAt(type, r.left + r.width / 2, r.top + r.height / 2, true);
  }

  private addModuleAt(type: string, clientX: number, clientY: number, centre = false): number | null | Promise<number | null> {
    if (this.documentBusy) return null;
    const d = this.registry.get(type);
    if (!d) { this.toasts.show(`Unknown module "${type}".`, 'error'); return null; }
    if (type === 'osc.in' || type === 'osc.out') return this.addNewOsc(type, clientX, clientY, centre).catch(err => {
      this.toasts.show(err instanceof Error ? err.message : 'The engine refused that module.', 'error');
      return null;
    });
    const world = this.canvas.viewport.toWorld(clientX, clientY);
    const params: Record<string, number> = {};
    for (const p of d.parameters) params[p.id] = p.default;
    // 0008 decision 8: new Clocks follow the host transport. Existing documents are not migrated.
    if (type === 'essentials.clock' && 'sync' in params) params.sync = NEW_MODULE_TEMPO_DEFAULT === 'host' ? 1 : 0;
    // chord-ui: new Chords start in Scale mode. The descriptor default stays 0, so old patches keep Shifts.
    if (type === 'essentials.chord' && 'mode' in params) params.mode = 2;
    // A new Sound Field always plays. The default stays Tiles, so old patches keep their silent spots.
    if (type === 'essentials.sound_field' && 'play' in params) params.play = 2;

    const id = this.allocateId();
    try {
      this.editEngine().addModule(id, type, params);
    } catch (err) {
      this.toasts.show(err instanceof EngineRefusal ? err.message : 'The engine refused that module.', 'error');
      return null;
    }
    // Rough centring: the real size is known once the card exists.
    const x = centre ? world.x - 300 : world.x - 40;
    const y = centre ? world.y - 180 : world.y - 30;
    // 0008 decision 8 (Groove half): new Grooves follow the host transport. Loaded documents are not migrated.
    this.doc.addModule(type, params, x, y, id, type === GROOVE ? newGrooveConfig(NEW_MODULE_TEMPO_DEFAULT) : undefined);
    this.trackRollback(() => this.doc.removeModule(id));
    if (centre) {
      const card = this.canvas.cardFor(id);
      if (card) this.placeInFreeSpace(id, world.x - card.width / 2, world.y - card.height / 2, card.width, card.height);
    }
    this.canvas.selectModule(id, false);
    this.canvas.invalidateAnchors();
    this.setLibraryOpen(false);
    this.toasts.show(`${d.name} added.`);
    return id;
  }

  /** Position a just-added card at the wanted spot, or the nearest free spot if that overlaps other cards. */
  private placeInFreeSpace(id: number, x: number, y: number, w: number, h: number): void {
    const occupied: Rect[] = [];
    for (const other of this.doc.modules.keys()) {
      if (other === id) continue;
      const c = this.canvas.cardFor(other);
      if (!c) continue;
      const [ox, oy] = this.doc.position(other);
      occupied.push({ x: ox, y: oy, w: c.width, h: c.height });
    }
    const vp = this.canvas.viewport;
    const r = vp.rect();
    const tl = vp.toWorld(r.left, r.top), br = vp.toWorld(r.right, r.bottom);
    const bounds = { x: tl.x, y: tl.y, w: br.x - tl.x, h: br.y - tl.y };
    const spot = findFreeSpot({ x, y, w, h }, occupied, 24, bounds);
    this.doc.setPosition(id, spot.x, spot.y);
  }

  /** SC1: one graph addition with explicitly authored defaults; old patches and paste stay unchanged. */
  private async addNewOsc(type: 'osc.in' | 'osc.out', clientX: number, clientY: number, centre: boolean): Promise<number | null> {
    if (this.documentBusy || !await this.waitBeforeGraphAuthoring() || this.documentBusy) return null;
    const d = this.registry.get(type);
    if (!d) { this.toasts.show('OSC module is unavailable.', 'error'); return null; }
    const world = this.canvas.viewport.toWorld(clientX, clientY);
    const params = Object.fromEntries(d.parameters.map(p => [p.id, p.default]));
    this.history.flush();
    const before = { patch: this.doc.toJSON(), dirty: this.doc.dirty, restoreHistory: this.history.checkpoint() };
    const id = this.allocateId();
    this.beginDocumentOperation();
    try {
      this.doc.addModule(type, params, centre ? world.x - 300 : world.x - 40, centre ? world.y - 180 : world.y - 30, id);
      const edit = splitOscEditorSave(this.doc.modules.get(id)!, type === 'osc.in' ? genericOscDefaults() : genericOscOutDefaults());
      this.doc.setIoFields(id, edit.authored.config, edit.authored.data);
      if (centre) {
        const card = this.canvas.cardFor(id);
        if (card) this.placeInFreeSpace(id, world.x - card.width / 2, world.y - card.height / 2, card.width, card.height);
      }
      this.history.flush();
      await this.applyAuthoredGraph(before, this.doc.toJSON());
      this.canvas.selectModule(id, false);
      this.canvas.invalidateAnchors();
      this.setLibraryOpen(false);
      this.toasts.show(d.name + ' added.');
      return id;
    } catch (err) {
      this.toasts.show(err instanceof Error ? err.message : 'The engine refused that module.', 'error');
      return null;
    } finally { this.endDocumentOperation(); }
  }

  private attachDropTarget(): void {
    const vp = this.canvas.root;
    vp.addEventListener('dragover', e => {
      if (e.dataTransfer?.types.includes('application/x-wirescape-module')) {
        e.preventDefault();
        e.dataTransfer.dropEffect = 'copy';
        vp.classList.add('drop-target');
      }
    });
    vp.addEventListener('dragleave', () => vp.classList.remove('drop-target'));
    vp.addEventListener('drop', async e => {
      vp.classList.remove('drop-target');
      const type = e.dataTransfer?.getData('application/x-wirescape-module');
      if (!type) return;
      e.preventDefault();
      await this.addModuleAt(type, e.clientX, e.clientY);
    });
  }

  private openQuickAdd(
    world: { x: number; y: number },
    need: { direction: PortDirection; kind: string } | null,
    then?: (id: number) => void,
  ): void {
    if (this.documentBusy) return;
    const epoch = this.viewEpoch;
    const client = this.canvas.viewport.toClient(world.x, world.y);
    this.quick.open({
      at: client,
      need,
      choose: async type => {
        if (this.documentBusy || this.viewEpoch !== epoch) return;
        const id = await this.addModuleAt(type, client.x, client.y);
        if (id !== null && then) {
          requestAnimationFrame(() => {
            if (!this.documentBusy && this.viewEpoch === epoch) { then(id); this.canvas.invalidateAnchors(); }
          });
        }
      },
      cancel: () => { /* nothing was added */ },
    });
  }

  // ---- selection & editing ----------------------------------------------

  private onSelectionChange(s: Selection): void {
    this.root.dataset.selection = s.kind;
    this.selectionBar.update(s);
  }

  private hasClipboard(): boolean {
    if (this.clip) return true;
    try { return !!localStorage.getItem(CLIPBOARD_KEY); } catch { return false; }
  }

  /** A finger held on blank canvas: what has no selection to hang a button on. */
  private blankMenu(world: { x: number; y: number }): [string, () => void][] {
    const items: [string, () => void][] = [['Add module…', () => this.openQuickAdd(world, null)]];
    if (this.hasClipboard()) items.push(['Paste', () => this.paste(world)]);
    if (this.doc.modules.size) items.push(['Select all', () => this.canvas.selectAll()]);
    return items;
  }

  private removeMappingFromCanvas(c: Connection): boolean {
    if (!deriveMappings(this.doc.toJSON(), this.registry).some(m => connKey(m.connection) === connKey(c))) return false;
    void this.removeMapping(c).then(() => {
      const selected = this.canvas.currentSelection;
      if (selected.kind === 'cable' && connKey(selected.c) === connKey(c)) this.canvas.select({ kind: 'none' });
      this.toasts.show('Mapping removed.');
    }).catch(err => {
      this.toasts.show(err instanceof Error ? err.message : 'Mapping removal refused.', 'error');
      this.canvas.shake(c.to.module);
    });
    return true;
  }

  /** Remove one modulation, whatever its source. A macro, CC or OSC row leaves the value where it was. */
  private removeModulation(c: Connection): void {
    if (this.documentBusy || this.removeMappingFromCanvas(c)) return;
    this.doc.disconnect(c);
    try { this.editEngine().disconnect(c); this.trackRollback(() => this.doc.connect(c)); }
    catch { /* optimistic, as for any cable */ }
    this.toasts.show('Mapping removed.');
  }

  /** Turn one modulation around. A sweep of the whole range swaps its ends; anything else changes sign around the knob. */
  private flipMapping(c: Connection): void {
    const m = deriveMappings(this.doc.view(), this.registry).find(x => connKey(x.connection) === connKey(c));
    if (m && replacesKnob(m)) void this.editMappingRange(c, 'min', m.max).catch(err =>
      this.toasts.show(err instanceof Error ? err.message : 'Mapping edit refused.', 'error'));
    else {
      const amount = this.doc.connections.find(x => connKey(x) === connKey(c))?.amount ?? 0;
      this.commitModAmount(c, -amount, true);
    }
  }

  private deleteSelection(): void {
    if (this.documentBusy) return;
    const s = this.canvas.currentSelection;
    if (s.kind === 'cable') {
      if (this.removeMappingFromCanvas(s.c)) return;
      this.doc.disconnect(s.c);
      try { this.editEngine().disconnect(s.c); this.trackRollback(() => this.doc.connect(s.c)); }
      catch { /* ignore */ }
      this.canvas.select({ kind: 'none' });
      this.toasts.show('Cable removed.');
    } else if (s.kind === 'modules') {
      const ids = new Set(s.ids);
      if (deriveMappings(this.doc.toJSON(), this.registry).some(m =>
          ids.has(m.connection.from.module) || ids.has(m.connection.to.module))) {
        void this.deleteMappedModules([...ids]).catch(err =>
          this.toasts.show(err instanceof Error ? err.message : 'Mapping deletion refused.', 'error'));
        return;
      }
      for (const id of s.ids) {
        const m = this.doc.modules.get(id);
        if (!m) continue;
        const original = structuredClone(m);
        const pos = this.doc.position(id), label = this.doc.label(id);
        const cables = this.doc.connections.filter(c => c.from.module === id || c.to.module === id).map(c => structuredClone(c));
        this.doc.removeModule(id);
        this.editEngine().removeModule(id);
        this.trackRollback(() => {
          this.doc.addModule(original.module, original.parameters ?? {}, pos[0], pos[1], id);
          Object.assign(this.doc.modules.get(id)!, original);
          if (label) this.doc.setLabel(id, label);
          for (const c of cables) this.doc.connect(c);
        });
      }
      this.canvas.select({ kind: 'none' });
      this.toasts.show(`${s.ids.length} module${s.ids.length > 1 ? 's' : ''} deleted.`);
    }
  }

  private renameModule(id: number): void {
    if (this.documentBusy) return;
    const current = this.doc.label(id) ?? '';
    const next = window.prompt('Instance label (empty clears it)', current);
    if (next === null) return;
    this.doc.setLabel(id, next);
  }

  private renamePatch(): void {
    if (this.documentBusy) return;
    const next = window.prompt('Patch name', this.patchName);
    if (next === null) return;
    this.patchName = next.trim() || 'Untitled';
    this.nameEl.textContent = this.patchName;
    this.autosave(true);
  }

  /** TR3 (0008 decision 9). Live engine state, not an edit: never enters undo history. */
  private async setTransport(change: { bpm?: number; playing?: boolean }): Promise<void> {
    const send = this.engine.setTransport?.bind(this.engine);
    if (!send) return; // old engine: no capability, no command
    try { await send(change); }
    catch (err) {
      this.toasts.show(err instanceof EngineRefusal ? err.message : 'The engine refused the transport change.', 'error');
      return;
    }
    // The patch carries one transport (decision 1); persist what the engine accepted.
    const prev = this.lastStatus?.transport;
    this.doc.setTransportSetting({ bpm: change.bpm ?? prev?.bpm ?? 120, playing: change.playing ?? prev?.playing ?? true });
  }

  // ---- shortcuts --------------------------------------------------------

  private attachShortcuts(): void {
    window.addEventListener('keydown', e => {
      if (this.documentBusy) { e.preventDefault(); e.stopImmediatePropagation(); return; }
      if (isTyping() || this.settings.isOpen || this.shortcuts.isOpen) return;
      // Groove's focused step editor owns Delete/Backspace and its Undo/Redo.
      // A global delete would otherwise remove the selected module before it can
      // clear a step. Let other global shortcuts (Save, Open, etc.) work normally.
      const mod = e.ctrlKey || e.metaKey;
      if ((e.target as HTMLElement).closest('.groove-pane, [data-owns-keys]') &&
          (e.key === 'Delete' || e.key === 'Backspace' || (mod && e.key.toLowerCase() === 'z'))) return;
      if (mod && e.key.toLowerCase() === 's') { e.preventDefault(); void this.savePatchFile(); return; }
      if (mod && e.key.toLowerCase() === 'o') { e.preventDefault(); void this.openPatchFile(); return; }
      if (mod && e.key.toLowerCase() === 'a') { e.preventDefault(); this.canvas.selectAll(); return; }
      if (mod && e.key.toLowerCase() === 'z') { e.preventDefault(); if (e.shiftKey) this.redo(); else this.undo(); return; }
      if (mod && e.key.toLowerCase() === 'y') { e.preventDefault(); this.redo(); return; }
      if (mod && e.key.toLowerCase() === 'c') { e.preventDefault(); this.copy(); return; }
      if (mod && e.key.toLowerCase() === 'x') { e.preventDefault(); this.cut(); return; }
      if (mod && e.key.toLowerCase() === 'v') { e.preventDefault(); this.paste(); return; }
      if (mod && e.key.toLowerCase() === 'd') { e.preventDefault(); this.duplicate(); return; }
      if (mod && e.key.toLowerCase() === 'f') { e.preventDefault(); this.library.focusSearch(); return; }
      if (e.key === 'Delete' || e.key === 'Backspace') { e.preventDefault(); this.deleteSelection(); return; }
      if (e.key === 'Escape') { this.canvas.select({ kind: 'none' }); this.setLibraryOpen(false); return; }
      if (e.key === '?') { e.preventDefault(); this.shortcuts.open('Keyboard shortcuts'); return; }
      if (e.key === '`' || (e.shiftKey && e.key.toLowerCase() === 'd')) { e.preventDefault(); this.devPanel.toggle(); return; }
      if (e.key === '0' && mod) { e.preventDefault(); this.canvas.viewport.zoomTo(1); return; }
      if (e.key === '1' && mod) { e.preventDefault(); this.canvas.fit(); return; }
    }, true);
  }

  private buildShortcutSheet(): void {
    const rows: [string, string][] = [
      ['Drag a module header', 'Move it (moves the whole selection)'],
      ['Drag an output to an input', 'Patch a cable'],
      ['Drag an output onto a knob', 'Modulate that parameter'],
      ['Shift-drop on an input', 'Add alongside instead of replacing'],
      ['Drag from a connected input', 'Grab that cable’s end'],
      ['Drag empty canvas', 'Pan'],
      ['Shift-drag empty canvas', 'Box-select'],
      ['Shift-click a module', 'Add to the selection'],
      ['Wheel / pinch', 'Zoom on the pointer'],
      ['Double-click canvas', 'Quick-add search'],
      ['Double-click a knob', 'Reset to default'],
      ['Click a knob readout', 'Type a value'],
      ['A–L, W, E, T, Y, U, O, P', 'Play notes'],
      ['Z / X', 'Octave down / up'],
      ['Delete', 'Remove the selection'],
      ['Ctrl/Cmd + Z', 'Undo'],
      ['Ctrl/Cmd + Shift + Z, Ctrl + Y', 'Redo'],
      ['Ctrl/Cmd + C / X / V', 'Copy / cut / paste modules (also between patches)'],
      ['Ctrl/Cmd + D', 'Duplicate the selection'],
      ['Right-click an output', 'Map it to a parameter'],
      ['Ctrl/Cmd + A', 'Select all'],
      ['Ctrl/Cmd + S', 'Save the patch'],
      ['Ctrl/Cmd + O', 'Open a patch'],
      ['Ctrl/Cmd + F', 'Search the library'],
      ['Ctrl/Cmd + 0 / 1', 'Zoom 100% / fit'],
      ['?', 'This sheet'],
      ['`', 'Debug panel'],
    ];
    const list = el('div', 'shortcut-list');
    for (const [k, v] of rows) {
      const row = el('div', 'shortcut-row');
      row.append(el('kbd', '', k), el('span', '', v));
      list.append(row);
    }
    // Shown only in the touch profile (app.css): the same jobs, done with a finger.
    const touch = el('div', 'shortcut-list shortcut-touch');
    touch.dataset.testid = 'shortcut-touch';
    for (const [k, v] of [
      ['Double-tap empty canvas', 'Quick-add search'],
      ['Tap a module', 'Selection bar: duplicate, copy, paste, delete, select more'],
      ['Hold a port, knob or cable', 'Its menu: map, MIDI Learn, label, remove'],
      ['Hold empty canvas', 'Add module, paste, select all'],
      ['Double-tap a knob, fader or number', 'Reset to default'],
      ['Double-tap a module title', 'Rename'],
      ['Drop on a used input', 'Replaces the cable; “keep both” puts the old one back'],
      ['Two fingers', 'Pan and zoom'],
    ] as [string, string][]) {
      const row = el('div', 'shortcut-row');
      row.append(el('kbd', '', k), el('span', '', v));
      touch.append(row);
    }
    this.shortcuts.body.append(touch, list);
  }

  // ---- settings ---------------------------------------------------------

  private openSettings(): void {
    const engine: EngineClient = this.engine;
    this.settings.body.replaceChildren();
    const b = this.settings.body;
    let stopMonitor: (() => void) | undefined;
    let stopMidiRefusal: (() => void) | undefined;
    let stopChannels: (() => void) | undefined;
    let stopLevel: (() => void) | undefined;

    b.append(el('h3', 'settings-group', 'Audio'));
    const audioFields = el('div', 'settings-audio');
    b.append(audioFields);
    if (engine.setOutputGain) {
      // Capability outputGain (workshop): the live device output level. 0 dB is the standard level (digital
      // full scale reaches the interface at 0 dBFS); the engine ramps to a new value and soft-limits.
      const wrap = el('div', 'settings-level');
      const slider = document.createElement('input');
      slider.type = 'range'; slider.min = '-40'; slider.max = '12'; slider.step = '0.5';
      slider.dataset.testid = 'audio-level';
      slider.setAttribute('aria-label', 'Output level');
      const readout = el('span', 'muted');
      readout.dataset.testid = 'audio-level-db';
      const reset = el('button', 'action', '0 dB') as HTMLButtonElement;
      reset.type = 'button';
      reset.dataset.testid = 'audio-level-reset';
      const fmt = (db: number) => `${db > 0 ? '+' : db < 0 ? '\u2212' : ''}${Math.abs(db).toFixed(1)} dB`;
      let last = this.lastStatus?.audio.outputGainDb ?? 0, timer: number | undefined;
      const send = (db: number) => {
        readout.textContent = fmt(db);
        if (timer !== undefined) return; // at most ~20 sends a second while dragging; 'change' sends the last
        timer = window.setTimeout(() => { timer = undefined; }, 50);
        if (db !== last) { last = db; engine.setOutputGain?.(db); }
      };
      const commit = (db: number) => { readout.textContent = fmt(db); if (db !== last) { last = db; engine.setOutputGain?.(db); } };
      const paint = () => {
        const db = this.lastStatus?.audio.outputGainDb ?? 0;
        if (document.activeElement !== slider) { slider.value = String(db); last = db; readout.textContent = fmt(db); }
      };
      slider.addEventListener('input', () => send(Number(slider.value)));
      slider.addEventListener('change', () => commit(Number(slider.value)));
      reset.addEventListener('click', () => { slider.value = '0'; commit(0); });
      wrap.append(slider, readout, reset);
      slider.value = String(last);
      readout.textContent = fmt(last);
      stopLevel = engine.onStatus(paint);
      b.append(field('Output level', wrap,
        '0 dB is the standard level. A soft limiter catches peaks instead of clipping'));
    }
    void engine.listAudioDevices().then(devices => {
      // The dialog may have been rebuilt while device enumeration was pending.
      if (!b.contains(audioFields)) return;
      const reported = this.lastStatus?.audio.unavailableDrivers;
      const unavailable = Array.isArray(reported) ? reported.filter(d =>
        d && typeof d.hostApi === 'string' && typeof d.name === 'string') : [];
      if (!devices.length && !unavailable.length && window.wirescape?.web) {
        // A browser offers no device list: it plays through the system's current output.
        const rate = this.lastStatus?.audio.sampleRate;
        const web = el('div', 'muted', `Browser audio${rate ? ` · ${(rate / 1000).toFixed(1)} kHz` : ''}. ` +
          'Sound plays through this device\'s current output; choose speakers or headphones in its sound settings.');
        web.dataset.testid = 'audio-web-output';
        audioFields.append(web);
        return;
      }
      if (!devices.length && !unavailable.length) {
        const missing = this.lastStatus?.audio.deviceId;
        const empty = el('div', 'muted', missing
          ? `Selected physical route ${this.lastStatus?.audio.deviceName ?? missing} is unavailable; no audio devices listed.`
          : 'No audio devices available.');
        empty.dataset.testid = 'audio-no-devices';
        audioFields.append(empty);
        return;
      }
      const currentId = this.lastStatus?.audio.deviceId ?? '';
      const routes = devices;
      // Group by the native host API, never by mutable PortAudio device index.
      const driverOf = (d: Device) => d.hostApi ?? d.backend
        ?? (d.id.includes('|') ? d.id.split('|')[0]! : 'Other');
      const drivers = [...new Set([...routes.map(driverOf), ...unavailable.map(d => d.hostApi)])];
      // A missing or duplicate remembered identity must not select the first device.
      const count = (id: string) => routes.filter(d => d.id === id).length;
      const usable = (d: Device) => count(d.id) === 1 && d.supported !== false;
      const details = (d: Device) => [
        d.backend ?? d.hostApi, d.outputChannels === undefined ? undefined : `${d.outputChannels} channels`,
      ].filter(Boolean).join(' · ');
      const current = routes.find(d => d.id === currentId && usable(d));
      const preferredDriver = drivers.includes(this.prefs.audioDriverType)
        ? this.prefs.audioDriverType : current ? driverOf(current) : drivers[0]!;
      const placeholder = currentId
        ? `Unavailable, ambiguous or unsupported: ${this.lastStatus?.audio.deviceName ?? currentId}`
        : 'Choose a physical output…';
      const route = el('div', 'muted', current
        ? `${this.lastStatus?.audio.state === 'running' ? 'Active' : 'Selected'} physical route: ${current.name}${details(current) ? ` (${details(current)})` : ''}`
        : `${placeholder}. Select an available output explicitly.`);
      route.dataset.testid = 'audio-route-status';
      audioFields.append(route);
      if (this.lastStatus?.audio.reason === 'rate-unsupported') {
        const hz = current?.defaultSampleRate;
        const message = el('div', 'muted', hz
          ? `This device only runs at ${hz / 1000} kHz in shared mode.`
          : 'This device does not support the requested sample rate. Choose a supported rate.');
        message.dataset.testid = 'audio-rate-reason';
        audioFields.append(message);
      }
      const rates = select([], '', v => engine.setSampleRate?.(Number(v)));
      rates.dataset.testid = 'audio-rate';
      const refreshRates = (deviceId: string) => {
        const dev = routes.find(d => d.id === deviceId && usable(d));
        // Unknown rates are unknown, not proof that 48 kHz is supported.
        rates.replaceChildren(...(dev?.sampleRates ?? []).map(n => {
          const option = document.createElement('option');
          option.value = String(n); option.textContent = `${(n / 1000).toFixed(1)} kHz`;
          return option;
        }));
        const actual = String(this.lastStatus?.audio.sampleRate ?? '');
        rates.value = actual;
        // Never issue a rate-change command merely by opening Settings.
        rates.disabled = !dev || rates.options.length === 0;
      };
      let buffer: HTMLSelectElement | undefined;
      // Set once the channel-count control exists; re-clamps its choices to the chosen device.
      let refreshChannels: ((deviceId: string) => void) | undefined;
      const label = (d: Device) => {
        const repeated = routes.filter(o => o.name === d.name).length > 1;
        const ordinal = /#(\d+)$/.exec(d.id)?.[1];
        const identity = repeated ? ` — ${d.hostApi ?? d.backend ?? 'audio'}${ordinal ? ` ${ordinal}` : ''}` : '';
        return `${d.name}${identity}${details(d) ? ` · ${details(d)}` : ''}${d.supported === false ? ` — unavailable: ${d.unsupportedReason ?? 'unsupported'}` : ''}`;
      };
      const driver = select(drivers.map(name => ({ value: name, label: name })),
        preferredDriver, name => {
          // Changing driver type only filters choices. Never silently switch audio output.
          this.setPref({ audioDriverType: name });
          refreshDevices();
        });
      driver.dataset.testid = 'audio-driver-type';
      audioFields.append(field('Driver type', driver,
        'ASIO lists installed drivers, not headphones. Select outputs inside ASIO4ALL/FlexASIO; '
        + 'FlexASIO requires a separate installation. For direct Windows outputs use WASAPI.'));
      const sel = select([], '', v => {
        const chosen = routes.find(d => d.id === v && driverOf(d) === driver.value && usable(d));
        if (!chosen) return;
        engine.selectAudioDevice(v);
        route.textContent = `Requested physical route: ${chosen.name} (awaiting engine status)`;
        if (engine.setSampleRate) refreshRates(v);
        if (buffer) buffer.disabled = false;
        refreshChannels?.(v);
      });
      const refreshDevices = () => {
        const visible = routes.filter(d => driverOf(d) === driver.value);
        const active = visible.find(d => d.id === currentId && usable(d));
        const choices = [
          ...visible.map(d => ({ value: d.id, label: label(d), disabled: false })),
          ...unavailable.filter(d => d.hostApi === driver.value).map((d, i) => ({
            value: `unavailable:${i}`,
            label: `${d.name}: installed, but failed to start${d.detail ? ` — ${d.detail}` : ''}`,
            disabled: true,
          })),
        ];
        if (!active) choices.unshift({ value: '', label: 'Choose an output device…', disabled: false });
        sel.replaceChildren(...choices.map(choice => {
          const option = document.createElement('option');
          option.value = choice.value;
          option.textContent = choice.label;
          option.disabled = choice.disabled
            || (!!choice.value && !visible.some(d => d.id === choice.value && usable(d)));
          return option;
        }));
        sel.value = active?.id ?? '';
        // Keep the current engine route visible even when inspecting another driver.
        if (current && driverOf(current) !== driver.value)
          route.textContent = `Current physical route: ${current.name} (${driverOf(current)}). Choose a ${driver.value} output to switch.`;
        else if (current)
          route.textContent = `${this.lastStatus?.audio.state === 'running' ? 'Active' : 'Selected'} physical route: ${current.name}${details(current) ? ` (${details(current)})` : ''}`;
        if (engine.setSampleRate) refreshRates(sel.value);
        if (buffer) buffer.disabled = !active;
        refreshChannels?.(sel.value);
      };
      sel.dataset.testid = 'audio-device';
      audioFields.append(field('Output device (not graph Output)', sel));
      if (unavailable.length) {
        const hint = el('div', 'muted', 'Close other audio apps using this driver, check its settings, then Refresh.');
        hint.dataset.testid = 'audio-unavailable-hint';
        const refresh = el('button', 'action', 'Refresh') as HTMLButtonElement;
        refresh.type = 'button';
        refresh.dataset.testid = 'audio-driver-refresh';
        refresh.addEventListener('click', () => { this.settings.close(); this.openSettings(); });
        audioFields.append(hint, refresh);
      }
      refreshDevices();
      if (engine.setSampleRate) {
        audioFields.append(field('Sample rate', rates));
      }
      if (engine.setBufferFrames) {
        buffer = select(
          [64, 128, 256, 512, 1024].map(n => ({ value: String(n), label: `${n} frames` })),
          String(this.lastStatus?.audio.bufferFrames ?? 256),
          v => engine.setBufferFrames?.(Number(v)),
        );
        buffer.disabled = !current || driverOf(current) !== driver.value;
        buffer.dataset.testid = 'audio-buffer';
        audioFields.append(field('Buffer size', buffer, 'Lower is tighter, and more likely to drop out'));
      }
      if (engine.setOutputChannels) {
        // Capability outputChannels: 2..the device's outputs (max 16). The engine clamps too and keeps the
        // request, so picking a smaller device only narrows the choices here; nothing is sent.
        const channels = select([], '', v => engine.setOutputChannels?.(Number(v)));
        channels.dataset.testid = 'audio-channels';
        const opened = el('div', 'muted');
        opened.dataset.testid = 'audio-channels-open';
        let deviceMax = 2;
        const paintOpened = () => {
          const n = this.lastStatus?.audio.outputChannels;
          opened.textContent = n === undefined ? 'No device channels open' : `${n} device channel${n === 1 ? '' : 's'} open`;
          if (n !== undefined && document.activeElement !== channels) channels.value = String(Math.min(n, deviceMax));
        };
        refreshChannels = (deviceId: string) => {
          const dev = routes.find(d => d.id === deviceId && usable(d));
          // Unknown outputs: offer the full range and let the engine clamp.
          deviceMax = Math.min(16, Math.max(2, dev?.outputChannels ?? 16));
          const keep = Number(channels.value) || this.lastStatus?.audio.outputChannels || 2;
          channels.replaceChildren(...Array.from({ length: deviceMax - 1 }, (_, i) => {
            const option = document.createElement('option');
            option.value = String(i + 2); option.textContent = `${i + 2} channels`;
            return option;
          }));
          channels.value = String(Math.min(keep, deviceMax));
          channels.disabled = !dev;
          paintOpened();
        };
        refreshChannels(sel.value);
        stopChannels = engine.onStatus(paintOpened);
        audioFields.append(field('Output channels', channels,
          'How many device outputs to open. Multi Out and Output route to any open channel'), opened);
      }
    }).catch(() => {
      if (b.contains(audioFields)) audioFields.textContent = 'Audio devices could not be listed.';
    });

    b.append(el('h3', 'settings-group', 'MIDI'));
    const midiFields = el('div', 'settings-midi');
    b.append(midiFields);
    const computerKeys = switchButton(this.prefs.computerKeyboardPlays,
      on => this.setPref({ computerKeyboardPlays: on }));
    computerKeys.dataset.testid = 'computer-keyboard-plays';
    b.append(field('Computer keyboard plays', computerKeys,
      'A/W/S… plays notes in patches with a Keyboard module. MIDI inputs use their own device switches.'));
    // #769: never leave the MIDI section silently empty while waiting or after a failure.
    const midiLoading = el('div', 'muted', 'Listing MIDI devices…');
    midiLoading.dataset.testid = 'midi-loading';
    midiFields.append(midiLoading);
    const listMidi = () => void engine.listMidiDevices().then(devices => {
      if (!b.contains(midiFields)) return;
      midiLoading.remove();
      if (!devices.length) {
        const empty = el('div', 'muted', 'No MIDI devices available.');
        empty.dataset.testid = 'midi-no-devices';
        midiFields.append(empty);
        return;
      }
      const selected = select(devices.map(d => ({ value: d.id, label: d.name })),
        devices[0]!.id, () => refreshToggle());
      selected.dataset.testid = 'midi-device';
      const toggleSlot = el('div', 'settings-midi-toggle');
      const refreshToggle = () => {
        const d = devices.find(device => device.id === selected.value)!;
        const enabled = switchButton(d.enabled !== false, on => {
          engine.setMidiEnabled(d.id, on);
          d.enabled = on;
        });
        enabled.dataset.testid = 'midi-enabled';
        toggleSlot.replaceChildren(enabled);
      };
      midiFields.append(field('Input device', selected), field('Enabled', toggleSlot));
      refreshToggle();
      // A refused native switch must restore the authoritative applied state,
      // not leave switchButton's optimistic aria-pressed value on screen.
      stopMidiRefusal = engine.onRefusal?.(r => {
        if (r.type !== 'setMidiEnabled' || !b.isConnected) return;
        void engine.listMidiDevices().then(applied => {
          if (!b.isConnected) return;
          for (const d of devices) {
            const actual = applied.find(a => a.id === d.id);
            if (actual) d.enabled = actual.enabled;
          }
          refreshToggle();
        }).catch(() => {
          if (b.isConnected) this.toasts.show('MIDI device state could not be checked.', 'error');
        });
      });
    }).catch(() => {
      if (b.contains(midiFields)) midiFields.textContent = 'MIDI devices could not be listed.';
    });
    // Web demo: the browser asks for MIDI access only after this click (Chrome, Edge, Firefox; Safari has no Web MIDI).
    const webMidi = window.wirescape?.webMidi;
    if (webMidi && webMidi.state !== 'granted') {
      midiLoading.remove();
      const note = el('div', 'muted', webMidi.state === 'unsupported'
        ? 'This browser has no Web MIDI. Use Chrome, Edge or Firefox on a computer to play from a MIDI keyboard or controller.'
        : webMidi.state === 'denied'
          ? 'MIDI access was blocked. Allow MIDI for this site in the browser, then try again.'
          : 'Play from a MIDI keyboard or controller. The browser asks for permission first (Firefox asks to add a small site-permission add-on).');
      note.dataset.testid = 'web-midi-note';
      midiFields.append(note);
      if (webMidi.state !== 'unsupported') {
        const connect = el('button', 'action', 'Connect MIDI') as HTMLButtonElement;
        connect.type = 'button';
        connect.dataset.testid = 'web-midi-connect';
        connect.addEventListener('click', () => {
          connect.disabled = true;
          void webMidi.connect().then(() => {
            if (!b.contains(midiFields)) return;
            if (webMidi.state !== 'granted') {
              connect.disabled = false;
              note.textContent = 'MIDI access was blocked. Allow MIDI for this site in the browser, then try again.';
              return;
            }
            midiFields.replaceChildren(midiLoading);
            listMidi();
          });
        });
        midiFields.append(connect);
      }
    } else listMidi();

    const osc = this.lastStatus?.osc;
    if (osc && engine.setOsc) {
      b.append(el('h3', 'settings-group', 'OSC'));
      const on = switchButton(osc.enabled, v => engine.setOsc!({ enabled: v }));
      on.dataset.testid = 'osc-enabled';
      b.append(field('OSC server', on, 'Lets other apps change parameters by message'));
      const port = el('input', 'input-text') as HTMLInputElement;
      port.type = 'number'; port.min = '1024'; port.max = '65535'; port.value = String(osc.port);
      port.dataset.testid = 'osc-port';
      port.addEventListener('change', () => {
        try { engine.setOsc!({ port: Number(port.value) }); }
        catch (err) {
          this.toasts.show(err instanceof EngineRefusal ? err.message : 'That port was refused.', 'error');
          port.value = String(this.lastStatus?.osc?.port ?? 9000);
        }
      });
      b.append(field('Port', port));
      const net = switchButton(!!osc.allowNetwork, v => engine.setOsc!({ allowNetwork: v }));
      net.dataset.testid = 'osc-network';
      b.append(field('Allow network', net, 'Off: this computer only. On: any device on your network can control the patch'));
      const mon = el('div', 'osc-monitor');
      mon.dataset.testid = 'osc-monitor';
      const paint = () => {
        const r = this.lastStatus?.osc?.recent ?? [];
        mon.replaceChildren(...(r.length
          ? r.map(m => el('div', 'osc-line', `${m.address}  ${m.args.join(' ')}`))
          : [el('div', 'osc-line muted', this.lastStatus?.osc?.enabled ? 'Waiting for messages…' : 'OSC is off')]));
      };
      paint();
      stopMonitor = engine.onStatus(paint);
      b.append(field('Recent messages', mon));
    }

    b.append(el('h3', 'settings-group', 'Interface'));
    b.append(field('Motion', switchButton(this.prefs.motion, v => this.setPref({ motion: v })),
      'Pauses signal-driven animation'));
    b.append(field('Performance profile', select(
      [{ value: 'normal', label: 'Normal' }, { value: 'pi', label: 'Raspberry Pi' }],
      this.prefs.profile, v => this.setPref({ profile: v as Preferences['profile'] }),
    ), 'Pi lowers telemetry drawing to 30 Hz and drops shadows'));
    const auto = switchButton(this.prefs.autoProfile, v => this.setPref({ autoProfile: v }));
    auto.dataset.testid = 'auto-profile';
    b.append(field('Switch to Pi when slow', auto, 'Turns the Pi profile on if frames stay under 40 fps for 5 s'));
    b.append(field('Hit areas', select(
      [{ value: 'mouse', label: 'Mouse and keyboard' }, { value: 'touch', label: 'Touch' }],
      this.prefs.hit, v => this.setPref({ hit: v as Preferences['hit'] }),
    ), 'Touch enlarges ports and knobs'));
    b.append(field('UI scale', select(
      [0.9, 1, 1.1, 1.25].map(n => ({ value: String(n), label: `${Math.round(n * 100)}%` })),
      String(this.prefs.uiScale), v => this.setPref({ uiScale: Number(v) }),
    )));
    b.append(field('Theme', select(
      [{ value: 'light', label: 'Light' }, { value: 'dark', label: 'Dark (unfinished)' }],
      this.prefs.theme, v => this.setPref({ theme: v as Preferences['theme'] }),
    ), 'Dark is wired but not designed yet'));
    b.append(field('Port labels', switchButton(this.prefs.showPortLabels, v => this.setPref({ showPortLabels: v }))));

    b.append(el('h3', 'settings-group', 'About'));
    const about = el('div', 'about');
    const upd = el('button', 'action', 'Check for updates') as HTMLButtonElement;
    upd.type = 'button';
    upd.dataset.testid = 'check-updates';
    const updOut = el('div', 'muted');
    updOut.dataset.testid = 'update-status';
    upd.addEventListener('click', () => this.checkForUpdates(upd, updOut));
    about.append(
      el('div', '', `Wirescape Studio prototype · ${__APP_VERSION__}`),
      el('div', 'muted', `Build ${__BUILD__} · ${navigator.hardwareConcurrency ?? '?'} cores · profile ${this.prefs.profile}`),
      el('div', 'muted', this.engine instanceof RealEngine
        ? window.wirescape?.web
          ? 'WebAssembly audio engine running in an AudioWorklet. No hardware MIDI or OSC.'
          : 'Native engine via the isolated preload bridge.'
        : 'Simulated engine. No audio or hardware MIDI.'),
      upd, updOut,
    );
    b.append(about);

    const debug = el('button', 'action', 'Open the debug panel') as HTMLButtonElement;
    debug.type = 'button';
    debug.dataset.testid = 'open-debug';
    debug.addEventListener('click', () => { this.settings.close(); this.devPanel.toggle(true); });
    b.append(debug);

    this.settings.open('Settings', () => { stopMonitor?.(); stopMidiRefusal?.(); stopChannels?.(); stopLevel?.(); });
  }

  private setPref(patch: Partial<Preferences>): void {
    const hitChanged = patch.hit !== undefined && patch.hit !== this.prefs.hit;
    this.prefs = { ...this.prefs, ...patch };
    applyPrefs(this.prefs);
    savePrefs(this.prefs);
    this.keyboard.setEnabled(this.prefs.computerKeyboardPlays);
    CanvasPane.setZoom(this.canvas.viewport.view.s, true);
    this.ticker.throttleHz = this.prefs.profile === 'pi' ? 30 : 0;
    // Hit areas change the geometry the layout is derived from, so every
    // card has to be rebuilt rather than just re-measured.
    if (hitChanged) this.canvas.rebuild();
    requestAnimationFrame(() => this.canvas.invalidateAnchors());
  }


  private async loadBundledPatch(patch: PatchV2, name: string): Promise<void> {
    if (this.documentBusy) return;
    const request = ++this.readEpoch, view = this.viewEpoch;
    this.bundledPatch = true;
    try { await window.wirescape?.openPatch({ library: 'reset' }); }
    catch { /* Save As below protects the previous native target if reset fails. */ }
    if (this.documentBusy || request !== this.readEpoch || view !== this.viewEpoch) {
      this.bundledPatch = true; return;
    }
    const loading = this.loadPatch(patch, name, true);
    const loadedUi = this.doc.ui;
    await loading;
    // The wide, multi-row bundled graphs should open fully framed, not at 100%
    // on their first leftmost module. Imported user patches keep their saved view.
    requestAnimationFrame(() => {
      if (this.doc.ui === loadedUi) this.canvas.fit();
    });
  }

  private async openPatchBrowser(): Promise<void> {
    if (this.documentBusy) return;
    const body = this.patchBrowser.body;
    body.replaceChildren();
    const message = el('p', '', '');
    const choose = async (read: () => Promise<{ patch: PatchV2; name: string } | null>, bundled: boolean) => {
      if (this.documentBusy || (this.doc.dirty && !window.confirm('Discard unsaved edits and switch patches?'))) return;
      const request = ++this.readEpoch, view = this.viewEpoch;
      try {
        // A native read can adopt its save target before renderer validation.
        // Until this document loads successfully, plain Save must ask for a path.
        this.bundledPatch = true;
        const selected = await read();
        if (this.documentBusy || request !== this.readEpoch || view !== this.viewEpoch) {
          this.bundledPatch = true; return;
        }
        if (!selected) return;
        if (!Array.isArray(selected.patch.modules) || !Array.isArray(selected.patch.connections)) throw new Error('Invalid patch.');
        if (bundled) await this.loadBundledPatch(selected.patch, selected.name);
        else await this.loadPatch(selected.patch, selected.name, false);
        this.patchBrowser.close();
      } catch (e) { message.textContent = e instanceof Error ? e.message : 'Could not open patch.'; }
    };
    body.append(message, this.action('Export Player bundle…', () => {
      if (this.documentBusy) return;
      this.patchBrowser.close();
      showBundleExport(this.bundleExport, { title: this.patchName, patch: this.doc.toJSON() });
    }, 'open-bundle-export'), el('h3', 'settings-group', 'BUNDLED · READ ONLY'));
    const bundled = [...BUNDLED_STARTERS.map(s => ({ name: s.name, patch: s.patch() })),
      { name: 'Class demo · CHAOS', patch: demoChaos as unknown as PatchV2 },
      { name: 'Class demo · Subtractive', patch: demoSub as unknown as PatchV2 },
      { name: 'Class demo · Macro', patch: demoMacro as unknown as PatchV2 }];
    for (const [i, item] of bundled.filter(item => item.patch.modules.every(m => this.registry.has(m.module))).entries()) {
      const button = this.action(item.name + ' · read only', () => void choose(async () => item, true), `bundled-patch-${i}`);
      body.append(button);
    }
    body.append(el('h3', 'settings-group', 'SHARED PATCHES'));
    const shared = el('div');
    const sharedStatus = el('p', 'muted', 'Loading shared patches…');
    shared.append(sharedStatus);
    body.append(shared);
    void sharedPatches().then(entries => {
      if (!shared.isConnected) return;
      const available = entries.filter(e => e.patch.modules.every(m => this.registry.has(m.module)));
      sharedStatus.textContent = available.length ? '' : 'No shared patches for this engine.';
      for (const entry of available) shared.append(this.action(entry.name + ' · read only',
        () => void choose(async () => ({ name: entry.name, patch: structuredClone(entry.patch) }), true),
        'shared-patch-' + entry.id));
    }).catch(() => {
      if (shared.isConnected) sharedStatus.textContent = 'Shared patch library is unavailable.';
    });
    body.append(el('h3', 'settings-group', 'USER PATCHES'));
    const users = el('div');
    body.append(users);
    this.patchBrowser.open('Patch browser');
    if (!window.wirescape) { users.textContent = 'User patch folder is available in the desktop app.'; return; }
    try {
      const result = await window.wirescape.openPatch({ library: 'list' });
      if (!this.patchBrowser.isOpen) return;
      const names: unknown = result ? JSON.parse(result.text) : [];
      if (!Array.isArray(names) || names.length > 256 || names.some(n => typeof n !== 'string')) throw new Error('Invalid patch list.');
      if (!names.length) users.textContent = 'No user patches yet. Save a copy to add one.';
      for (const [i, name] of names.entries()) users.append(this.action(name, () => void choose(async () => {
        const file = await window.wirescape!.openPatch({ library: 'read', name });
        return file ? { name: file.name, patch: JSON.parse(file.text) as PatchV2 } : null;
      }, false), `user-patch-${i}`));
    } catch (e) { message.textContent = e instanceof Error ? e.message : 'Could not list patches.'; }
  }

  /** Native dialogs belong to Electron main; browser-only use keeps file input/export. */
  private async openPatchFile(): Promise<void> {
    // Native OPEN requested during an atomic Learn is queued, not performed
    // against a half-applied document (nor silently discarded).
    if (this.learnSettled) await this.learnSettled;
    if (this.documentBusy) return;
    if (!window.wirescape) { this.fileInput.click(); return; }
    const request = ++this.readEpoch, view = this.viewEpoch;
    this.bundledPatch = true; // The native dialog can rebind before its result reaches this view.
    try {
      const file = await window.wirescape.openPatch();
      if (this.documentBusy || request !== this.readEpoch || view !== this.viewEpoch) {
        this.bundledPatch = true; return;
      }
      if (!file) return;
      const parsed = JSON.parse(file.text) as PatchV2;
      if (!Array.isArray(parsed.modules) || !Array.isArray(parsed.connections)) throw new Error('Invalid patch.');
      await this.loadPatch(parsed, file.name, false);
    } catch (e) {
      this.toasts.show(e instanceof Error ? e.message : 'Could not open patch.', 'error');
    }
  }

  private async savePatchFile(saveAs = false): Promise<void> {
    if (this.documentBusy) return;
    if (!window.wirescape) { this.exportPatch(); return; }
    const request = ++this.readEpoch, view = this.viewEpoch;
    try {
      const result = await window.wirescape.savePatch(JSON.stringify(this.withPresets(this.doc.toJSON()), null, 2), { saveAs: saveAs || this.bundledPatch || this.documentBusy });
      if (this.documentBusy || request !== this.readEpoch || view !== this.viewEpoch) {
        this.bundledPatch = true; return; // A late Save may bind main, never this different view.
      }
      if (!result) return;
      this.bundledPatch = false;
      this.patchName = result.name;
      this.nameEl.textContent = result.name;
      this.doc.markClean();
      this.refreshDirty();
      this.autosave(true);
      this.toasts.show('Patch saved.');
    } catch (e) {
      this.toasts.show(e instanceof Error ? e.message : 'Could not save patch.', 'error');
    }
  }

  /** Never recycle numeric IDs within a loaded document on the real sidecar. */
  private allocateId(): number {
    if (this.draftVisible || !(this.engine instanceof RealEngine)) return this.doc.nextId();
    this.maxModuleId = Math.max(this.maxModuleId, ...this.doc.modules.keys(), 0) + 1;
    return this.maxModuleId;
  }

  private trackRollback(undo: () => void): void {
    if (!this.draftVisible && this.engine instanceof RealEngine) this.engine.registerRollback(undo);
  }

  // ---- test hooks -------------------------------------------------------

  testApi() {
    return {
      state: () => this.doc.toJSON(),
      autosaveNow: () => this.autosave(true),
      clearAutosave: () => localStorage.removeItem(AUTOSAVE_KEY),
      patchName: () => this.patchName,
      load: (p: PatchV2, name?: string) => this.loadPatch(p, name),
      save: () => this.doc.toJSON(),
      saveWithPresets: () => this.withPresets(this.doc.toJSON()),
      doc: this.doc,
      canEdit: () => !this.documentBusy,
      engine: this.engine,
      newModuleTempoDefault: NEW_MODULE_TEMPO_DEFAULT,
      commitParam: (m: number, p: string, v: number, commit = true) => this.commitParam(m, p, v, commit),
      mappings: () => deriveMappings(this.doc.toJSON(), this.registry),
      editMappingRange: (c: Connection, end: 'min' | 'max', n: number) => this.editMappingRange(c, end, n),
      addMapping: (from: Endpoint, to: Endpoint) => this.addMapping(from, to),
      removeMapping: (c: Connection, observed?: number) => this.removeMapping(c, observed),
      commitOscConfig: (id: number, cfg: OscConfig, type: 'osc.in' | 'osc.out') => this.commitOscConfig(id, cfg, type),
      restoreSnapshot: (p: PatchV2) => this.restoreSnapshot(p),
      setMidiEndpoint: (id: number, endpoint: string, systemName?: string) => this.setMidiEndpoint(id, endpoint, systemName),
      ticker: this.ticker,
      canvas: this.canvas,
      registry: this.registry,
      modulePresets: MODULE_PRESETS, // Test hook for malformed preset metadata.
      starters: this.selectableStarters,
      setPref: (p: Partial<Preferences>) => this.setPref(p),
      zoomTo: (s: number) => this.canvas.viewport.zoomTo(s),
      fit: () => this.canvas.fit(),
      // For OSC, callers must await the acknowledged ID (or null on refusal).
      addModule: (type: string) => this.addModuleCentred(type),
      connect: (c: Connection) => {
        if (this.documentBusy) return;
        this.doc.connect(c);
        try { this.editEngine().connect(c); this.trackRollback(() => this.doc.disconnect(c)); }
        catch (e) { this.doc.disconnect(c); throw e; }
      },
      deleteSelection: () => this.deleteSelection(),
      undo: () => this.undo(),
      redo: () => this.redo(),
      flushHistory: () => this.history.flush(),
      historyDepth: () => this.history.depth,
      copy: () => this.copy(),
      paste: () => this.paste(),
      duplicate: () => this.duplicate(),
      select: (s: Selection) => this.canvas.select(s),
      selection: () => this.canvas.currentSelection,
      engineObject: () => this.engine,
      noteOn: (n: number, v = 0.8) => this.engine.noteOn(n, v),
      noteOff: (n: number) => this.engine.noteOff(n),
      effective: (moduleId: number, paramId: string) => {
        const d = this.registry.get(this.doc.modules.get(moduleId)?.module ?? '');
        const p = d && findParam(d, paramId);
        return p ? this.doc.param(moduleId, paramId) ?? p.default : undefined;
      },
      fps: () => this.ticker.fps,
    };
  }
}

declare const __APP_VERSION__: string;
declare const __BUILD__: string;
