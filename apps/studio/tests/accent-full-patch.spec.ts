// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot, settle } from './helpers';

// LR-4 (#931): review screenshots of a full patch with the accented GUTTR card beside stock
// cards, once per look. Evidence only, like guttr-panel.spec.ts: it writes PNGs with
// testInfo.outputPath and attaches them. It checks only that GUTTR is the one accented card.
const patch = {
  format: 'wirescape.native.patch', version: 2,
  modules: [
    { id: 1, module: 'guttr' },
    { id: 2, module: 'essentials.vco' },
    { id: 3, module: 'essentials.vcf' },
    { id: 4, module: 'essentials.adsr' },
    { id: 5, module: 'essentials.vca' },
    { id: 6, module: 'essentials.lfo' },
    { id: 7, module: 'essentials.output' },
  ],
  connections: [
    { from: { module: 2, port: 'audio' }, to: { module: 3, port: 'audio' }, kind: 'signal' },
    { from: { module: 3, port: 'low24' }, to: { module: 5, port: 'audio' }, kind: 'signal' },
    { from: { module: 4, port: 'envelope' }, to: { module: 5, port: 'gain_cv' }, kind: 'signal' },
    { from: { module: 5, port: 'audio' }, to: { module: 7, port: 'audio' }, kind: 'signal' },
    { from: { module: 1, port: 'left' }, to: { module: 7, port: 'audio' }, kind: 'signal' },
  ],
  ui: {
    positions: { 1: [40, 40], 2: [1040, 40], 3: [1380, 40], 6: [1760, 40], 4: [1040, 600], 5: [1640, 600], 7: [1960, 600] },
    view: { x: 0, y: 0, zoom: 0.6 },
  },
};

for (const theme of ['light', 'dark'] as const) {
  test(`full patch with accented GUTTR, ${theme}`, async ({ page }, testInfo) => {
    const errors: string[] = [];
    page.on('pageerror', e => errors.push(e.message));
    await page.setViewportSize({ width: 1600, height: 1000 });
    await boot(page);
    await page.evaluate(t => { document.documentElement.dataset.theme = t; }, theme);
    await page.evaluate(p => window.__wirescapeTest.load(p, 'Accent patch'), patch);
    await page.evaluate(() => window.__wirescapeTest.fit());
    await settle(page, 6);
    for (const m of patch.modules) await expect(page.getByTestId(`module-${m.id}`)).toBeVisible();
    // Only GUTTR's card carries accent marks; the stock cards carry none.
    const marked = await page.evaluate(() => [...document.querySelectorAll('[data-accent]')]
      .map(e => e.closest('[data-testid^="module-"]:not([data-testid^="module-header"])')?.getAttribute('data-testid')));
    expect(marked.length).toBeGreaterThanOrEqual(3);
    expect(new Set(marked)).toEqual(new Set(['module-1']));
    const png = testInfo.outputPath(`accent-full-patch-${theme}.png`);
    await page.screenshot({ path: png });
    await testInfo.attach(`Full patch with accented GUTTR, ${theme}`, { path: png, contentType: 'image/png' });
    expect(errors).toEqual([]);
  });
}
