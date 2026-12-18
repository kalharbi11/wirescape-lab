// SPDX-License-Identifier: GPL-3.0-only
/** Any control output to any modulatable parameter, drawn as a label instead of a cable (item `mapping`).
 * FakeEngine, devices off; `app/local/mapping_check.py` covers the engine side. */
import { test, expect, type Page } from '@playwright/test';
import { boot, settle, state } from './helpers';
import type { Connection, PatchV2 } from '../src/patch/types';

const mod = (a: number, port: string, b: number, param: string, amount: number): Connection =>
  ({ kind: 'modulation', from: { module: a, port }, to: { module: b, port: param }, amount });
const patch = (connections: Connection[] = [], ui: Record<string, unknown> = {}): PatchV2 => ({
  format: 'wirescape.native.patch', version: 2,
  modules: [
    { id: 1, module: 'essentials.lfo' },
    { id: 2, module: 'guttr', parameters: { size: .5, vowel: .4 } },
    { id: 3, module: 'essentials.macro', parameters: { knob1: .5 } },
    { id: 4, module: 'essentials.chord' },
  ],
  connections,
  ui: { positions: { 1: [0, 20], 2: [640, 20], 3: [0, 640], 4: [1650, 20] }, labels: {}, view: { x: 230, y: 60, zoom: .62 }, ...ui },
} as PatchV2);
async function setup(page: Page, p = patch()) {
  await boot(page);
  await page.evaluate(x => window.__wirescapeTest.load(x, 'Map'), p as any);
  await settle(page);
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
}
const mods = async (page: Page) => (await state(page)).connections.filter((c: Connection) => c.kind === 'modulation');
const views = async (page: Page) => Object.values((await state(page)).ui?.mappingView ?? {});
// `:visible` goes by the box, which Chromium still reports for a hidden SVG group.
const cables = (page: Page) => page.locator('.cable-group:not([style*="none"])');
const chips = (page: Page, param: string) => page.getByTestId(`map-chip-2-${param}`);
const mapFrom = async (page: Page, jack: string, target: () => Promise<void>) => {
  await page.getByTestId(jack).click({ button: 'right' });
  await page.getByTestId('context-map').click();
  await target();
  await settle(page);
};
const lfoTo = (page: Page, param: string) => mapFrom(page, 'port-1-output-control', () =>
  page.locator(`[data-testid=module-2] [data-param=${param}]:not(.port)`).first().click());

test('an LFO maps to GUTTR throat length, which has no jack in view: a label, no cable, the knob stays put', async ({ page }) => {
  await setup(page);
  await expect(page.getByTestId('port-2-input-size')).toHaveCount(0);
  await lfoTo(page, 'size');
  expect(await mods(page)).toEqual([mod(1, 'control', 2, 'size', .3)]);
  expect((await state(page)).modules.find((m: any) => m.id === 2).parameters.size).toBe(.5);
  await expect(cables(page)).toHaveCount(0);
  await expect(page.getByTestId('port-2-input-size')).toHaveCount(0);
  await expect(chips(page, 'size')).toContainText('LFO');
  await expect(chips(page, 'size')).toContainText('+30%');
  await expect(page.getByTestId('map-strip-1')).toContainText('GUTTR');
  await page.keyboard.press('Control+z');
  expect(await mods(page)).toEqual([]);
  await expect(chips(page, 'size')).toHaveCount(0);
});

test('a knob can be shared: the macro takes the range, the LFO adds to it, and each has its own label', async ({ page }) => {
  await setup(page);
  await mapFrom(page, 'port-3-output-out1', () => page.locator('[data-testid=module-2] .knob-unit[data-param=vowel]').click());
  await lfoTo(page, 'vowel');
  expect((await mods(page)).map((c: Connection) => [c.from.module, c.amount])).toEqual([[3, 1], [1, .3]]);
  await expect(chips(page, 'vowel')).toHaveCount(2);
  // A second control on the same knob adds as well, and does not move the knob's own value.
  const before = (await state(page)).modules.find((m: any) => m.id === 2).parameters.vowel;
  await mapFrom(page, 'port-3-output-out2', () => page.locator('[data-testid=module-2] .knob-unit[data-param=vowel]').click());
  expect((await mods(page)).at(-1).amount).toBe(.3);
  expect((await state(page)).modules.find((m: any) => m.id === 2).parameters.vowel).toBe(before);
});

test('amount and direction at the knob: drag the label, or open it', async ({ page }) => {
  await setup(page);
  await lfoTo(page, 'vowel');
  const b = (await chips(page, 'vowel').boundingBox())!;
  await page.mouse.move(b.x + b.width / 2, b.y + b.height / 2);
  await page.mouse.down();
  await page.mouse.move(b.x + b.width / 2, b.y + b.height / 2 - 40, { steps: 5 });
  await page.mouse.up();
  const dragged = (await mods(page))[0].amount;
  expect(dragged).toBeGreaterThan(.35);
  await page.keyboard.press('Control+z');
  expect((await mods(page))[0].amount).toBe(.3); // one step back for the whole drag

  await chips(page, 'vowel').click();
  const row = page.getByTestId('map-editor-row');
  await expect(row).toHaveCount(1);
  await row.getByTestId('map-flip').click();
  expect((await mods(page))[0].amount).toBe(-.3);
  await expect(chips(page, 'vowel')).toContainText('30%');
  await row.getByTestId('map-view').click();
  await expect(cables(page)).toHaveCount(1);
  await expect(chips(page, 'vowel')).toHaveCount(0); // one or the other
  await page.getByTestId('map-editor-row').getByTestId('map-view').click();
  await page.mouse.move(5, 5); // off the row, which shows its cable while the pointer is on it
  await expect(cables(page)).toHaveCount(0);
  await expect(chips(page, 'vowel')).toHaveCount(1);
  await page.getByTestId('map-editor-row').getByTestId('map-remove').click();
  expect(await mods(page)).toEqual([]);
});

test('old patch: macro mappings become labels, a cable drawn by hand stays, and opening changes nothing', async ({ page }) => {
  const p = patch([mod(1, 'control', 2, 'vowel', .25), mod(3, 'out1', 2, 'size', 1), mod(3, 'out2', 2, 'pressure', .5)]);
  await setup(page, p);
  await expect(cables(page)).toHaveCount(1);
  await expect(chips(page, 'vowel')).toHaveCount(0);
  await expect(chips(page, 'size')).toHaveCount(1);
  await expect(chips(page, 'pressure')).toHaveCount(1);
  const after = await state(page);
  expect(after.connections).toEqual(p.connections);
  for (const m of p.modules) expect(after.modules.find((x: any) => x.id === m.id).parameters ?? {}).toEqual(m.parameters ?? {});
  expect(after.ui).toEqual(p.ui);
});

test('the panel lists every mapping, and its switch draws the cables again and is remembered', async ({ page }) => {
  await setup(page, patch([mod(1, 'control', 2, 'vowel', .25), mod(3, 'out1', 2, 'size', 1)]));
  await page.getByTestId('mappings-btn').click();
  await expect(page.getByTestId('mapping-row')).toHaveCount(2);
  await expect(cables(page)).toHaveCount(1);
  await page.getByTestId('show-mappings').check();
  await expect(cables(page)).toHaveCount(2);
  const saved = await state(page);
  expect(saved.ui.mappingView).toBeUndefined(); // a view of the app, not of the patch
  await page.reload();
  await page.waitForFunction(() => document.body.dataset.ready === 'true');
  await page.evaluate(x => window.__wirescapeTest.load(x, 'Map'), saved);
  await expect(cables(page)).toHaveCount(2);
});

test('a parameter with no control on the card is picked from a list and named on the card', async ({ page }) => {
  await setup(page);
  await mapFrom(page, 'port-1-output-control', async () => {
    await page.getByTestId('module-4').click({ position: { x: 100, y: 60 } });
    await page.getByTestId('context-inversion').click();
  });
  expect(await mods(page)).toEqual([mod(1, 'control', 4, 'inversion', .3)]);
  await expect(page.getByTestId('map-strip-4')).toContainText('Inversion');
  await expect(page.getByTestId('map-strip-4')).toContainText('LFO');
});

test('labels survive delete and undo, and go with a copy', async ({ page }) => {
  await setup(page);
  await lfoTo(page, 'size');
  expect(await views(page)).toEqual(['label']);
  await page.getByTestId('module-header-1').click();
  await page.keyboard.press('Delete');
  await settle(page);
  expect(await mods(page)).toEqual([]);
  await page.keyboard.press('Control+z');
  await settle(page);
  expect(await mods(page)).toHaveLength(1);
  await expect(cables(page)).toHaveCount(0);
  await page.getByTestId('module-header-1').click();
  await page.getByTestId('module-header-2').click({ modifiers: ['Shift'] });
  await page.keyboard.press('Control+c');
  await page.keyboard.press('Control+v');
  await settle(page);
  expect(await mods(page)).toHaveLength(2);
  await expect(cables(page)).toHaveCount(0);
});

test('Sound Field: the labels follow the chosen cloud, and the card names the rest', async ({ page }) => {
  await setup(page, { ...patch([mod(1, 'out1', 2, 'c1_size', .3), mod(1, 'out2', 2, 'c2_size', .2)]),
    modules: [{ id: 1, module: 'essentials.macro' }, { id: 2, module: 'essentials.sound_field', parameters: { clouds: 2 } }] } as PatchV2);
  await page.getByTestId('sf-chip-2-1').click();
  await expect(chips(page, 'c1_size')).toBeVisible();
  await page.getByTestId('sf-chip-2-2').click();
  await expect(page.getByTestId('map-chips-2-c2_size')).toContainText('+20%');
  await expect(page.getByTestId('map-chips-2-c1_size')).toHaveCount(0);
});
