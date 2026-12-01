// SPDX-License-Identifier: GPL-3.0-only
// SC6 part 2 (0025 §4.4): link, Sync now, overflow offer, read-only rows and unlink in the OSC In editor.
import { test, expect, type Page } from '@playwright/test';
import { boot, settle, state } from './helpers';
import { mockBridge } from './mock-bridge/bridge';
import { onScriptSaved, type ScriptingApi, type ScriptSaveTarget } from '../src/app/scriptLink';

type Row = Record<string, unknown>;
const decl = (label: string, extra: Row = {}): Row => ({
  label, pattern: `/ws/${label.toLowerCase().replaceAll(' ', '_')}`, argument: 0, kind: 'cv',
  input_min: 0, input_max: 1, output_min: 0, output_max: 1, smoothing_ms: 5, timeout_ms: 0, stale: 'hold', ...extra });
const doc = (...parts: Row[][]) => ({ format: 'wirescape.script', version: 1, name: 'gen', port: 9000,
  outputs: [], controls: [], oscIn: parts.map(rows => ({ port: 9000, rows })) });
// Rows the script may fill: unlabelled and switched off (0025 §4.4 "free").
const freeRows = () => Array.from({ length: 8 }, (_, i) => ({
  pattern: `/ws/knob/${i + 1}`, argument: 0, kind: 'cv', input_min: 0, input_max: 1,
  output_min: 0, output_max: 1, smoothing_ms: 5, timeout_ms: 0, stale: 'hold', enabled: false }));
const patch = (ui: Row = {}) => ({
  format: 'wirescape.native.patch' as const, version: 2 as const, modules: [
    { id: 1, module: 'osc.in', config: { port: 9000, lan: false }, data: { routes: { rows: freeRows() } } }],
  connections: [], ui: { positions: { '1': [48, 30] }, view: { x: 0, y: 0, zoom: 1 }, labels: {}, ...ui },
});
const setPrint = (page: Page, file: string, answer: unknown) =>
  page.evaluate(([f, a]) => (window as any).__mockBridge.setPrintConfig(f, a), [file, answer] as const);
const rowsOf = async (page: Page, id = 1): Promise<Row[]> =>
  (await state(page)).modules.find((m: Row) => m.id === id).data.routes.rows;

async function setup(page: Page, opts: { scripting?: boolean; ui?: Row } = {}) {
  await mockBridge(page, { applyGraph: true, scripting: opts.scripting !== false });
  await boot(page);
  await page.evaluate(p => window.__wirescapeTest.load(p, 'SC6'), patch(opts.ui));
  await expect.poll(async () => (await page.evaluate(() => (window as any).__mockBridge.getGraph())).modules.length).toBe(1);
  await settle(page);
}
async function open(page: Page, id = 1) {
  await page.getByTestId(`osc-edit-${id}`).click();
  await expect(page.getByTestId('osc-editor')).toBeVisible();
}
async function link(page: Page, file: string, part = 0) {
  await open(page);
  await expect(page.getByTestId('osc-script-link-button')).toBeEnabled();
  await page.getByTestId('osc-script-file').selectOption(file);
  await page.getByTestId('osc-script-part').fill(String(part));
  await page.getByTestId('osc-script-link-button').click();
  await expect(page.getByTestId('osc-script-banner')).toHaveText(`Linked to ${file} · part ${part}`);
}

test('link writes ui.scriptLinks and fills rows from printConfig, as one undo step', async ({ page }, testInfo) => {
  await setup(page);
  await setPrint(page, 'gen.py', { ok: true, result: doc([decl('Kick', { kind: 'trigger' }), decl('Filter')]) });
  const depth = await page.evaluate(() => window.__wirescapeTest.historyDepth().past);
  await link(page, 'gen.py');
  const saved = await state(page);
  expect(saved.ui.scriptLinks).toEqual({ '1': { script: 'gen.py', part: 0 } });
  const rows = await rowsOf(page);
  expect(rows[0]).toMatchObject({ label: 'Kick', pattern: '/ws/kick', kind: 'trigger' });
  expect(rows[0].enabled).not.toBe(false);
  expect(rows[1]).toMatchObject({ label: 'Filter', pattern: '/ws/filter' });
  expect(rows[2].enabled).toBe(false);
  const sent = await page.evaluate(() => (window as any).__mockBridge.sent.filter((m: any) => m.type === 'printConfig'));
  expect(sent).toEqual([{ type: 'printConfig', id: expect.any(Number), file: 'gen.py' }]);
  // No engine restart: the rows went out as a live data write.
  expect(await page.evaluate(() => (window as any).__mockBridge.restartCount())).toBe(0);
  await page.getByTestId('osc-editor').locator('.modal').screenshot({ path: testInfo.outputPath('script-linked.png') });
  await testInfo.attach('Linked OSC In editor', { path: testInfo.outputPath('script-linked.png'), contentType: 'image/png' });
  expect(await page.evaluate(() => window.__wirescapeTest.historyDepth().past)).toBe(depth + 1);
  await page.getByTestId('osc-editor-close').click();
  await page.evaluate(() => window.__wirescapeTest.undo());
  await settle(page);
  const undone = await state(page);
  expect(undone.ui.scriptLinks).toBeUndefined();
  expect(undone.modules[0].data.routes.rows).toEqual(freeRows());
});

test('a rename in the script keeps the row index; a removed output disables its row', async ({ page }) => {
  await setup(page);
  await setPrint(page, 'gen.py', { ok: true, result: doc([decl('Kick'), decl('Snare'), decl('Filter')]) });
  await link(page, 'gen.py');
  expect((await rowsOf(page)).map(r => r.label)).toEqual(['Kick', 'Snare', 'Filter', undefined, undefined, undefined, undefined, undefined]);
  // Filter changes address and range; Snare is gone.
  await setPrint(page, 'gen.py', { ok: true, result: doc([decl('Kick'), decl('Filter', { pattern: '/ws/cutoff', output_max: 5 })]) });
  await page.getByTestId('osc-script-sync').click();
  await expect(page.getByTestId('osc-script-status')).toHaveText('Synced from gen.py.');
  const rows = await rowsOf(page);
  expect(rows[2]).toMatchObject({ label: 'Filter', pattern: '/ws/cutoff', output_max: 5 });
  expect(rows[2].enabled).not.toBe(false);
  expect(rows[1]).toMatchObject({ label: 'Snare', pattern: '/ws/snare', enabled: false });
  expect(rows[0]).toMatchObject({ label: 'Kick' });
});

test('a 9th output shows the overflow offer; Link one more OSC In adds and links part + 1', async ({ page }, testInfo) => {
  await setup(page);
  const nine = Array.from({ length: 9 }, (_, i) => decl(`Out ${i + 1}`));
  await setPrint(page, 'big.py', { ok: true, result: doc(nine, [decl('Out 10')]) });
  await link(page, 'big.py');
  await expect(page.getByTestId('osc-script-overflow')).toContainText('No free row for: Out 9.');
  await page.getByTestId('osc-editor').locator('.modal').screenshot({ path: testInfo.outputPath('script-overflow.png') });
  await testInfo.attach('Overflow offer', { path: testInfo.outputPath('script-overflow.png'), contentType: 'image/png' });
  expect((await state(page)).modules).toHaveLength(1); // no automatic action
  await page.getByTestId('osc-script-link-another').click();
  await expect.poll(async () => (await state(page)).modules.length).toBe(2);
  const added = (await state(page)).modules[1];
  expect(added.module).toBe('osc.in');
  await expect.poll(async () => (await state(page)).ui.scriptLinks).toEqual({
    '1': { script: 'big.py', part: 0 }, [String(added.id)]: { script: 'big.py', part: 1 } });
  await expect.poll(async () => (await rowsOf(page, added.id))[0]).toMatchObject({ label: 'Out 10', pattern: '/ws/out_10' });
  await expect(page.getByTestId('osc-script-banner')).toHaveText('Linked to big.py · part 1');
});

test('linked rows are read-only under the banner', async ({ page }) => {
  await setup(page);
  await setPrint(page, 'gen.py', { ok: true, result: doc([decl('Kick')]) });
  await link(page, 'gen.py');
  await expect(page.getByTestId('osc-row1-pattern')).toBeDisabled();
  await expect(page.getByTestId('osc-row1-kind')).toBeDisabled();
  await expect(page.getByTestId('osc-row8-enabled')).toBeDisabled();
  await expect(page.getByTestId('osc-preset-script')).toBeDisabled();
  await expect(page.getByTestId('osc-script-sync')).toBeEnabled();
});

test('unlink removes the key and keeps every row exactly as it is', async ({ page }) => {
  await setup(page);
  await setPrint(page, 'gen.py', { ok: true, result: doc([decl('Kick'), decl('Filter')]) });
  await link(page, 'gen.py');
  const before = await rowsOf(page);
  await page.getByTestId('osc-script-unlink').click();
  await expect(page.getByTestId('osc-script-link-button')).toBeVisible();
  const after = await state(page);
  expect(after.ui.scriptLinks).toBeUndefined();
  expect(after.modules[0].data.routes.rows).toEqual(before);
  await expect(page.getByTestId('osc-row1-pattern')).toBeEditable();
  // One undo puts the link back, rows untouched.
  await page.getByTestId('osc-editor-close').click();
  await page.evaluate(() => window.__wirescapeTest.undo());
  expect((await state(page)).ui.scriptLinks).toEqual({ '1': { script: 'gen.py', part: 0 } });
  expect(await rowsOf(page)).toEqual(before);
});

test('a runner error, a bad document or no reply changes nothing', async ({ page }) => {
  test.setTimeout(30_000);
  await setup(page);
  const original = await state(page);
  await setPrint(page, 'refused.py', { ok: false, message: 'SyntaxError: line 3' });
  await setPrint(page, 'bad.py', { ok: true, result: { format: 'other', version: 1, oscIn: [] } });
  await setPrint(page, 'silent.py', 'silent');
  await open(page);
  await expect(page.getByTestId('osc-script-link-button')).toBeEnabled();
  const attempt = async (file: string, message: RegExp) => {
    await page.getByTestId('osc-script-file').selectOption(file);
    await page.getByTestId('osc-script-link-button').click();
    await expect(page.getByTestId('osc-script-error')).toHaveText(message, { timeout: 8000 });
    expect(await state(page)).toEqual(original);
  };
  await attempt('refused.py', /refused\.py: the runner refused print-config \(SyntaxError: line 3\)\./);
  await attempt('bad.py', /bad\.py: format: must be "wirescape\.script"/);
  await attempt('silent.py', /did not answer within 5 s/);
  await expect(page.getByTestId('osc-script-banner')).toHaveCount(0);
});

test('a patch without a link is byte-identical on save', async ({ page }) => {
  await setup(page);
  await setPrint(page, 'gen.py', { ok: true, result: doc([decl('Kick')]) });
  const saved = () => page.evaluate(() => JSON.stringify(window.__wirescapeTest.state()));
  const before = await saved();
  await open(page);
  await expect(page.getByTestId('osc-script-link-button')).toBeEnabled();
  await page.getByTestId('osc-editor-close').click();
  expect(await saved()).toBe(before);
  expect(before).not.toContain('scriptLinks');
});

test('browser build: link controls are disabled with a one-line reason', async ({ page }) => {
  await boot(page);
  await page.evaluate(p => window.__wirescapeTest.load(p, 'SC6'), patch({ scriptLinks: { '1': { script: 'gen.py', part: 0 } } }));
  await settle(page);
  await open(page);
  await expect(page.getByTestId('osc-script-unavailable')).toHaveText('Script links need the desktop app: this build has no script runner.');
  await expect(page.getByTestId('osc-script-sync')).toHaveCount(0);
  await expect(page.getByTestId('osc-script-banner')).toHaveText('Linked to gen.py · part 0');
  await expect(page.getByTestId('osc-row1-pattern')).toBeDisabled();
});

// SC5b (0025 §4.4 "on each script save in the editor"): a save runs the sync; no browser page needed.
test('a save of a linked script runs the sync and an unlinked save changes nothing', async () => {
  const fakeRunner = (answers: Record<string, unknown>) => {
    const sent: Row[] = [];
    let listener: ((m: Row) => void) | undefined;
    const api: ScriptingApi = {
      async send(message) {
        sent.push(message);
        const answer = answers[String(message.file)];
        queueMicrotask(() => listener?.({ type: 'reply', re: message.id, ...(answer as Row) }));
        return true;
      },
      onMessage(l) { listener = l; return () => { listener = undefined; }; },
    };
    return { api, sent };
  };
  const applied: { moduleId: number; rows: Row[] }[] = [];
  const target = (moduleId: number, script: string): ScriptSaveTarget => ({
    moduleId, link: { script, part: 0 }, current: freeRows() as ScriptSaveTarget['current'],
    async apply(_link, rows) { applied.push({ moduleId, rows: rows as unknown as Row[] }); return true; },
  });

  const runner = fakeRunner({ 'gen.py': { ok: true, result: JSON.stringify(doc([decl('Kick', { kind: 'trigger' }), decl('Filter')])) } });
  const outcomes = await onScriptSaved('gen.py', runner.api, [target(1, 'gen.py'), target(2, 'other.py')]);
  expect(outcomes).toEqual([{ moduleId: 1, ok: true, overflow: [] }]);
  expect(runner.sent).toEqual([{ type: 'printConfig', id: expect.any(Number), file: 'gen.py' }]);
  expect(applied.map(a => a.moduleId)).toEqual([1]);
  expect(applied[0].rows[0]).toMatchObject({ label: 'Kick', pattern: '/ws/kick', kind: 'trigger' });
  expect(applied[0].rows[1]).toMatchObject({ label: 'Filter', pattern: '/ws/filter' });
  expect(applied[0].rows[2].enabled).toBe(false);

  // Unlinked save: no request, no commit.
  applied.length = 0;
  const idle = fakeRunner({ 'gen.py': { ok: true, result: JSON.stringify(doc([decl('Kick')])) } });
  expect(await onScriptSaved('gen.py', idle.api, [target(2, 'other.py')])).toEqual([]);
  expect(idle.sent).toEqual([]);
  expect(applied).toEqual([]);
});

// A184 / SC6c: untouched generic-default rows count as free.
const genericRows = (): Row[] => Array.from({ length: 8 }, (_, i) => ({
  pattern: `/ws/knob/${i + 1}`, argument: 0, kind: 'cv', input_min: 0, input_max: 1,
  output_min: 0, output_max: 1, smoothing_ms: 5, timeout_ms: 0, stale: 'hold' }));
const picoRows = (): Row[] => genericRows().map((r, i) => ({ ...r, pattern: `/pico1/knob/${i + 1}`, timeout_ms: 1000 }));
// The editor save writes `enabled: true` on rows it keeps; compare without it.
const plain = (r: Row): Row => { const { enabled, ...rest } = r; return enabled === false ? r : rest; };
async function setupRows(page: Page, rows: Row[], cabled = false) {
  await mockBridge(page, { applyGraph: true, scripting: true });
  await boot(page);
  const p = patch();
  (p.modules[0] as any).data = { routes: { rows } };
  if (cabled) {
    (p.modules as any[]).push({ id: 2, module: 'essentials.lfo', parameters: { depth: .25 } });
    (p.connections as any[]).push({ kind: 'modulation', from: { module: 1, port: 'row1' }, to: { module: 2, port: 'depth' }, amount: 1 });
    (p.ui.positions as any)['2'] = [500, 30];
  }
  await page.evaluate(x => window.__wirescapeTest.load(x, 'SC6c'), p);
  await expect.poll(async () => (await page.evaluate(() => (window as any).__mockBridge.getGraph())).modules.length).toBe(cabled ? 2 : 1);
  await settle(page);
}

test('SC6c: a fresh OSC In takes a first link into rows 1-3 with no overflow; undo restores the defaults', async ({ page }) => {
  await setupRows(page, genericRows());
  await setPrint(page, 'gen.py', { ok: true, result: doc([decl('Kick'), decl('Snare'), decl('Filter')]) });
  await link(page, 'gen.py');
  const rows = await rowsOf(page);
  expect(rows.slice(0, 3).map(r => [r.label, r.pattern])).toEqual([['Kick', '/ws/kick'], ['Snare', '/ws/snare'], ['Filter', '/ws/filter']]);
  await expect(page.getByTestId('osc-script-overflow')).toHaveCount(0);
  await page.getByTestId('osc-editor-close').click();
  await page.evaluate(() => window.__wirescapeTest.undo());
  await settle(page);
  expect(await rowsOf(page)).toEqual(genericRows());
});

test('SC6c: a cabled row 1 is kept and outputs go to rows 2-4', async ({ page }) => {
  await setupRows(page, genericRows(), true);
  await setPrint(page, 'gen.py', { ok: true, result: doc([decl('A'), decl('B'), decl('C')]) });
  await link(page, 'gen.py');
  const rows = await rowsOf(page);
  expect(plain(rows[0])).toEqual(genericRows()[0]);
  expect(rows.slice(1, 4).map(r => r.label)).toEqual(['A', 'B', 'C']);
});

test('SC6c: an edited unlabelled row is not taken', async ({ page }) => {
  const rows = genericRows();
  rows[0].pattern = '/mine/1';
  rows[1].output_max = 5;
  await setupRows(page, rows);
  await setPrint(page, 'gen.py', { ok: true, result: doc([decl('A'), decl('B')]) });
  await link(page, 'gen.py');
  const got = await rowsOf(page);
  expect(plain(got[0])).toEqual(rows[0]);
  expect(plain(got[1])).toEqual(rows[1]);
  expect(got.slice(2, 4).map(r => r.label)).toEqual(['A', 'B']);
});

test('SC6c: a legacy Pico-preset OSC In still overflows', async ({ page }) => {
  await setupRows(page, picoRows());
  await setPrint(page, 'gen.py', { ok: true, result: doc([decl('A'), decl('B')]) });
  await link(page, 'gen.py');
  await expect(page.getByTestId('osc-script-overflow')).toContainText('No free row for: A, B.');
  expect((await rowsOf(page)).map(plain)).toEqual(picoRows());
});
