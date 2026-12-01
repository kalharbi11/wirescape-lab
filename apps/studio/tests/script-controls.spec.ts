// SPDX-License-Identifier: GPL-3.0-only
// SC7 (0025 §4.3, §4.5): script controls and run state in the generic panel of a linked OSC In.
import { test, expect, type Page } from '@playwright/test';
import { boot, settle } from './helpers';
import { mockBridge } from './mock-bridge/bridge';

type Row = Record<string, unknown>;
const freeRows = () => Array.from({ length: 8 }, (_, i) => ({
  pattern: `/ws/knob/${i + 1}`, argument: 0, kind: 'cv', input_min: 0, input_max: 1,
  output_min: 0, output_max: 1, smoothing_ms: 5, timeout_ms: 0, stale: 'hold', enabled: false }));
const CONTROLS = [
  { id: 'density', type: 'knob', label: 'Density', min: 0, max: 1, default: 0.5 },
  { id: 'level', type: 'slider', label: 'Level', min: 0, max: 10, default: 5 },
  { id: 'on', type: 'toggle', label: 'On', default: false },
  { id: 'fire', type: 'button', label: 'Fire', default: false },
  { id: 'count', type: 'number', label: 'Count', min: 0, max: 100, step: 1, default: 4 },
  { id: 'mode', type: 'dropdown', label: 'Mode', choices: ['a', 'b', 'c'], default: 'a' },
  { id: 'title', type: 'label', label: 'Hello' },
  { id: 'name', type: 'text', label: 'Name', default: '' },
  { id: 'grid', type: 'notes', label: 'Grid', steps: 16, rows: 12, default: [] },
];
const doc = (controls: Row[]) => ({ ok: true, result: { format: 'wirescape.script', version: 1, name: 'gen', port: 9000,
  outputs: [], controls, oscIn: [{ port: 9000, rows: [] }] } });
const patch = (linked: boolean) => ({
  format: 'wirescape.native.patch' as const, version: 2 as const, modules: [
    { id: 1, module: 'osc.in', config: { port: 9000, lan: false }, data: { routes: { rows: freeRows() } } }],
  connections: [], ui: { positions: { '1': [48, 30] }, view: { x: 0, y: 0, zoom: 1 }, labels: {},
    ...(linked ? { scriptLinks: { '1': { script: 'gen.py', part: 0 } } } : {}) },
});
async function setup(page: Page, opts: { linked?: boolean; scripting?: boolean; controls?: Row[] } = {}) {
  await mockBridge(page, { applyGraph: true, scripting: opts.scripting !== false });
  await boot(page);
  await page.evaluate(([f, a]) => (window as any).__mockBridge.setPrintConfig(f, a), ['gen.py', doc(opts.controls ?? CONTROLS)] as const);
  await page.evaluate(p => window.__wirescapeTest.load(p, 'SC7'), patch(opts.linked !== false));
  await expect.poll(async () => (await page.evaluate(() => (window as any).__mockBridge.getGraph())).modules.length).toBe(1);
  await settle(page);
  await page.getByTestId('osc-edit-1').click();
  await expect(page.getByTestId('osc-editor')).toBeVisible();
  if (opts.linked !== false && opts.scripting !== false) { // Sync now reads print-config and carries its controls over
    await page.getByTestId('osc-script-sync').click();
    await expect(page.getByTestId('osc-script-status')).toHaveText('Synced from gen.py.');
  }
}
const sent = (page: Page, type: string) =>
  page.evaluate(t => (window as any).__mockBridge.sent.filter((m: any) => m.type === t && m.file === 'gen.py'), type);
const emit = (page: Page, m: Row) => page.evaluate(x => (window as any).__mockBridge.emitScript(x), m);

test('each drawn control type renders; text and notes say they are not drawn yet', async ({ page }, testInfo) => {
  await setup(page);
  await expect(page.getByTestId('knob-1-density')).toBeVisible();
  await expect(page.getByTestId('fader-1-level')).toBeVisible();
  await expect(page.getByTestId('toggle-1-on')).toBeVisible();
  await expect(page.getByTestId('script-button-fire')).toBeVisible();
  await expect(page.getByTestId('number-1-count')).toBeVisible();
  await expect(page.getByTestId('select-1-mode')).toBeVisible();
  await expect(page.getByTestId('script-control-title')).toContainText('Hello');
  await expect(page.getByTestId('script-undrawn-name')).toHaveText('Name: control type not drawn yet');
  await expect(page.getByTestId('script-undrawn-grid')).toHaveText('Grid: control type not drawn yet');
  await page.getByTestId('script-controls').screenshot({ path: testInfo.outputPath('script-controls.png') });
  await testInfo.attach('Script controls', { path: testInfo.outputPath('script-controls.png'), contentType: 'image/png' });
});

test('control changes send NDJSON with the script file; a button sends 1', async ({ page }) => {
  await setup(page);
  await page.getByTestId('fader-thumb-1-level').focus();
  await page.keyboard.press('End');
  await page.getByTestId('toggle-1-on').click();
  await page.getByTestId('select-1-mode').selectOption('2');
  await page.getByTestId('script-button-fire').click();
  await page.getByTestId('knob-1-density').getByRole('slider').focus();
  await page.keyboard.press('Home');
  await expect.poll(async () => (await sent(page, 'control')).length).toBe(5);
  const msgs = await sent(page, 'control');
  expect(msgs).toContainEqual({ type: 'control', file: 'gen.py', id: 'level', value: 10 });
  expect(msgs).toContainEqual({ type: 'control', file: 'gen.py', id: 'on', value: true });
  expect(msgs).toContainEqual({ type: 'control', file: 'gen.py', id: 'mode', value: 'c' });
  expect(msgs).toContainEqual({ type: 'control', file: 'gen.py', id: 'fire', value: 1 });
  expect(msgs).toContainEqual({ type: 'control', file: 'gen.py', id: 'density', value: 0 });
});

test('run state shows running, then stalled with heartbeat age; Start, Stop and Restart send', async ({ page }) => {
  await setup(page);
  await expect(page.getByTestId('script-state')).toHaveText('unknown · no heartbeat yet');
  expect(await sent(page, 'printConfig')).toHaveLength(1); // the section asks for nothing itself
  await emit(page, { type: 'state', file: 'gen.py', state: 'running', restarts: 0, controls: CONTROLS });
  await emit(page, { type: 'heartbeat', file: 'gen.py' });
  await expect(page.getByTestId('script-state')).toHaveText('running · last heartbeat 0 s ago');
  await emit(page, { type: 'state', file: 'gen.py', state: 'stalled', restarts: 0, controls: CONTROLS });
  await expect(page.getByTestId('script-state')).toContainText('stalled · last heartbeat');
  await emit(page, { type: 'state', file: 'other.py', state: 'stopped', restarts: 0, controls: [] });
  await expect(page.getByTestId('script-state')).toContainText('stalled');
  await page.getByTestId('script-stop').click();
  await page.getByTestId('script-start').click();
  await page.getByTestId('script-restart').click();
  const types = (await page.evaluate(() => (window as any).__mockBridge.sent.map((m: any) => m.type)))
    .filter((t: string) => ['start', 'stop', 'restart'].includes(t));
  expect(types).toEqual(['stop', 'start', 'restart']);
  expect(await sent(page, 'start')).toEqual([{ type: 'start', port: 9000, file: 'gen.py' }]);
});

test('an unlinked OSC In shows no script controls section', async ({ page }) => {
  await setup(page, { linked: false });
  await expect(page.getByTestId('osc-script-link-button')).toBeVisible();
  await expect(page.getByTestId('script-controls')).toHaveCount(0);
});

test('the browser build (no scripting API) shows no script controls section', async ({ page }) => {
  await setup(page, { scripting: false });
  await expect(page.getByTestId('script-controls')).toHaveCount(0);
});
