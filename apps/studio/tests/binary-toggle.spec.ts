// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot, state } from './helpers';

const load = (page: any, modules: any[], connections: any[] = []) => page.evaluate((p: any) => window.__wirescapeTest.load({
  format: 'wirescape.native.patch', version: 2, modules: p.modules, connections: p.connections,
  ui: { positions: Object.fromEntries(p.modules.map((m: any, i: number) => [m.id, [100 + i * 1300, 100]])), view: { x: 0, y: 0, zoom: 0.7 } },
}), { modules, connections });

test('binary stepped parameters are toggles; integer stepped ones stay knobs (A252)', async ({ page }) => {
  await boot(page);
  // Generic panels only: Chord and Quantizer have their own panes now (chord-ui, quantizer-ui).
  await load(page, [
    { id: 1, module: 'sequencing.rhythm_lanes' },
    { id: 2, module: 'essentials.cv_to_notes' },
  ]);
  await expect(page.getByTestId('toggle-2-legato')).toBeVisible();
  await expect(page.getByTestId('knob-1-rotate_1')).toBeVisible();
  await expect(page.getByTestId('toggle-1-rotate_1')).toHaveCount(0);
  await expect(page.getByTestId('knob-2-legato')).toHaveCount(0);
  await expect(page.getByTestId('toggle-2-legato')).toHaveAttribute('aria-pressed', 'false'); // default off
  await page.getByTestId('toggle-2-legato').click();
  await expect(page.getByTestId('toggle-2-legato')).toHaveAttribute('aria-pressed', 'true');
  await expect.poll(async () => (await state(page)).modules.find((m: any) => m.id === 2).parameters.legato).toBe(1);
});

test('a patched toggle shows the live state on its LED and keeps the set value', async ({ page }) => {
  await boot(page);
  await load(page, [
    { id: 1, module: 'essentials.cv_to_notes', parameters: { legato: 0 } },
    { id: 2, module: 'essentials.lfo' },
  ], [{ from: { module: 2, port: 'control' }, to: { module: 1, port: 'legato' }, kind: 'modulation', amount: 1 }]);
  const t = page.getByTestId('toggle-1-legato');
  const push = (v: number) => page.evaluate(v => {
    const ticker = window.__wirescapeTest.ticker;
    ticker.push({ ...ticker.last, tick: (ticker.last?.tick ?? 0) + 1, effective: { 1: { legato: v } } });
  }, v);
  await push(1);
  await expect(t).toHaveAttribute('data-live', '1');
  await expect(t).toHaveAttribute('aria-pressed', 'false');
  expect((await state(page)).modules[0].parameters.legato).toBe(0);
  await push(0);
  await expect(t).toHaveAttribute('data-live', '0');
  await push(1);
  await t.click(); // sets the stored value, live state stays
  await expect(t).toHaveAttribute('aria-pressed', 'true');
  await expect(t).toHaveAttribute('data-live', '1');
  expect((await state(page)).modules[0].parameters.legato).toBe(1);
});
