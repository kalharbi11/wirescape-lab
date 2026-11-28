// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot, settle, state } from './helpers';

// UI-1 (#784): optional panel-layout keys. The fixture is test-only and is served by
// route; nothing under public/panels changes. Uses an existing module (essentials.lfo).
const FIXTURE = {
  roles: { beats: 'slider', offset: 'slider' },
  ports: { input: { params: ['offset'] } },
  sections: [
    { label: 'BANDED', tone: 'band', rows: [['rate'], ['depth', 'sync']] },
    { label: 'GRID', cells: [{ params: ['beats'], grow: 3 }, { params: ['offset'], grow: 1 }] },
  ],
};

const patch = (extra: Record<string, unknown> = {}) => ({
  format: 'wirescape.native.patch', version: 2,
  modules: [{ id: 1, module: 'essentials.lfo' }], connections: [],
  ui: { positions: { 1: [100, 100] }, view: { x: 0, y: 0, zoom: 1 }, ...extra },
});

test.beforeEach(async ({ page }) => {
  await page.route('**/panels/essentials.lfo.json', r => r.fulfill({ json: FIXTURE }));
  await boot(page);
  await page.evaluate(p => window.__wirescapeTest.load(p), patch());
  await settle(page);
});

test('rows: each row is its own row, in order', async ({ page }) => {
  const rows = page.getByTestId('module-1').locator('.panel-band .panel-row');
  await expect(rows).toHaveCount(2);
  await expect(rows.nth(0).locator('[data-param]')).toHaveCount(1);
  await expect(rows.nth(1).locator('[data-param]')).toHaveCount(2);
});

test('band: the section sits on an inset surface', async ({ page }) => {
  await expect(page.getByTestId('module-1').locator('.panel-band')).toHaveCount(1);
});

test('cells and grow: cells share the width by grow', async ({ page }) => {
  const cells = page.getByTestId('module-1').locator('.panel-cells > .panel-cell');
  await expect(cells).toHaveCount(2);
  const [a, b] = await cells.evaluateAll(es => es.map(e => e.getBoundingClientRect().width));
  expect(a / b).toBeGreaterThan(2.5);
  expect(a / b).toBeLessThan(3.5);
});

test('slider: renders, sets a value by key, hit height covers the rail port pitch', async ({ page }) => {
  const s = page.getByTestId('slider-1-beats');
  await expect(s).toBeVisible();
  const before = (await state(page)).modules[0].parameters?.beats;
  await page.getByTestId('slider-thumb-1-beats').focus();
  await page.keyboard.press('End');
  const after = (await state(page)).modules[0].parameters?.beats;
  expect(after).toBe(16);
  expect(after).not.toBe(before);
  const h = await s.evaluate(e => e.getBoundingClientRect().height);
  const pitch = await page.evaluate(() => {
    const p = [...document.querySelectorAll('[data-testid^="module-1"] .port, [data-testid="module-1"] .port')];
    return p.length > 1 ? p[1].getBoundingClientRect().top - p[0].getBoundingClientRect().top : 0;
  });
  expect(h).toBeGreaterThanOrEqual(Math.min(pitch, 40) || 20);
});

test('paramsShown: + reveals a parameter node, saved under ui.paramsShown', async ({ page }) => {
  await expect(page.getByTestId('params-more-1')).toBeVisible();
  await page.getByTestId('params-more-1').dispatchEvent('pointerdown');
  await settle(page);
  expect((await state(page)).ui.paramsShown).toEqual({ '1': { input: 1 } });
  await page.getByTestId('params-less-1').dispatchEvent('pointerdown');
  await settle(page);
  expect((await state(page)).ui.paramsShown['1'].input).toBe(0);
});

test('paramsShown: round-trips through save and load', async ({ page }) => {
  await page.evaluate(p => window.__wirescapeTest.load(p), patch({ paramsShown: { '1': { input: 1 } } }));
  await settle(page);
  expect((await state(page)).ui.paramsShown).toEqual({ '1': { input: 1 } });
});

test('paramsShown: absent stays absent (patch loads and saves without the key)', async ({ page }) => {
  expect(Object.keys((await state(page)).ui)).not.toContain('paramsShown');
});
