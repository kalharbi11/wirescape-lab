// SPDX-License-Identifier: GPL-3.0-only
import { el } from './dom';
import { Modal } from './Modal';
import { addOscPresetControls, draftNumber } from './oscPresets';
import type { RawReading } from './oscCapture';
import { syncFromScript, type ScriptLinkContext } from './scriptLink';
import { scriptControlsSection, tapPrintConfig } from './scriptControls';

/** The authored osc.in schema. Row ids are positional (row1 … row8). */
export interface OscRow {
  pattern: string; argument: number; kind: 'cv' | 'gate' | 'trigger';
  input_min: number; input_max: number; output_min: number; output_max: number;
  smoothing_ms: number; timeout_ms: number; stale: 'hold' | 'zero';
  /** Optional (#612): absent means enabled; writers emit it only when false. */
  enabled?: boolean;
  /** SC1: optional display-only label, up to 32 UTF-8 bytes. */
  label?: string;
}
export interface OscConfig { version?: number; port: number; lan: boolean; rows: OscRow[] }

const defaultRow = (n: number): OscRow => ({
  pattern: `/pico1/knob/${n}`, argument: 0, kind: 'cv',
  input_min: 0, input_max: 1, output_min: 0, output_max: 1,
  smoothing_ms: 5, timeout_ms: 1000, stale: 'hold',
});
export const picoDefaults = (): OscConfig =>
  ({ port: 9000, lan: false, rows: Array.from({ length: 8 }, (_, i) => defaultRow(i + 1)) });
/** New modules only: do not change the display or execution fallback of old patches. */
export const genericOscDefaults = (): OscConfig => ({ ...picoDefaults(),
  rows: Array.from({ length: 8 }, (_, i) => ({ ...defaultRow(i + 1),
    pattern: `/ws/knob/${i + 1}`, timeout_ms: 0 })) });

const object = (v: unknown): Record<string, unknown> =>
  v !== null && typeof v === 'object' && !Array.isArray(v) ? v as Record<string, unknown> : {};
const numericKeys = ['argument', 'input_min', 'input_max', 'output_min',
  'output_max', 'smoothing_ms', 'timeout_ms'] as const;
const rowKeys = ['pattern', 'kind', ...numericKeys, 'stale'] as const;

/** Display defaults for omitted rows, without rewriting the source patch on open. */
export function readOscConfig(raw: unknown): { config: OscConfig; unsupported: string[] } {
  const source = object(raw);
  const config = picoDefaults();
  if (source.version === 1) config.version = 1; // Preserve an explicitly authored v1.
  if (typeof source.port === 'number') config.port = source.port;
  if (typeof source.lan === 'boolean') config.lan = source.lan;
  if (Array.isArray(source.rows)) {
    source.rows.slice(0, 8).forEach((value, i) => {
      const row = object(value);
      const base = config.rows[i];
      for (const key of rowKeys) {
        if (key in row) (base as unknown as Record<string, unknown>)[key] = row[key];
      }
      if (row.enabled === false) base.enabled = false;
      if (typeof row.label === 'string') base.label = row.label;
    });
  }
  const unsupported = Object.keys(source).filter(k => !['version', 'port', 'lan', 'rows'].includes(k));
  if (Array.isArray(source.rows)) source.rows.forEach((v, i) => {
    for (const key of Object.keys(object(v))) if (key !== 'enabled' && key !== 'label' && !rowKeys.includes(key as typeof rowKeys[number]))
      unsupported.push(`rows[${i}].${key}`);
  });
  return { config, unsupported };
}

const outputMode = (row: Pick<OscRow, 'output_min' | 'output_max'>): string =>
  row.output_min === 0 && row.output_max === 1 ? 'unipolar' :
  row.output_min === -1 && row.output_max === 1 ? 'bipolar' : 'custom';

const choices = (items: { value: string; name: string }[], selected: string): HTMLSelectElement => {
  const control = el('select', 'input-select') as HTMLSelectElement;
  for (const { value, name } of items) {
    const option = document.createElement('option');
    option.value = value; option.textContent = name; control.append(option);
  }
  control.value = selected;
  return control;
};

/** Render an isolated draft; only Save mutates the patch and initiates a replan. */
export function showOscEditor(modal: Modal, raw: unknown,
  save: (value: OscConfig) => Promise<boolean>,
  readRaw: (row: Pick<OscRow, 'pattern' | 'argument' | 'enabled'>) => RawReading = () =>
    ({ reason: 'Patch OSC In messages → Monitor events to capture.' }),
  subscribe: (refresh: () => void) => () => void = () => () => {},
  scriptLink?: ScriptLinkContext): void {
  const { config, unsupported } = readOscConfig(raw);
  const authored = object(raw);
  const invalidVersion = 'version' in authored && authored.version !== 1;
  const body = modal.body;
  body.replaceChildren();
  const intro = el('p', 'osc-help',
    'OSC is UDP input. LAN requests still require the owner launcher --confirm-lan; this toggle alone never opens the network.');
  const warning = el('p', 'osc-warning');
  warning.dataset.testid = 'osc-unknown-warning';
  if (invalidVersion) warning.textContent = 'Unsupported OSC config version: the engine refuses this patch; its authored data is preserved.';
  else if (unsupported.length) warning.textContent = `ignored by this engine: ${unsupported.join(', ')}. Saving from this editor removes these unsupported config keys only.`;
  else warning.hidden = true;
  const port = el('input', 'input-number') as HTMLInputElement;
  port.type = 'number'; port.min = '1024'; port.max = '65535'; port.step = '1';
  port.value = String(config.port); port.dataset.testid = 'osc-editor-port';
  const lan = el('input') as HTMLInputElement;
  lan.type = 'checkbox'; lan.checked = config.lan; lan.dataset.testid = 'osc-editor-lan';
  const portRow = el('label', 'osc-field');
  portRow.append(el('span', '', 'UDP port'), port);
  const lanRow = el('label', 'osc-lan');
  lanRow.append(lan, el('span', '', 'Allow other devices on my network (LAN)'));
  const presets = el('div', 'osc-presets');
  presets.append(el('strong', '', 'Presets'));
  const rows = el('div', 'osc-rows');
  const errors = el('p', 'osc-error'); errors.dataset.testid = 'osc-editor-errors';
  errors.setAttribute('role', 'alert');
  type RowControls = Record<typeof rowKeys[number], HTMLInputElement | HTMLSelectElement> & {
    enabled: HTMLInputElement; label: HTMLInputElement; outputMode: HTMLSelectElement;
    refreshLayout: () => void; refreshRaw: () => void;
  };
  const fields: RowControls[] = [];
  let capturedRangeInvalid = false;
  const checkCapturedRanges = () => {
    if (!capturedRangeInvalid) return;
    const bad = fields.findIndex(c => {
      const min = c.input_min.value.trim(), max = c.input_max.value.trim();
      return !min || !max || !Number.isFinite(Number(min)) || !Number.isFinite(Number(max)) ||
        Math.fround(Number(max)) <= Math.fround(Number(min));
    });
    submit.disabled = bad >= 0;
    if (bad >= 0) errors.textContent = `row${bad + 1}: input max must exceed input min.`;
    else {
      capturedRangeInvalid = false;
      if (/^row\d+: input max must exceed input min\.$/.test(errors.textContent ?? '')) errors.textContent = '';
      fields.forEach(c => {
        c.input_min.removeAttribute('aria-invalid');
        c.input_max.removeAttribute('aria-invalid');
      });
    }
  };
  const activeCount = el('p', 'osc-active');
  activeCount.dataset.testid = 'osc-editor-active';
  const refreshActive = () => {
    activeCount.textContent = `${fields.filter(c => c.enabled.checked).length} of 8 rows active`;
  };

  const field = (label: string, control: HTMLInputElement | HTMLSelectElement): HTMLElement => {
    const holder = el('label', 'osc-field');
    holder.append(el('span', '', label), control);
    return holder;
  };
  for (let i = 0; i < 8; i++) {
    const row = config.rows[i];
    const group = el('fieldset', 'osc-row');
    const legend = el('legend', '', row.label || `row${i + 1}`);
    group.append(legend);
    const controls = {} as RowControls;
    const enabled = el('input') as HTMLInputElement;
    enabled.type = 'checkbox'; enabled.checked = row.enabled !== false;
    enabled.dataset.testid = `osc-row${i + 1}-enabled`;
    controls.enabled = enabled;
    const toggle = el('label', 'osc-lan');
    toggle.append(enabled, el('span', '', 'Listen (row on)'));
    const mark = () => {
      group.classList.toggle('osc-row-off', !enabled.checked);
      refreshActive(); refreshExample(); controls.refreshRaw();
    };
    enabled.addEventListener('change', mark);
    group.classList.toggle('osc-row-off', !enabled.checked);
    const pattern = el('input', 'input-text') as HTMLInputElement;
    pattern.type = 'text'; pattern.value = String(row.pattern); pattern.placeholder = `/pico1/knob/${i + 1}`;
    pattern.dataset.testid = `osc-row${i + 1}-pattern`;
    controls.pattern = pattern;
    const label = el('input', 'input-text') as HTMLInputElement;
    label.type = 'text'; label.value = row.label ?? ''; label.dataset.testid = `osc-row${i + 1}-label`;
    label.placeholder = `Row ${i + 1}`;
    label.addEventListener('input', () => { legend.textContent = label.value || `row${i + 1}`; });
    controls.label = label;
    controls.kind = choices([{ value: 'cv', name: 'CV' }, { value: 'gate', name: 'Gate' },
      { value: 'trigger', name: 'Trigger' }], row.kind);
    controls.kind.dataset.testid = `osc-row${i + 1}-kind`;
    controls.stale = choices([{ value: 'hold', name: 'Hold' }, { value: 'zero', name: 'Zero' }], row.stale);
    controls.stale.dataset.testid = `osc-row${i + 1}-stale`;
    for (const key of numericKeys) {
      const input = el('input', 'input-number') as HTMLInputElement;
      input.type = 'number'; input.step = key === 'argument' ? '1' : 'any';
      input.value = String(row[key]); input.dataset.testid = `osc-row${i + 1}-${key}`;
      controls[key] = input;
    }
    const range = el('div', 'osc-range');
    const out = el('div', 'osc-range-output');
    const mode = choices([
      { value: 'unipolar', name: 'Unipolar 0…1' },
      { value: 'bipolar', name: 'Bipolar −1…1' },
      { value: 'custom', name: 'Custom' },
    ], outputMode(row));
    mode.dataset.testid = `osc-row${i + 1}-output-mode`;
    controls.outputMode = mode;
    const modeField = field('Output', mode);
    const outputFields = el('div', 'osc-output-fields');
    outputFields.append(field('Output min', controls.output_min), field('Output max', controls.output_max));
    out.append(modeField, outputFields);
    const live = el('div', 'osc-range-capture');
    const raw = el('span', 'osc-raw', 'raw —');
    raw.dataset.testid = `osc-row${i + 1}-raw`;
    const reason = el('small', 'osc-capture-reason');
    reason.dataset.testid = `osc-row${i + 1}-capture-reason`;
    const setMax = el('button', 'btn', 'Set max') as HTMLButtonElement;
    const setMin = el('button', 'btn', 'Set min') as HTMLButtonElement;
    setMax.type = setMin.type = 'button';
    setMax.dataset.testid = `osc-row${i + 1}-set-max`;
    setMin.dataset.testid = `osc-row${i + 1}-set-min`;
    live.append(raw, setMax, setMin, reason);
    const preview = el('p', 'osc-range-preview');
    const advanced = el('details', 'osc-range-advanced') as HTMLDetailsElement;
    const summary = el('summary', '', 'Advanced');
    advanced.append(summary, field('Argument index (0–31)', controls.argument),
      field('Smoothing (ms)', controls.smoothing_ms),
      field('Timeout (ms; 0 disables)', controls.timeout_ms),
      field('On timeout', controls.stale));
    range.append(field('Raw min', controls.input_min), field('Raw max', controls.input_max),
      out, live, preview, advanced);
    const refreshPreview = () => {
      preview.textContent = `${controls.input_min.value} → ${controls.output_min.value}, ${controls.input_max.value} → ${controls.output_max.value} · outside is clamped · smoothed ${controls.smoothing_ms.value} ms`;
    };
    const captureRow = (): Pick<OscRow, 'pattern' | 'argument' | 'enabled'> => ({
      pattern: pattern.value, argument: Number(controls.argument.value),
      ...(enabled.checked ? {} : { enabled: false }),
    });
    controls.refreshRaw = () => {
      const reading = readRaw(captureRow());
      raw.textContent = reading.value === undefined ? 'raw —' : `raw ${reading.value}`;
      setMax.disabled = setMin.disabled = reading.value === undefined;
      reason.textContent = reading.reason ?? '';
      setMax.title = setMin.title = reading.reason ?? '';
    };
    const setFromMonitor = (control: HTMLInputElement | HTMLSelectElement) => {
      const reading = readRaw(captureRow());
      if (reading.value === undefined) { controls.refreshRaw(); return; }
      control.value = String(reading.value);
      refreshPreview();
      capturedRangeInvalid = true;
      checkCapturedRanges();
      controls.refreshRaw();
    };
    setMax.addEventListener('click', () => setFromMonitor(controls.input_max));
    setMin.addEventListener('click', () => setFromMonitor(controls.input_min));
    mode.addEventListener('change', () => {
      if (mode.value !== 'custom') {
        controls.output_min.value = mode.value === 'bipolar' ? '-1' : '0';
        controls.output_max.value = '1';
      }
      controls.refreshLayout();
    });
    controls.refreshLayout = () => {
      const isCv = controls.kind.value === 'cv';
      modeField.hidden = !isCv;
      outputFields.hidden = isCv && mode.value !== 'custom';
      live.hidden = preview.hidden = !isCv;
      advanced.open = !isCv;
      summary.hidden = !isCv;
      refreshPreview();
      controls.refreshRaw();
    };
    controls.kind.addEventListener('change', controls.refreshLayout);
    for (const control of [pattern, controls.argument, controls.input_min, controls.input_max,
      controls.output_min, controls.output_max, controls.smoothing_ms]) {
      control.addEventListener('input', () => {
        refreshPreview(); controls.refreshRaw();
        checkCapturedRanges();
      });
    }
    group.append(toggle, field('Label (optional)', label), field('Address pattern (* allowed)', pattern), field('Kind', controls.kind), range);
    controls.refreshLayout();
    fields.push(controls);
    rows.append(group);
  }

  const applyRows = (make: (i: number) => OscRow) => {
    if (scriptLink?.link) return; // linked rows change only through sync
    fields.forEach((controls, i) => {
      const next = make(i);
      for (const key of rowKeys) controls[key].value = String(next[key]);
      controls.label.value = next.label ?? '';
      controls.label.dispatchEvent(new Event('input'));
      controls.enabled.checked = next.enabled !== false;
      controls.enabled.closest('fieldset')?.classList.toggle('osc-row-off', next.enabled === false);
      controls.outputMode.value = outputMode(next);
      controls.refreshLayout();
      for (const key of numericKeys) controls[key].removeAttribute('aria-invalid');
    });
    refreshExample();
    refreshActive();
    capturedRangeInvalid = false;
    submit.disabled = false;
    errors.textContent = '';
  };
  let applying = false;
  const preset = (name: string, id: string, make: (i: number) => OscRow,
    resetConnection = false) => {
    const button = el('button', 'btn', name) as HTMLButtonElement;
    button.type = 'button'; button.dataset.testid = id;
    button.addEventListener('click', () => {
      if (applying) return;
      applyRows(make);
      if (resetConnection) {
        const defaults = picoDefaults();
        port.value = String(defaults.port);
        lan.checked = defaults.lan;
      }
      refreshExample();
      refreshActive();
      capturedRangeInvalid = false;
      submit.disabled = false;
      errors.textContent = '';
    });
    presets.append(button);
  };
  preset('Pico knobs 1–8', 'osc-preset-pico', i => defaultRow(i + 1));
  preset('TouchOSC faders /1/fader1–8', 'osc-preset-touchosc',
    i => ({ ...defaultRow(i + 1), pattern: `/1/fader${i + 1}` }));
  preset('Script (/ws/…)', 'osc-preset-script', i => {
    const base = defaultRow(i + 1);
    if (i === 0) return { ...base, pattern: '/ws/pitch/*', input_max: 127,
      output_min: -5, output_max: 67 / 12, smoothing_ms: 0, timeout_ms: 0 };
    if (i === 1) return { ...base, pattern: '/ws/trig/*', kind: 'trigger', smoothing_ms: 0 };
    if (i === 2) return { ...base, pattern: '/ws/gate/*', kind: 'gate', smoothing_ms: 0, timeout_ms: 2000, stale: 'zero' };
    if (i === 3) return { ...base, pattern: '/ws/vel/*', smoothing_ms: 0 };
    return { ...base, pattern: '/ws/cv/' + (i - 3) };
  });
  preset('Reset to Pico defaults', 'osc-preset-reset', i => defaultRow(i + 1), true);
  // Clear keeps every address so a row can be switched back on (#612).
  preset('Clear (all rows off)', 'osc-preset-clear', i => {
    const keep = {} as Record<string, string>;
    for (const key of rowKeys) keep[key] = fields[i][key].value;
    return { ...(keep as unknown as OscRow), ...(fields[i].label.value ? { label: fields[i].label.value } : {}), enabled: false };
  });

  const example = el('code', 'osc-example');
  example.dataset.testid = 'osc-send-example';
  const refreshExample = () => {
    const pattern = fields.find(c => c.enabled.checked && c.pattern.value.startsWith('/'))?.pattern.value ?? '/pico1/knob/1';
    const address = pattern.replaceAll('*', '1');
    example.textContent = `send ${address} 0.5 to 127.0.0.1:${port.value || '9000'} (UDP)`;
  };
  refreshExample();
  refreshActive();
  port.addEventListener('input', refreshExample);
  fields.forEach(c => c.pattern.addEventListener('input', refreshExample));
  const copy = el('button', 'btn', 'Copy example') as HTMLButtonElement;
  copy.type = 'button'; copy.dataset.testid = 'osc-copy-example';
  copy.addEventListener('click', () => {
    void navigator.clipboard?.writeText(example.textContent ?? '').catch(() => {
      errors.textContent = 'Clipboard unavailable. Select the example to copy it.';
    });
  });
  const help = el('section', 'osc-help');
  help.append(el('h3', '', 'How to send'), example, copy,
    el('p', '', 'Patch OSC In messages → Monitor events, move a control, then use Set max / Set min (or type its raw range).'));

  const actions = el('div', 'osc-actions');
  const cancel = el('button', 'btn', 'Cancel') as HTMLButtonElement;
  cancel.type = 'button'; cancel.addEventListener('click', () => modal.close());
  const submit = el('button', 'btn primary', 'Save and apply') as HTMLButtonElement;
  submit.type = 'button'; submit.dataset.testid = 'osc-editor-save';
  submit.addEventListener('click', async () => {
    errors.textContent = '';
    if (invalidVersion) {
      errors.textContent = 'Unsupported OSC config version; the authored patch is unchanged.'; return;
    }
    const n = Number(port.value);
    if (!port.value || !Number.isInteger(n) || n < 1024 || n > 65535) {
      errors.textContent = 'UDP port must be an integer from 1024 to 65535.'; return;
    }
    const next: OscConfig = { ...(config.version === 1 ? { version: 1 } : {}), port: n, lan: lan.checked, rows: [] };
    for (const [i, c] of fields.entries()) {
      const pattern = c.pattern.value;
      const label = c.label.value;
      if (new TextEncoder().encode(label).length > 32) {
        errors.textContent = `row${i + 1}: label must fit in 32 UTF-8 bytes.`; return;
      }
      if (!pattern.startsWith('/') || new TextEncoder().encode(pattern).length >= 256 || pattern.includes('\0')) {
        errors.textContent = `row${i + 1}: address must start with / and fit in 255 UTF-8 bytes.`; return;
      }
      const values = {} as Record<typeof numericKeys[number], number>;
      for (const key of numericKeys) {
        const input = c[key] as HTMLInputElement, value = Number(input.value);
        if (!input.value.trim() || !Number.isFinite(value) ||
            (key === 'argument' && (!Number.isInteger(value) || value < 0 || value > 31)) ||
            (key === 'smoothing_ms' && (value < 0 || value > 2000)) ||
            (key === 'timeout_ms' && (value < 0 || value > 3600000))) {
          errors.textContent = `row${i + 1}: invalid ${key.replaceAll('_', ' ')}.`;
          input.setAttribute('aria-invalid', 'true'); return;
        }
        input.removeAttribute('aria-invalid');
        values[key] = value;
      }
      if (Math.fround(values.input_max) <= Math.fround(values.input_min)) {
        errors.textContent = `row${i + 1}: input max must exceed input min.`; return;
      }
      next.rows.push({ pattern, kind: c.kind.value as OscRow['kind'],
        stale: c.stale.value as OscRow['stale'], ...values, ...(label ? { label } : {}), ...(c.enabled.checked ? {} : { enabled: false }) });
    }
    applying = true;
    submit.disabled = true;
    try {
      if (await save(next)) modal.close();
      else errors.textContent = 'Engine refused the OSC configuration; the previous patch is unchanged.';
    } catch (e) {
      errors.textContent = e instanceof Error ? e.message : 'Could not apply the OSC configuration.';
    } finally { applying = false; submit.disabled = false; }
  });
  addOscPresetControls(presets, 'osc.in', () => ({
    port: draftNumber(port),
    rows: fields.map(c => ({
      pattern: c.pattern.value, kind: c.kind.value, stale: c.stale.value,
      ...(c.label.value ? { label: c.label.value } : {}),
      ...Object.fromEntries(numericKeys.map(key => [key, draftNumber(c[key])])),
      ...(c.enabled.checked ? {} : { enabled: false }),
    })),
  }), next => {
    port.value = String(next.port);
    applyRows(i => next.rows[i]);
  }, errors, () => applying);
  actions.append(cancel, submit);
  const linkSection = scriptLink ? scriptLinkControls(scriptLink, config.rows) : null;
  if (scriptLink?.link) {
    // 0025 §4.4: linked rows are read-only; sync always overwrites them.
    rows.querySelectorAll('fieldset').forEach(group => { (group as HTMLFieldSetElement).disabled = true; });
    presets.querySelectorAll<HTMLButtonElement | HTMLSelectElement | HTMLInputElement>('button, select, input')
      .forEach(control => { control.disabled = true; });
  }
  // SC7: declared controls and run state, desktop only (needs the scripting API).
  const controlsSection = scriptLink?.link && scriptLink.scripting
    ? scriptControlsSection({ moduleId: scriptLink.moduleId, script: scriptLink.link.script,
      port: config.port, scripting: scriptLink.scripting })
    : null;
  body.append(intro, warning, ...(linkSection ? [linkSection] : []), ...(controlsSection ? [controlsSection.root] : []), portRow, lanRow, presets, activeCount, rows, errors, help, actions);
  const stopRaw = subscribe(() => { if (modal.isOpen) fields.forEach(c => c.refreshRaw()); });
  modal.open('OSC In · addresses and listening', () => { stopRaw(); controlsSection?.destroy(); });
}

/** SC6 (0025 §4.4): link, Sync now, overflow offer and unlink for one OSC In module. */
function scriptLinkControls(ctx: ScriptLinkContext, current: OscRow[]): HTMLElement {
  const section = el('section', 'osc-script-link');
  section.dataset.testid = 'osc-script-link';
  section.append(el('h3', '', 'Script link'));
  const status = el('p', 'osc-help'); status.dataset.testid = 'osc-script-status';
  status.setAttribute('role', 'status');
  const error = el('p', 'osc-error'); error.dataset.testid = 'osc-script-error';
  error.setAttribute('role', 'alert');
  const button = (label: string, id: string): HTMLButtonElement => {
    const b = el('button', 'btn', label) as HTMLButtonElement;
    b.type = 'button'; b.dataset.testid = id; return b;
  };
  const scripting = ctx.scripting, files = ctx.files;
  const buttons: HTMLButtonElement[] = [];
  let busy = false;
  const sync = async (link: { script: string; part: number }) => {
    if (busy || !scripting) return;
    busy = true; buttons.forEach(b => { b.disabled = true; });
    error.textContent = ''; status.textContent = `Syncing from ${link.script}…`;
    try {
      const result = await syncFromScript(tapPrintConfig(scripting), link, current, undefined, ctx.cabledRows);
      if (!result.ok) { status.textContent = ''; error.textContent = result.error; return; }
      if (!await ctx.apply(link, result.rows)) {
        status.textContent = ''; error.textContent = 'The engine refused the synced rows; the patch is unchanged.'; return;
      }
      ctx.reopen({ message: `Synced from ${link.script}.`, overflow: result.overflow });
    } finally { busy = false; buttons.forEach(b => { b.disabled = false; }); }
  };

  if (!scripting || !files) {
    const reason = el('p', 'osc-help', 'Script links need the desktop app: this build has no script runner.');
    reason.dataset.testid = 'osc-script-unavailable';
    section.append(reason);
    if (ctx.link) {
      const banner = el('p', 'osc-script-banner', `Linked to ${ctx.link.script} · part ${ctx.link.part}`);
      banner.dataset.testid = 'osc-script-banner';
      const unlink = button('Unlink', 'osc-script-unlink');
      unlink.addEventListener('click', () => void ctx.apply(null, null).then(ok => { if (ok) ctx.reopen({ message: 'Unlinked; rows kept.' }); }));
      section.append(banner, unlink);
    }
    return section;
  }

  if (ctx.link) {
    const link = ctx.link;
    const banner = el('p', 'osc-script-banner', `Linked to ${link.script} · part ${link.part}`);
    banner.dataset.testid = 'osc-script-banner';
    const syncNow = button('Sync now', 'osc-script-sync');
    const unlink = button('Unlink', 'osc-script-unlink');
    buttons.push(syncNow, unlink);
    syncNow.addEventListener('click', () => void sync(link));
    unlink.addEventListener('click', () => {
      if (busy) return;
      busy = true;
      void ctx.apply(null, null).then(ok => {
        busy = false;
        if (ok) ctx.reopen({ message: 'Unlinked; rows kept as they are and editable again.' });
        else error.textContent = 'Could not unlink right now; try again.';
      });
    });
    const row = el('div', 'osc-script-actions');
    row.append(syncNow, unlink);
    section.append(banner, row, el('p', 'osc-help', 'Linked rows are read-only; Sync overwrites them. Unlink to edit by hand.'));
    const overflow = ctx.notice?.overflow ?? [];
    if (overflow.length) {
      const offer = el('div', 'osc-script-overflow');
      offer.dataset.testid = 'osc-script-overflow';
      offer.setAttribute('role', 'alert');
      offer.append(el('p', '', `No free row for: ${overflow.join(', ')}. An OSC In has 8 rows; use poly rows or a second module.`));
      const another = button('Link one more OSC In', 'osc-script-link-another');
      buttons.push(another);
      another.addEventListener('click', () => {
        if (busy) return;
        busy = true; another.disabled = true;
        void ctx.linkAnother(link).finally(() => { busy = false; another.disabled = false; });
      });
      offer.append(another);
      section.append(offer);
    }
    if (ctx.notice?.syncNow) queueMicrotask(() => void sync(link));
  } else {
    const pick = el('select', 'input-select') as HTMLSelectElement;
    pick.dataset.testid = 'osc-script-file';
    pick.setAttribute('aria-label', 'Workspace script');
    const part = el('input', 'input-number') as HTMLInputElement;
    part.type = 'number'; part.min = '0'; part.step = '1'; part.value = '0';
    part.dataset.testid = 'osc-script-part';
    part.setAttribute('aria-label', 'OSC In part (0 = first 8 rows)');
    const linkButton = button('Link and sync', 'osc-script-link-button');
    linkButton.disabled = true;
    buttons.push(linkButton);
    void files.list().then(names => {
      pick.replaceChildren(...names.map(n => { const o = document.createElement('option'); o.value = n; o.textContent = n; return o; }));
      linkButton.disabled = !names.length;
      if (!names.length) status.textContent = 'No scripts in the workspace yet.';
    }, () => { error.textContent = 'Could not list workspace scripts.'; });
    linkButton.addEventListener('click', () => {
      const k = Number(part.value);
      if (!pick.value) { error.textContent = 'Pick a script first.'; return; }
      if (!Number.isInteger(k) || k < 0) { error.textContent = 'Part must be a whole number from 0.'; return; }
      void sync({ script: pick.value, part: k });
    });
    const row = el('div', 'osc-script-actions');
    const partField = el('label', 'osc-field');
    partField.append(el('span', '', 'Part (0 = first 8 rows)'), part);
    const fileField = el('label', 'osc-field');
    fileField.append(el('span', '', 'Script'), pick);
    row.append(fileField, partField, linkButton);
    section.append(row, el('p', 'osc-help', 'Linking overwrites matching rows from the script and makes them read-only.'));
  }
  if (ctx.notice?.message) status.textContent = ctx.notice.message;
  section.append(status, error);
  return section;
}
