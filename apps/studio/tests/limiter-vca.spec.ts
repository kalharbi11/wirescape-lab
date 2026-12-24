// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, knob, patch, port, settle, state } from './helpers';

const load = (page: Page, modules: object[], connections: object[] = []) => page.evaluate(([m, c]) => window.__wirescapeTest.load({
  format: 'wirescape.native.patch', version: 2, modules: m as any, connections: c as any,
  ui: { positions: { 1: [80, 60], 2: [80, 400] }, view: { x: 0, y: 0, zoom: 1 } },
}, 'Limiter and VCA'), [modules, connections] as const);
const readouts = (page: Page, v: Record<string, number>) =>
  page.evaluate(vals => { window.__wirescapeTest.engine.readoutValues[1] = vals; }, v);

test.beforeEach(async ({ page }) => {
  await boot(page);
  const readouts = ['in_l', 'in_r', 'out_l', 'out_r', 'gr'].map(id => ({ id, name: id, unit: 'dB', minimum: -60, maximum: 30, hint: 0, decimals: 1 }));
  await page.evaluate(r => {
    const api = window.__wirescapeTest;
    api.registry.replace(api.registry.all.map((d: any) => d.id === 'essentials.limiter' ? { ...d, readouts: r } : d));
  }, readouts);
});

test('the limiter shows input, reduction and output, and Release is the small knob', async ({ page }) => {
  await load(page, [{ id: 1, module: 'essentials.limiter', parameters: { input_gain: 12, ceiling: -6 } }]);
  const pane = page.getByTestId('limiter-1');
  await expect(pane).toBeVisible();
  await expect(pane).not.toHaveAttribute('data-gr', /./); // nothing is invented before a value arrives
  await readouts(page, { in_l: 2, in_r: 1, out_l: -6, out_r: -6.5, gr: 8 });
  await expect(pane).toHaveAttribute('data-gr', '8.0');
  await expect(pane).toHaveAttribute('data-in', '2.0');
  await expect(pane).toHaveAttribute('data-out', '-6.0');
  await expect(page.getByTestId('readouts-1')).toBeHidden();
  const width = async (p: string) => (await knob(page, 1, p).locator('.dial-wrap').boundingBox())!.width;
  expect(await width('release')).toBeLessThan(await width('ceiling'));
  expect(await width('ceiling')).toBe(await width('input_gain'));
  await readouts(page, { in_l: -60, in_r: -60, out_l: -60, out_r: -60, gr: 0 });
  await expect(pane).toHaveAttribute('data-gr', '0.0');
  expect(JSON.stringify(await state(page))).not.toContain('in_l');
});

test('the VCA takes two modulators, with an amount for the second and a choice of how they combine', async ({ page }) => {
  await load(page, [{ id: 1, module: 'essentials.vca' }, { id: 2, module: 'essentials.lfo' }]);
  await expect(port(page, 1, 'input', 'gain_cv')).toContainText('CV 1');
  await patch(page, { module: 2, port: 'control' }, { module: 1, port: 'cv2' });
  await expect.poll(async () => (await state(page)).connections.map((c: any) => c.to.port)).toEqual(['cv2']);
  await expect(knob(page, 1, 'cv2_amount')).toBeVisible();
  await page.getByText('Multiply', { exact: true }).click();
  await settle(page);
  expect((await state(page)).modules.find((m: any) => m.id === 1).parameters.combine).toBe(1);
});
