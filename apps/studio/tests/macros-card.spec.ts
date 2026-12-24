// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, settle, state, knob } from './helpers';
import type { Connection, PatchV2 } from '../src/patch/types';

/** Macros card (workshop macros item): 4 + 4 knobs, eight inputs, targets in words, pages 9-16 and 17-24. */
const mod = (from: number, port: string, to: number, param: string, amount = .5): Connection =>
  ({ kind: 'modulation', from: { module: from, port }, to: { module: to, port: param }, amount });
const oscRows = Array.from({ length: 8 }, (_, i) => ({ pattern: `/zones/macro/${i + 1}`, label: i ? '' : 'Brightness fader',
  argument: 0, kind: 'cv', input_min: 0, input_max: 1, output_min: 0, output_max: 1, smoothing_ms: 5, timeout_ms: 0, stale: 'hold' }));
const fixture = (): PatchV2 => ({
  format: 'wirescape.native.patch', version: 2,
  modules: [
    { id: 1, module: 'essentials.macro', data: { labels: { page: 'Zones', rows: [{ name: 'Brightness' }, ...Array(7).fill({ name: '' })] } } },
    { id: 2, module: 'essentials.lfo' }, { id: 3, module: 'essentials.lfo' }, { id: 4, module: 'essentials.vcf' },
    { id: 5, module: 'essentials.scale_offset' }, { id: 6, module: 'osc.in', config: { port: 9000, lan: false, rows: oscRows } },
    { id: 7, module: 'essentials.macro' },
  ],
  connections: [mod(6, 'row1', 1, 'knob1', 1), mod(1, 'out1', 2, 'rate'), mod(1, 'out1', 2, 'depth'), mod(1, 'out1', 3, 'rate'),
    mod(1, 'out1', 4, 'cutoff'), mod(1, 'out1', 4, 'resonance'),
    { kind: 'signal', from: { module: 1, port: 'out8' }, to: { module: 5, port: 'control' } }, mod(5, 'control', 3, 'depth')],
  ui: { positions: { '1': [20, 20], '2': [760, 20], '3': [760, 600], '4': [1250, 20], '5': [1250, 700], '6': [20, 1000], '7': [20, 520] },
    labels: { '4': 'A very long filter name for the third pad voice' }, view: { x: 0, y: 0, zoom: 1 } },
});
async function setup(page: Page, p = fixture()) {
  await boot(page);
  await page.evaluate(p => window.__wirescapeTest.load(p, 'Macros'), p);
  await settle(page);
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
}
const to = (page: Page, id: number, k: number) => page.getByTestId(`macro-to-${id}-knob${k}`);
const from = (page: Page, id: number, k: number) => page.getByTestId(`macro-from-${id}-knob${k}`);

test('eight knobs sit in two rows of four, with all eight inputs and outputs on the rails', async ({ page }) => {
  await setup(page);
  const tops = await page.getByTestId('module-7').locator('.macro-cell').evaluateAll(n => n.map(e => Math.round(e.getBoundingClientRect().top)));
  expect(tops).toHaveLength(8);
  expect(new Set(tops.slice(0, 4)).size).toBe(1);
  expect(new Set(tops.slice(4)).size).toBe(1);
  expect(tops[4]).toBeGreaterThan(tops[0]);
  for (let k = 1; k <= 8; k++) {
    await expect(page.getByTestId(`param-port-7-knob${k}`)).toBeVisible();
    await expect(page.getByTestId(`port-7-output-out${k}`)).toBeVisible();
  }
});

test('targets are named under the knob, through Scale/Offset too, and follow the patch', async ({ page }) => {
  await setup(page);
  await expect(to(page, 1, 1)).toContainText('Rate LFO #2');
  await expect(to(page, 1, 1)).toContainText('Depth LFO #2');
  await expect(to(page, 1, 1)).toContainText('+2 more');
  await to(page, 1, 1).locator('.macro-more').click();
  await expect(to(page, 1, 1)).toContainText('Cutoff A very long filter name for the third pad voice');
  await expect(to(page, 1, 8)).toHaveText('Depth LFO #3');
  await expect(to(page, 1, 2)).toHaveText('not mapped');
  await expect(from(page, 1, 1)).toHaveText('from OSC Brightness fader');
  await expect(from(page, 1, 2)).toBeHidden();
  // Live edits: a new cable and a rename show without a reload.
  await page.evaluate(() => window.__wirescapeTest.addMapping({ module: 7, port: 'out2' }, { module: 2, port: 'offset' }));
  await settle(page);
  await expect(to(page, 7, 2)).toHaveText('Offset LFO #2');
  await page.evaluate(() => window.__wirescapeTest.undo());
  await settle(page);
  await expect(to(page, 7, 2)).toHaveText('not mapped');
});

test('no text reaches the next knob, and the card grows to hold it', async ({ page }) => {
  await setup(page);
  await to(page, 1, 1).locator('.macro-more').click();
  await page.getByTestId('map-mode-btn').click();
  const bad = await page.getByTestId('module-1').evaluate(card => {
    const c = card.getBoundingClientRect(), cells = [...card.querySelectorAll('.macro-cell')].map(e => e.getBoundingClientRect());
    const out: string[] = [];
    card.querySelectorAll<HTMLElement>('.macro-cell').forEach((e, i) => {
      if (e.scrollWidth > e.clientWidth + 1) out.push(`cell ${i + 1} overflows`);
      if (cells[i].bottom > c.bottom) out.push(`cell ${i + 1} leaves the card`);
      const badge = e.querySelector<HTMLElement>('[data-map-source]');
      if (badge && parseFloat(getComputedStyle(badge, '::after').width) > cells[i].width) out.push(`badge ${i + 1} too wide`);
    });
    cells.forEach((r, i) => { if (i % 4 < 3 && r.right > cells[i + 1].left) out.push(`cell ${i + 1} touches the next`); });
    return out;
  });
  expect(bad).toEqual([]);
});

test('a second Macros is 9-16, a third 17-24, and none of them moves another', async ({ page }) => {
  const p = fixture();
  p.ui!.labels = {};
  await setup(page, p);
  await expect(page.getByTestId('module-title-1')).toHaveText('Zones');
  await expect(page.getByTestId('module-title-7')).toHaveText('Macros 2');
  await expect(knob(page, 1, 'knob1').locator('.control-label')).toHaveText('1 · Brightness');
  await expect(knob(page, 7, 'knob1').locator('.control-label')).toHaveText('Knob 9');
  await expect(page.getByTestId('param-port-7-knob8')).toContainText('Knob 16');
  await expect(page.getByTestId('port-7-output-out8')).toContainText('Out 16');
  await page.getByTestId('mappings-btn').click();
  await expect(page.getByTestId('mappings-add-page')).toHaveText('Add Macros 17–24');
  await page.getByTestId('mappings-add-page').click();
  await expect(page.getByTestId('module-title-8')).toHaveText('Macros 3');
  await expect(knob(page, 8, 'knob8').locator('.control-label')).toHaveText('Knob 24');
  const before = await state(page);
  await page.evaluate(() => window.__wirescapeTest.engine.setParam(8, 'knob1', .7));
  const s = await state(page);
  expect(s.connections).toEqual(before.connections);
  expect(s.modules.find((m: any) => m.id === 1)).toEqual(before.modules.find((m: any) => m.id === 1));
  // Nothing is stored for the numbers: loading the saved patch gives them again, and shows every page.
  await page.evaluate(p => window.__wirescapeTest.load(p, 'again'), s);
  await settle(page);
  await expect(page.getByTestId('module-title-8')).toHaveText('Macros 3');
});

test('a page an older Studio hid is drawn again; the patch itself is unchanged', async ({ page }) => {
  const p = fixture();
  p.ui!.mappingNodes = [7];
  await setup(page, p);
  await expect(page.getByTestId('module-7')).toBeVisible();
  expect(await state(page)).toEqual(p);
});

test('map mode does not take an OSC address that already moves another knob; it offers it', async ({ page }) => {
  await setup(page);
  const emit = (address: string) => page.evaluate(address => (window.__wirescapeTest.engine as any)
    .emitController([{ kind: 'osc', t: 1, args: [.5], address, matched: true, port: 9000 }]), address);
  const into = async () => (await state(page)).connections.filter((c: any) => c.to.module === 7);
  await page.getByTestId('map-mode-btn').click();
  await knob(page, 7, 'knob1').click();
  await emit('/zones/macro/1'); // a running sequencer, not the user's hand
  await settle(page);
  expect(await into()).toEqual([]);
  await expect(page.getByTestId('map-share')).toHaveText('Use /zones/macro/1 too');
  await expect(page.getByTestId('map-share')).toHaveAttribute('title', /already moves Zones · Brightness/);
  await emit('/zones/macro/5'); // free: learned at once, as before
  await expect.poll(into).toEqual([mod(6, 'row5', 7, 'knob1', 1)]);
  await knob(page, 7, 'knob2').click();
  await emit('/zones/macro/1');
  await page.getByTestId('map-share').click();
  await expect.poll(async () => (await into()).at(-1)).toEqual(mod(6, 'row1', 7, 'knob2', 1));
});

test('a CC learned on both pages says what else it moves', async ({ page }) => {
  await setup(page);
  for (const id of [1, 7]) {
    await knob(page, id, 'knob3').click({ button: 'right' });
    await page.getByTestId('context-midi').click();
    await page.evaluate(() => window.__wirescapeTest.engine.emitMidiCc('Arturia KeyStep|midi:0', 1, 21, 99));
    await page.getByTestId('learn-confirm').click();
    await settle(page);
  }
  await expect(page.getByTestId('toast').filter({ hasText: 'it also moves Zones · Knob 3' })).toBeVisible();
});
