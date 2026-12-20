// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, settle, state } from './helpers';

// Sequencer pane: edits go through the generic data host into `module.data.pattern`, undoable.
// The fake engine sends no readouts, so the source test injects the descriptor's readouts.

const pattern = async (page: Page, id: number): Promise<any> =>
  (await state(page)).modules.find((m: any) => m.id === id)?.data?.pattern;
const cell = (page: Page, id: number, t: number, c: number) => page.getByTestId(`seq-cell-${id}-${t}-${c}`);
const add = async (page: Page): Promise<number> => {
  await boot(page);
  const id: number = await page.evaluate(() => window.__wirescapeTest.addModule('essentials.sequencer'));
  await settle(page);
  return id;
};

test('renders; a click makes a note in the patch; wheel changes pitch; undo restores', async ({ page }) => {
  const id = await add(page);
  await expect(page.getByTestId(`seq-pane-${id}`)).toBeVisible();
  await expect(page.getByTestId(`seq-clock-${id}`)).toHaveText('Host');
  expect(await pattern(page, id)).toBeUndefined();
  await cell(page, id, 1, 0).click();
  let p = await pattern(page, id);
  expect(p.format).toBe(1);
  expect(p.t1_steps[0]).toMatchObject({ kind: 'note', keys: [60, 60, 60, 60, 60], key_count: 1, velocity: 0.8, gate: 50, condition: 'always' });
  await expect(cell(page, id, 1, 0)).toContainText('C4');
  await cell(page, id, 1, 0).hover();
  await page.mouse.wheel(0, -100);
  await expect.poll(async () => (await pattern(page, id)).t1_steps[0].keys[0]).toBe(61);
  await page.mouse.wheel(0, 100);
  await page.mouse.wheel(0, 100);
  await expect.poll(async () => (await pattern(page, id)).t1_steps[0].keys[0]).toBe(59);
  // Undo goes back through the document.
  await page.evaluate(() => { window.__wirescapeTest.flushHistory(); window.__wirescapeTest.undo(); });
  await settle(page);
  p = await pattern(page, id);
  expect(p.t1_steps[0].kind).toBe('note');
  expect(p.t1_steps[0].keys[0]).not.toBe(59);
  for (let n = 0; n < 8 && (await pattern(page, id)) !== undefined; n++) {
    await page.evaluate(() => { window.__wirescapeTest.flushHistory(); window.__wirescapeTest.undo(); });
    await settle(page);
  }
  expect(await pattern(page, id)).toBeUndefined();
  await expect(cell(page, id, 1, 0)).not.toContainText('C4');
});

test('the step bar opens with Shift-click and edits velocity; Esc closes', async ({ page }) => {
  const id = await add(page);
  await cell(page, id, 2, 3).click({ modifiers: ['Shift'] });
  await expect(page.getByTestId(`seq-bar-${id}`)).toBeVisible();
  await page.getByTestId(`seq-bar-kind-${id}-note`).click();
  await page.getByTestId(`seq-bar-velocity-${id}`).fill('0.35');
  await page.getByTestId(`seq-bar-gate-${id}`).fill('80');
  const s = (await pattern(page, id)).t2_steps[3];
  expect(s.kind).toBe('note');
  expect(s.velocity).toBeCloseTo(0.35);
  expect(s.gate).toBe(80);
  await page.keyboard.press('Escape');
  await expect(page.getByTestId(`seq-bar-${id}`)).toBeHidden();
});

test('length above 16 shows page tabs and the second page edits rows 16+', async ({ page }) => {
  const id = await add(page);
  await expect(page.getByTestId(`seq-tab-${id}-1-1`)).toBeHidden();
  await page.getByTestId(`seq-len-${id}-1`).fill('32');
  await page.getByTestId(`seq-len-${id}-1`).blur();
  await expect(page.getByTestId(`seq-tab-${id}-1-1`)).toBeVisible();
  expect((await pattern(page, id)).t1_length).toBe(32);
  await page.getByTestId(`seq-tab-${id}-1-1`).click();
  await cell(page, id, 1, 2).click();
  expect((await pattern(page, id)).t1_steps[18].kind).toBe('note');
});

test('a Pattern In readout shows the source bar', async ({ page }) => {
  await boot(page);
  await page.evaluate(() => {
    const api = window.__wirescapeTest;
    const d = api.registry.all.find((x: any) => x.id === 'essentials.sequencer');
    const r = (id: string, max: number) => ({ id, name: id, unit: '', minimum: -1, maximum: max, hint: 0, decimals: 0 });
    api.registry.replace([...api.registry.all.filter((x: any) => x !== d), { ...d, readouts: [
      r('t1_step', 63), r('t2_step', 63), r('t3_step', 63), r('t4_step', 63), r('source', 1), r('input_serial', 16777215)] }]);
    api.load({ format: 'wirescape.native.patch', version: 2, modules: [{ id: 5, module: 'essentials.sequencer' }],
      connections: [], ui: { positions: { 5: [60, 60] }, view: { x: 0, y: 0, zoom: 1 } } }, 'Seq');
  });
  await settle(page);
  await expect(page.getByTestId('seq-source-5')).toBeHidden();
  await page.evaluate(() => { window.__wirescapeTest.engine.readoutValues[5] = { t1_step: 2, t2_step: -1, t3_step: -1, t4_step: -1, source: 1, input_serial: 3 }; });
  await expect(page.getByTestId('seq-source-5')).toBeVisible();
  await expect(page.getByTestId('seq-source-5')).toContainText('3 edits');
  await expect(cell(page, 5, 1, 2)).toHaveClass(/\bplay\b/);
  await page.getByTestId('seq-src-saved-5').click();
  expect((await state(page)).modules.find((m: any) => m.id === 5).parameters.use_input).toBe(0);
});
