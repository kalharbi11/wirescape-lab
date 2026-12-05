// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot, state } from './helpers';

const load = (page: any, modules: any[], connections: any[] = []) => page.evaluate((p: any) => window.__wirescapeTest.load({
  format: 'wirescape.native.patch', version: 2, modules: p.modules, connections: p.connections,
  ui: { positions: Object.fromEntries(p.modules.map((m: any, i: number) => [m.id, [100 + i * 1300, 100]])), view: { x: 0, y: 0, zoom: 0.7 } },
}), { modules, connections });

test('binary stepped parameters are toggles; integer stepped ones stay knobs (A252)', async ({ page }) => {
  await boot(page);
  await load(page, [
    { id: 1, module: 'essentials.quantizer', parameters: { scale: 13 } },
    { id: 2, module: 'essentials.chord' },
  ]);
  await expect(page.getByTestId('toggle-1-n0')).toBeVisible();
  await expect(page.getByTestId('toggle-2-enable1')).toBeVisible();
  await expect(page.getByTestId('knob-1-shift')).toBeVisible();
  await expect(page.getByTestId('toggle-1-shift')).toHaveCount(0);
  await expect(page.getByTestId('knob-1-n0')).toHaveCount(0);
  await expect(page.getByTestId('toggle-2-enable1')).toHaveAttribute('aria-pressed', 'true'); // default on
  await page.getByTestId('toggle-2-enable1').click();
  await expect(page.getByTestId('toggle-2-enable1')).toHaveAttribute('aria-pressed', 'false');
  await expect.poll(async () => (await state(page)).modules.find((m: any) => m.id === 2).parameters.enable1).toBe(0);
});

test('a patched toggle shows the live state on its LED and keeps the set value', async ({ page }) => {
  await boot(page);
  await load(page, [
    { id: 1, module: 'essentials.chord', parameters: { enable1: 0 } },
    { id: 2, module: 'essentials.lfo' },
  ], [{ from: { module: 2, port: 'control' }, to: { module: 1, port: 'enable1' }, kind: 'modulation', amount: 1 }]);
  const t = page.getByTestId('toggle-1-enable1');
  const push = (v: number) => page.evaluate(v => {
    const ticker = window.__wirescapeTest.ticker;
    ticker.push({ ...ticker.last, tick: (ticker.last?.tick ?? 0) + 1, effective: { 1: { enable1: v } } });
  }, v);
  await push(1);
  await expect(t).toHaveAttribute('data-live', '1');
  await expect(t).toHaveAttribute('aria-pressed', 'false');
  expect((await state(page)).modules[0].parameters.enable1).toBe(0);
  await push(0);
  await expect(t).toHaveAttribute('data-live', '0');
  await push(1);
  await t.click(); // sets the stored value, live state stays
  await expect(t).toHaveAttribute('aria-pressed', 'true');
  await expect(t).toHaveAttribute('data-live', '1');
  expect((await state(page)).modules[0].parameters.enable1).toBe(1);
});
