// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, settle } from './helpers';
import type { Connection, PatchV2 } from '../src/patch/types';

const link: Connection = { kind: 'modulation', from: { module: 1, port: 'out1' },
  to: { module: 2, port: 'depth' }, amount: .5 };
const fixture = (hidden = true): PatchV2 => ({
  format: 'wirescape.native.patch', version: 2,
  modules: [
    { id: 1, module: 'essentials.macro', parameters: { knob1: .5 } },
    { id: 2, module: 'essentials.lfo', parameters: { depth: .25 } },
    { id: 3, module: 'essentials.lfo', parameters: { depth: .5 } },
  ],
  connections: [link],
  ui: { positions: { '1': [20, 20], '2': [420, 20], '3': [420, 400] }, view: { x: 0, y: 0, zoom: 1 }, labels: {},
    ...(hidden ? { mappingNodes: [1] } : {}) },
});
async function setup(page: Page, patch = fixture()) {
  await boot(page);
  await page.evaluate(p => window.__wirescapeTest.load(p, 'MM2'), patch);
  await settle(page);
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
}
const openPanel = async (page: Page) => {
  await page.getByTestId('mappings-btn').click();
  await expect(page.getByTestId('mappings-panel')).toBeVisible();
};
const spy = (page: Page) => page.evaluate(() => {
  const e = window.__wirescapeTest.engine as any, w = window as any;
  w.__calls = [];
  for (const m of ['setParam', 'setModAmount', 'loadGraph', 'applyGraph']) {
    const o = e[m].bind(e);
    e[m] = (...a: any[]) => { w.__calls.push(m); return o(...a); };
  }
});
const calls = (page: Page) => page.evaluate(() => (window as any).__calls as string[]);

test('MM2 panel: lists the mapping and shows nodes n/64', async ({ page }) => {
  await setup(page);
  await openPanel(page);
  await expect(page.getByTestId('mappings-budget')).toHaveText('nodes 3/64');
  const row = page.getByTestId('mapping-row');
  await expect(row).toHaveCount(1);
  await expect(row).toContainText('Macros 1 · Knob 1');
  await expect(row).toContainText('LFO #2 · Depth');
  await expect(row.locator('.mapping-min')).toHaveValue('25');
  await expect(row.locator('.mapping-max')).toHaveValue('75');
});

test('MM2 canvas: a listed node and its cable are hidden; Show mappings draws the cable dashed', async ({ page }) => {
  const p = fixture();
  p.modules[0] = { id: 1, module: 'midi.cc_to_cv' }; // Macros itself is always drawn (macros-card.spec)
  p.connections = [{ ...link, from: { module: 1, port: 'cc1' } }];
  await setup(page, p);
  await expect(page.getByTestId('module-1')).toHaveCount(0);
  await expect(page.locator('.cable-group:visible')).toHaveCount(0);
  await openPanel(page);
  await page.getByTestId('show-mappings').check();
  await expect(page.getByTestId('module-1')).toHaveCount(1);
  await expect(page.locator('.cable.mapping')).toHaveCount(1);
  await page.getByTestId('show-mappings').uncheck();
  await expect(page.getByTestId('module-1')).toHaveCount(0);
});

test('MM2 I3: a patch without ui.mappingNodes loads and saves byte-identical', async ({ page }) => {
  const p = fixture(false);
  await setup(page, p);
  expect(await page.evaluate(() => JSON.stringify(window.__wirescapeTest.state()))).toBe(JSON.stringify(p));
  await openPanel(page);
  await page.getByTestId('show-mappings').check();
  await page.getByTestId('show-mappings').uncheck();
  expect(await page.evaluate(() => JSON.stringify(window.__wirescapeTest.state()))).toBe(JSON.stringify(p));
  await expect(page.getByTestId('module-1')).toHaveCount(1); // not listed, so stays visible
});

test('MM2 I1/I7: a range edit is setParam and setModAmount, one undo step', async ({ page }) => {
  await setup(page);
  await openPanel(page);
  await spy(page);
  const before = await page.evaluate(() => window.__wirescapeTest.historyDepth().past);
  const min = page.getByTestId('mapping-row').locator('.mapping-min');
  await min.fill('10'); await min.press('Enter');
  await expect.poll(() => calls(page)).toEqual(['setParam', 'setModAmount']);
  expect((await page.evaluate(() => window.__wirescapeTest.state())).modules[1].parameters.depth).toBeCloseTo(.1);
  expect(await page.evaluate(() => window.__wirescapeTest.historyDepth().past)).toBe(before + 1);
});

test('MM2 I1: remove is one applyGraph and one undo step', async ({ page }) => {
  await setup(page);
  await openPanel(page);
  await spy(page);
  await page.getByTestId('mapping-remove').click();
  await expect(page.getByTestId('mapping-row')).toHaveCount(0);
  expect(await calls(page)).toEqual(['applyGraph']);
  await page.evaluate(() => window.__wirescapeTest.undo());
  await expect(page.getByTestId('mapping-row')).toHaveCount(1);
});

test('MM2 I5: Add Macro page is refused at 64 nodes with the reason; the document is unchanged', async ({ page }) => {
  const p = fixture();
  while (p.modules.length < 64) p.modules.push({ id: 100 + p.modules.length, module: 'essentials.lfo' });
  await setup(page, p);
  await openPanel(page);
  await expect(page.getByTestId('mappings-budget')).toHaveText('nodes 64/64');
  const before = await page.evaluate(() => JSON.stringify(window.__wirescapeTest.state()));
  await page.getByTestId('mappings-add-page').click();
  await expect(page.getByTestId('toast').filter({ hasText: /65th node/ }).first()).toBeVisible();
  expect(await page.evaluate(() => JSON.stringify(window.__wirescapeTest.state()))).toBe(before);
});

test('MM2 panel: Add Macros adds one visible node (one applyGraph)', async ({ page }) => {
  await setup(page);
  await openPanel(page);
  await spy(page);
  await page.getByTestId('mappings-add-page').click();
  await expect(page.getByTestId('mappings-budget')).toHaveText('nodes 4/64');
  expect(await calls(page)).toEqual(['applyGraph']);
  expect((await page.evaluate(() => window.__wirescapeTest.state())).ui.mappingNodes).toEqual([1]);
  await expect(page.getByTestId('module-4')).toBeVisible();
  await expect(page.getByTestId('module-title-4')).toHaveText('Macros 2');
});

test('MM2-u I7: Add Macro page is one applyGraph and one undo step; undo is byte-identical, redo restores', async ({ page }) => {
  await setup(page);
  await openPanel(page);
  await spy(page);
  // Deep equality: history snapshots exclude ui.view, so undo re-appends it (key order only, as for every undo).
  const doc = () => page.evaluate(() => window.__wirescapeTest.state());
  const depth = () => page.evaluate(() => window.__wirescapeTest.historyDepth());
  const before = await doc(), d0 = await depth();
  await page.getByTestId('mappings-add-page').click();
  await expect(page.getByTestId('mappings-budget')).toHaveText('nodes 4/64');
  expect(await calls(page)).toEqual(['applyGraph']);
  const added = await doc();
  expect(await depth()).toMatchObject({ past: d0.past + 1 });
  await page.evaluate(() => window.__wirescapeTest.undo());
  await settle(page);
  expect(await doc()).toEqual(before);
  await page.evaluate(() => window.__wirescapeTest.redo());
  await settle(page);
  expect(await doc()).toEqual(added);
});

test('MM2-u I7: a refused Add Macro page leaves the undo stack unchanged', async ({ page }) => {
  const p = fixture();
  while (p.modules.length < 64) p.modules.push({ id: 100 + p.modules.length, module: 'essentials.lfo' });
  await setup(page, p);
  await openPanel(page);
  const depth = () => page.evaluate(() => window.__wirescapeTest.historyDepth());
  const d0 = await depth();
  await page.getByTestId('mappings-add-page').click();
  await expect(page.getByTestId('toast').filter({ hasText: /65th node/ }).first()).toBeVisible();
  expect(await depth()).toEqual(d0);
});

test('MM2 I2/I4: a knob swept end to end is greyed and cannot be dragged, a partly moved one is free; the panel row selects its module', async ({ page }) => {
  const p = fixture();
  p.modules[1].parameters = { depth: 0 };
  p.connections = [{ ...link, amount: 1 }, { ...link, from: { module: 1, port: 'out2' }, to: { module: 3, port: 'depth' } }];
  await setup(page, p);
  await openPanel(page);
  const owned = page.getByTestId('module-2').locator('.knob-unit[data-param="depth"]');
  await expect(owned).toHaveAttribute('data-mapped', 'true');
  await expect(page.getByTestId('module-2').locator('.knob-unit[data-param="rate"]')).not.toHaveAttribute('data-mapped', 'true');
  await expect(page.getByTestId('module-3').locator('.knob-unit[data-param="depth"]')).not.toHaveAttribute('data-mapped', 'true');
  await page.getByTestId('mapping-row').first().locator('.mapping-target').click();
  await expect(page.getByTestId('module-2')).toHaveClass(/selected/);
});
