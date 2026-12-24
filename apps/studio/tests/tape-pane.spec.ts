// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, knob, settle, state } from './helpers';

// Tape (`essentials.tape`): the 'tape' pane. Needs the regenerated catalogue.
const TYPE = 'essentials.tape';
const READOUTS = [['behind', 0, 8.2], ['tape_speed', -2.5, 2], ['worn', 0, 1], ['level', -60, 6], ['reel', 0, 1]]
  .map(([id, minimum, maximum]) => ({ id, name: id, unit: '', minimum, maximum, hint: 0, decimals: 2 }));
const params = async (page: Page): Promise<Record<string, number>> =>
  (await state(page)).modules.find((m: any) => m.id === 1)?.parameters ?? {};

test.beforeEach(async ({ page }) => {
  await boot(page);
  await page.evaluate(({ type, readouts }) => {
    const api = window.__wirescapeTest;
    api.registry.replace(api.registry.all.map((d: any) => d.id === type ? { ...d, readouts } : d));
  }, { type: TYPE, readouts: READOUTS });
  await page.evaluate(type => window.__wirescapeTest.load({
    format: 'wirescape.native.patch', version: 2,
    modules: [{ id: 1, module: type }], connections: [],
    ui: { positions: { 1: [80, 60] }, view: { x: 0, y: 0, zoom: 1 } },
  }, 'Tape'), TYPE);
  await settle(page);
});

test('a bare patch shows its controls and the pane writes nothing', async ({ page }) => {
  await expect(page.getByTestId('tape-1')).toBeVisible();
  for (const p of ['often', 'pull', 'motion', 'weight', 'react', 'wear', 'time', 'mix']) await expect(knob(page, 1, p)).toBeVisible();
  await expect(page.getByTestId('tape-1')).not.toHaveAttribute('data-behind', /./);
  await settle(page, 10);
  expect(await params(page)).toEqual({});
});

test('press and hold pulls the tape back, by pointer and by keyboard', async ({ page }) => {
  const pane = page.getByTestId('tape-1');
  const box = (await pane.boundingBox())!;
  await page.mouse.move(box.x + box.width / 2, box.y + box.height / 2);
  await page.mouse.down();
  await expect.poll(async () => (await params(page)).hold).toBe(1);
  await expect(pane).toHaveAttribute('aria-pressed', 'true');
  await page.mouse.up();
  await expect.poll(async () => (await params(page)).hold ?? 0).toBe(0);
  await expect(pane).toHaveAttribute('aria-pressed', 'false');
  await pane.focus();
  await page.keyboard.down('Space');
  await expect.poll(async () => (await params(page)).hold).toBe(1);
  await page.keyboard.up('Space');
  await expect.poll(async () => (await params(page)).hold ?? 0).toBe(0);
});

test('readouts drive the trace and label; nothing live is saved', async ({ page }) => {
  await page.evaluate(() => {
    window.__wirescapeTest.engine.readoutValues[1] = { behind: 1.25, tape_speed: -0.5, worn: 0.2, level: -12, reel: 0.3 };
  });
  await expect(page.getByTestId('tape-1')).toHaveAttribute('data-behind', '1.25');
  await expect(page.getByTestId('tape-label-1')).toHaveText('-0.5x · 1.3 s behind');
  await expect(page.getByTestId('readouts-1')).toBeHidden();
  expect(JSON.stringify(await state(page))).not.toContain('tape_speed');
});
