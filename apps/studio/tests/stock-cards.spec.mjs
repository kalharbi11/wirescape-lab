// SPDX-License-Identifier: GPL-3.0-only
import { test } from '@playwright/test';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { boot, settle } from './helpers.ts';

// UI-1 (#784): evidence that stock panels are pixel-identical. Renders every catalogue
// module card (FakeEngine, zoom 1, light and dark) and writes the PNGs to WS_CARD_OUT.
// Run on the PR base and the head in the same job, then
// `node tests-node/compare-cards.mjs <base-dir> <head-dir>` must report zero differences.
const OUT = process.env.WS_CARD_OUT;
const catalogue = JSON.parse(readFileSync(new URL('../public/wirescape_modules.json', import.meta.url), 'utf8'));

for (const theme of ['light', 'dark']) {
  test(`stock cards, ${theme}`, async ({ page }) => {
    test.skip(!OUT, 'set WS_CARD_OUT to a directory to record cards');
    test.setTimeout(240_000);
    const dir = join(OUT, theme);
    mkdirSync(dir, { recursive: true });
    await boot(page);
    await page.evaluate(t => { document.documentElement.dataset.theme = t; }, theme);
    for (const m of catalogue.modules) {
      await page.evaluate(id => window.__wirescapeTest.load({
        format: 'wirescape.native.patch', version: 2,
        modules: [{ id: 1, module: id }], connections: [],
        ui: { positions: { 1: [60, 60] }, view: { x: 0, y: 0, zoom: 1 } },
      }), m.id);
      await settle(page, 4);
      writeFileSync(join(dir, `${m.id}.png`), await page.getByTestId('module-1').screenshot({ animations: 'disabled' }));
    }
  });
}
