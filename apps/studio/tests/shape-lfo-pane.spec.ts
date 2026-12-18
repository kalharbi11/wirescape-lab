// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { addModuleAt, boot, knob, settle, state } from './helpers';

// Shape LFO (`essentials.shape_lfo`, brief H Part 2): the 'shapelfo' pane, its shape strip and dice,
// and the generic controls the card shows by `visibleWhen`. Needs the regenerated catalogue.
const TYPE = 'essentials.shape_lfo';

const params = async (page: Page, id: number): Promise<Record<string, number>> =>
  (await state(page)).modules.find((m: any) => m.id === id)?.parameters ?? {};

// The engine's hello.catalogue declares these (S0 fixture); the static wirescape_modules.json
// carries no readouts, so a test that needs the subscription adds them as the real engine would.
const R = (id: string, name: string, minimum: number, maximum: number, decimals: number, unit = '') =>
  ({ id, name, unit, minimum, maximum, hint: 0, decimals });
const READOUTS = [
  R('phase', 'Phase', 0, 1, 3), R('value', 'Value', -1, 1, 3), R('pos', 'Step', 0, 15, 0), R('cycle_s', 'Cycle', 0, 6000, 3, 's'),
  R('pat0', 'P0', 0, 16777215, 0), R('pat1', 'P1', 0, 16777215, 0), R('pat2', 'P2', 0, 16777215, 0), R('pat3', 'P3', 0, 16777215, 0),
];

async function loadBare(page: Page, withReadouts = false, parameters?: Record<string, number>): Promise<void> {
  await boot(page);
  if (withReadouts) {
    await page.evaluate(({ type, readouts }) => {
      const api = window.__wirescapeTest;
      api.registry.replace(api.registry.all.map((d: any) => d.id === type ? { ...d, readouts } : d));
    }, { type: TYPE, readouts: READOUTS });
  }
  await page.evaluate(({ type, parameters }) => window.__wirescapeTest.load({
    format: 'wirescape.native.patch', version: 2,
    modules: [{ id: 1, module: type, ...(parameters ? { parameters } : {}) }], connections: [],
    ui: { positions: { 1: [80, 60] }, view: { x: 0, y: 0, zoom: 1 } },
  }, 'Shape LFO'), { type: TYPE, parameters });
  await settle(page);
}

test('rate: caption RATE with a DIV jack; Sync shows divisions, 1/8T writes 15, Hz shows the rate knob instead', async ({ page }) => {
  await boot(page);
  const id = await addModuleAt(page, TYPE, 80, 60);
  const division = page.getByTestId(`select-${id}-division`);
  await expect(page.getByTestId(`seg-${id}-sync-1`)).toHaveAttribute('aria-checked', 'true');
  await expect(division).toBeVisible();
  await expect(division).toHaveValue('5');
  // Owner decision 2026-12-07: the dropdown caption reads RATE (as Ableton does); its rail jack reads DIV.
  await expect(page.getByTestId(`module-${id}`).locator('.select-row[data-param="division"] > .control-caption')).toHaveText('Rate');
  await expect(page.getByTestId(`param-port-${id}-division`).locator('.port-label')).toHaveText('Div');
  await expect(page.getByTestId(`param-port-${id}-rate`).locator('.port-label')).toHaveText('Rate');
  await expect(division.locator('option:checked')).toHaveText('1');
  await expect(page.getByTestId(`slfo-label-${id}`)).toHaveText('1 bar');
  await expect(knob(page, id, 'rate')).toBeHidden();

  await division.selectOption({ label: '1/8T' });
  await expect.poll(async () => (await params(page, id)).division).toBe(15);
  await expect(page.getByTestId(`slfo-label-${id}`)).toHaveText('1/8T');

  await page.getByTestId(`seg-${id}-sync-0`).click();
  await expect.poll(async () => (await params(page, id)).sync).toBe(0);
  await expect(knob(page, id, 'rate')).toBeVisible();
  await expect(division).toBeHidden();
  await expect(page.getByTestId(`slfo-label-${id}`)).toHaveText('1.00 Hz');
});

test('Slower: three minutes a cycle, synced or free, and the display says so', async ({ page }) => {
  await loadBare(page, true);
  const label = page.getByTestId('slfo-label-1'), slow = page.getByTestId('select-1-slow');
  await expect(slow).toHaveValue('0');
  await slow.selectOption({ label: '÷8' });
  await expect.poll(async () => (await params(page, 1)).slow).toBe(3);
  await expect(label).toHaveText('8 bars');
  await page.getByTestId('select-1-division').selectOption({ label: '1/8T' });
  await expect(label).toHaveText('1/8T ÷8');
  await page.getByTestId('select-1-division').selectOption({ label: '16' });
  await page.evaluate(() => { window.__wirescapeTest.engine.readoutValues[1] = { phase: 0.25, cycle_s: 256 }; });
  await expect(label).toHaveText('128 bars · 4 min 16 s');
  await page.getByTestId('seg-1-sync-0').click();
  await expect(label).toHaveText('0.13 Hz · 8.00 s');
  await loadBare(page, false, { sync: 0, rate: 32 / 180, slow: 5 });
  await expect(label).toHaveText('0.0056 Hz · 3 min');
  // An old patch has no `slow` and reads as before.
  await loadBare(page);
  await expect(page.getByTestId('slfo-label-1')).toHaveText('1 bar');
});

test('shape strip: Random steps shows Steps, Change and Levels; the dice is one undo step', async ({ page }) => {
  await loadBare(page);
  await expect(page.getByTestId('slfo-shape-1-0')).toHaveAttribute('aria-checked', 'true');
  await expect(page.getByTestId('slfo-shape-1-0').locator('xpath=..').getByRole('radio')).toHaveCount(7);
  await expect(page.getByTestId('slfo-dice-1')).toBeHidden();
  await expect(knob(page, 1, 'steps')).toBeHidden();
  await expect(knob(page, 1, 'skew')).toBeHidden();

  await page.getByTestId('slfo-shape-1-1').click();
  expect((await params(page, 1)).shape).toBe(1);
  await expect(knob(page, 1, 'skew')).toBeVisible();

  await page.getByTestId('slfo-shape-1-5').click();
  expect((await params(page, 1)).shape).toBe(5);
  await expect(page.getByTestId('slfo-shape-1-5')).toHaveAttribute('aria-checked', 'true');
  await expect(page.getByTestId('slfo-shape-1-1')).toHaveAttribute('aria-checked', 'false');
  await expect(knob(page, 1, 'skew')).toBeHidden();
  await expect(knob(page, 1, 'steps')).toBeVisible();
  await expect(knob(page, 1, 'change')).toBeVisible();
  await expect(page.getByTestId('select-1-levels')).toBeVisible();
  await expect(page.getByTestId('slfo-dice-1')).toBeVisible();

  await page.evaluate(() => window.__wirescapeTest.flushHistory());
  const before = (await params(page, 1)).seed ?? 0;
  await page.getByTestId('slfo-dice-1').click();
  const seed = (await params(page, 1)).seed;
  expect(seed).toBeGreaterThanOrEqual(1);
  expect(seed).toBeLessThanOrEqual(65535);
  expect(seed).not.toBe(before);
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
  await page.evaluate(() => window.__wirescapeTest.undo());
  const undone = await params(page, 1);
  expect(undone.seed ?? 0).toBe(before);
  expect(undone.shape).toBe(5); // only the seed write was undone
  await page.evaluate(() => window.__wirescapeTest.undo());
  await expect(page.getByTestId('slfo-shape-1-1')).toHaveAttribute('aria-checked', 'true');
});

test('a bare patch keeps every default and the pane writes nothing', async ({ page }) => {
  await loadBare(page);
  await expect(page.getByTestId('slfo-1')).toBeVisible();
  await expect(page.getByTestId('slfo-shape-1-0')).toHaveAttribute('aria-checked', 'true');
  await expect(page.getByTestId('seg-1-sync-1')).toHaveAttribute('aria-checked', 'true');
  await expect(page.getByTestId('select-1-division')).toHaveValue('5');
  await expect(knob(page, 1, 'depth')).toBeVisible();
  await expect(knob(page, 1, 'offset')).toBeVisible();
  await expect(knob(page, 1, 'phase')).toBeVisible();
  await expect(knob(page, 1, 'rate')).toBeHidden();
  await expect(knob(page, 1, 'steps')).toBeHidden();
  await expect(page.getByTestId('slfo-dice-1')).toBeHidden();
  // Hidden by the panel: the pane draws shape; seed and clock_ppq stay saved and automatable.
  for (const p of ['shape', 'seed', 'clock_ppq'])
    await expect(page.getByTestId('module-1').locator(`.panel-controls [data-param="${p}"]`)).toHaveCount(0);
  // No playhead before a readout arrives.
  await expect(page.getByTestId('slfo-1')).not.toHaveAttribute('data-phase', /./);
  await settle(page, 10);
  expect(await params(page, 1)).toEqual({});
});

test('readouts drive the playhead, step and label; the generic rows stay hidden', async ({ page }) => {
  await loadBare(page, true);
  await expect.poll(() => page.evaluate(() => {
    const s = window.__wirescapeTest.engine.readoutSubscriptions; return s[s.length - 1] ?? null;
  })).toEqual([1]);
  // Every slot q = 63 (+1): each packed word is 63 * (1 + 2^6 + 2^12 + 2^18) = 16777215.
  await page.evaluate(() => {
    window.__wirescapeTest.engine.readoutValues[1] = {
      phase: 0.25, value: 1, pos: 2, cycle_s: 2, pat0: 16777215, pat1: 16777215, pat2: 16777215, pat3: 16777215,
    };
  });
  const pane = page.getByTestId('slfo-1');
  await expect(pane).toHaveAttribute('data-phase', '0.25');
  await expect(pane).toHaveAttribute('data-pos', '2');
  await expect(pane).toHaveAttribute('data-pattern', 'live');
  await expect(page.getByTestId('slfo-label-1')).toHaveText('1 bar · 2.00 s');
  await expect(page.getByTestId('readouts-1')).toBeHidden();
  expect(JSON.stringify(await state(page))).not.toContain('cycle_s');
});
