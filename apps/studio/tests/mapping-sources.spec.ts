// SPDX-License-Identifier: GPL-3.0-only
/** S-3 (0028): the three mapping sources (MIDI CC learn, OSC learn on the controller stream, a Macro
 * knob mapping) to the same target behave the same: one full-range mapping (I6), one undo step that
 * restores the target (I7), and the same source-independent row in the Mappings panel.
 * FakeEngine, devices off. */
import { test, expect, type Page } from '@playwright/test';
import { boot, settle, state, knob } from './helpers';
import type { PatchV2 } from '../src/patch/types';

const KEYSTEP = 'Arturia KeyStep|midi:0';
const oscRows = () => Array.from({ length: 8 }, (_, i) => ({ pattern: `/ws/knob/${i + 1}`,
  argument: 0, kind: 'cv', input_min: 0, input_max: 1, output_min: 0, output_max: 1, smoothing_ms: 5, timeout_ms: 0, stale: 'hold' }));

// One patch for all three sources: the target is VCF cutoff (id 2); an OSC In and a Macro are present.
const fixture = (): PatchV2 => ({
  format: 'wirescape.native.patch', version: 2,
  modules: [
    { id: 1, module: 'osc.in', config: { port: 9000, lan: false, rows: oscRows() } },
    { id: 2, module: 'essentials.vcf', parameters: { cutoff: 1000, resonance: .5 } },
    { id: 7, module: 'essentials.macro' },
  ],
  connections: [],
  ui: { positions: { '1': [40, 80], '2': [700, 80], '7': [40, 400] }, labels: {}, view: { x: 0, y: 0, zoom: 1 } },
});

const TARGET = { module: 2, param: 'cutoff' };
const cutoff = (s: any) => s.modules.find((m: any) => m.id === TARGET.module).parameters.cutoff;
const modCables = (s: any) => s.connections.filter((c: any) => c.kind === 'modulation');
const mapMode = (page: Page) => page.getByTestId('map-mode-btn');

async function setup(page: Page) {
  await boot(page);
  await page.evaluate(p => window.__wirescapeTest.load(p, 'S3'), fixture());
  await page.evaluate(() => window.__wirescapeTest.zoomTo(1));
  await settle(page);
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
}

const sources: { name: string; learn: (page: Page) => Promise<void> }[] = [
  { name: 'MIDI CC learn', learn: async page => {
    await knob(page, TARGET.module, TARGET.param).click({ button: 'right' });
    await page.getByTestId('context-midi').click();
    await page.evaluate(d => window.__wirescapeTest.engine.emitMidiCc(d, 1, 74, 99), KEYSTEP);
    await page.getByTestId('learn-confirm').click();
  } },
  { name: 'OSC learn', learn: async page => {
    await mapMode(page).click();
    await knob(page, TARGET.module, TARGET.param).click();
    await page.evaluate(() => (window.__wirescapeTest.engine as any)
      .emitController([{ kind: 'osc', t: 1, args: [0.5], address: '/fader/a', matched: false, port: 9000 }]));
  } },
  { name: 'Macro knob mapping', learn: async page => {
    await page.evaluate(p => window.__wirescapeTest.addMapping({ module: 7, port: 'out1' }, { module: p.module, port: p.param }), TARGET);
  } },
];

for (const src of sources) {
  test.describe(src.name, () => {
    test('(a) produces one mapping over the full range (I6)', async ({ page }) => {
      await setup(page);
      await src.learn(page);
      await settle(page);
      const s = await state(page);
      const cables = modCables(s).filter((c: any) => c.to.module === TARGET.module && c.to.port === TARGET.param);
      expect(cables).toHaveLength(1);
      expect(cables[0].amount).toBe(1);
      expect(cutoff(s)).toBe(20); // the parameter minimum: min 0 %, max 100 %
      expect(s.modules.find((m: any) => m.id === 2).parameters.resonance).toBe(.5); // nothing else touched
    });

    test('(b) one undo removes it and restores the target value (I7)', async ({ page }) => {
      await setup(page);
      const before = await state(page);
      const past = await page.evaluate(() => window.__wirescapeTest.historyDepth().past);
      await src.learn(page);
      await settle(page);
      await page.evaluate(() => window.__wirescapeTest.flushHistory());
      expect(await page.evaluate(() => window.__wirescapeTest.historyDepth().past)).toBe(past + 1);
      await page.evaluate(() => window.__wirescapeTest.undo());
      await settle(page);
      const after = await state(page);
      expect(cutoff(after)).toBe(1000);
      expect(modCables(after)).toEqual([]);
      expect(after.connections).toEqual(before.connections);
      expect(after.modules.find((m: any) => m.id === 2)).toEqual(before.modules.find((m: any) => m.id === 2));
    });

    test('(c) the Mappings panel shows one source-independent row: target, full range, not inverted', async ({ page }) => {
      await setup(page);
      await src.learn(page);
      await settle(page);
      await page.getByTestId('mappings-btn').click();
      await expect(page.getByTestId('mappings-panel')).toBeVisible();
      const row = page.getByTestId('mapping-row');
      await expect(row).toHaveCount(1);
      await expect(row.locator('.mapping-target')).toHaveText('VCF · Cutoff');
      await expect(row.locator('.mapping-min')).toHaveValue('0');
      await expect(row.locator('.mapping-max')).toHaveValue('100');
      await expect(row.locator('.mapping-invert')).toHaveAttribute('aria-pressed', 'false');
    });
  });
}
