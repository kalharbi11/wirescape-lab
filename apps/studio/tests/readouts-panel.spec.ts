// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot } from './helpers';

// S-5 (#1007, 0029 §5): a module's declared readouts draw in its generic panel from
// telemetry, one compact row each, and only once a value has arrived.
const FAKE = {
  id: 'test.readouts', name: 'Readout Witness', category: 'Test', ports: [],
  parameters: [{ id: 'gain', name: 'Gain', minimum: 0, maximum: 1, default: 0.5, unit: '', taper: 'linear',
    step: 0, decimals: 2, modulatable: false }],
  readouts: [
    { id: 'step', name: 'Step', unit: '', minimum: 0, maximum: 15, hint: 2, decimals: 0 },
    { id: 'level', name: 'Level', unit: 'dB', minimum: -60, maximum: 0, hint: 1, decimals: 1 },
    { id: 'gate', name: 'Gate', unit: '', minimum: 0, maximum: 1, hint: 3, decimals: 0 },
    { id: 'f0', name: 'F0', unit: 'Hz', minimum: 20, maximum: 2000, hint: 0, decimals: 1 },
  ],
};

async function setup(page: import('@playwright/test').Page, ids = [1]) {
  await boot(page);
  await page.evaluate(({ fake, ids }) => {
    const api = window.__wirescapeTest;
    api.registry.replace([...api.registry.all, fake]);
    api.load({
      format: 'wirescape.native.patch', version: 2,
      modules: ids.map(id => ({ id, module: 'test.readouts' })), connections: [],
      ui: { positions: Object.fromEntries(ids.map(id => [id, [60 + (id - 1) * 400, 60]])), view: { x: 0, y: 0, zoom: 1 } },
    }, 'Readouts');
  }, { fake: FAKE, ids });
}
const publish = (page: import('@playwright/test').Page, id: number, v: Record<string, number>) =>
  page.evaluate(([i, vals]) => { window.__wirescapeTest.engine.readoutValues[i as number] = vals as any; }, [id, v] as const);
const lastSub = (page: import('@playwright/test').Page) =>
  page.evaluate(() => { const s = window.__wirescapeTest.engine.readoutSubscriptions; return s[s.length - 1] ?? null; });

test('no row is drawn before a value arrives', async ({ page }) => {
  await setup(page);
  await expect(page.getByTestId('module-1')).toBeVisible();
  await expect.poll(() => lastSub(page)).toEqual([1]);
  await page.waitForTimeout(300);
  await expect(page.locator('[data-testid^="readout-row-1-"]')).toHaveCount(0);
  await expect(page.getByTestId('readouts-1')).toHaveCount(0);
});

test('each row shows its value in the form its hint asks for', async ({ page }) => {
  await setup(page);
  await expect.poll(() => lastSub(page)).toEqual([1]);
  await publish(page, 1, { step: 3.4, level: -30, gate: 1, f0: 123.456 });
  const row = (id: string) => page.getByTestId(`readout-row-1-${id}`);
  await expect(row('step')).toContainText('3');
  await expect(row('step').locator('.readout-value')).toHaveText('3');
  await expect.poll(() => row('level').locator('.readout-bar-fill').evaluate(
    e => (e as HTMLElement).style.width)).toBe('50%');
  await expect(row('level').locator('.readout-value')).toHaveText('-30.0 dB');
  await expect(row('gate').locator('.readout-dot')).toHaveAttribute('data-on', 'true');
  await expect(row('f0').locator('.readout-value')).toHaveText('123.5 Hz');
  await publish(page, 1, { step: 4, level: -30, gate: 0, f0: 123.456 });
  await expect(row('gate').locator('.readout-dot')).toHaveAttribute('data-on', 'false');
  // Rows follow catalogue order.
  const ids = await page.locator('[data-testid^="readout-row-1-"]').evaluateAll(
    els => els.map(e => (e as HTMLElement).dataset.testid));
  expect(ids).toEqual(['readout-row-1-step', 'readout-row-1-level', 'readout-row-1-gate', 'readout-row-1-f0']);
});

test('a non-finite or missing entry leaves the last state', async ({ page }) => {
  await setup(page);
  await expect.poll(() => lastSub(page)).toEqual([1]);
  await publish(page, 1, { step: 7, f0: 100 });
  const f0 = page.getByTestId('readout-row-1-f0').locator('.readout-value');
  await expect(f0).toHaveText('100.0 Hz');
  await publish(page, 1, { step: 9, f0: Number.NaN }); // NaN is dropped by JSON on the wire; the client must also ignore it
  await expect(page.getByTestId('readout-row-1-step').locator('.readout-value')).toHaveText('9');
  await expect(f0).toHaveText('100.0 Hz');
  await publish(page, 1, { step: 10 }); // f0 omitted entirely
  await expect(page.getByTestId('readout-row-1-step').locator('.readout-value')).toHaveText('10');
  await expect(f0).toHaveText('100.0 Hz');
  // Never saved: the document carries no readout state.
  expect(JSON.stringify(await page.evaluate(() => window.__wirescapeTest.state()))).not.toContain('f0');
});

test('removing a module or scrolling it off screen drops it from the subscription', async ({ page }) => {
  await setup(page, [1, 2]);
  await expect.poll(() => lastSub(page)).toEqual([1, 2]);
  // Scroll module 2 off screen.
  await page.evaluate(() => { const v = window.__wirescapeTest.canvas.viewport; v.view = { ...v.view, x: -2000 }; window.__wirescapeTest.canvas.updateVisibility(); });
  await expect.poll(() => lastSub(page)).toEqual([]);
  await page.evaluate(() => { const v = window.__wirescapeTest.canvas.viewport; v.view = { ...v.view, x: 0 }; window.__wirescapeTest.canvas.updateVisibility(); });
  await expect.poll(() => lastSub(page)).toEqual([1, 2]);
  // Remove module 1.
  await page.evaluate(() => { window.__wirescapeTest.canvas.select({ kind: 'modules', ids: [1] }); window.__wirescapeTest.deleteSelection(); });
  await expect.poll(() => lastSub(page)).toEqual([2]);
});
