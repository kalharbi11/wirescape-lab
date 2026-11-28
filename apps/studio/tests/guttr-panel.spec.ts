// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot, settle } from './helpers';

// PROMO GUTTR (#772, owner-reviews): review screenshots of the promoted GUTTR card and panel.
// Evidence only: it loads the module from the generated catalogue and writes PNGs with
// testInfo.outputPath so `/dev-run studio` uploads them. It asserts no panel behaviour.
for (const theme of ['light', 'dark'] as const) {
  test(`guttr card renders, ${theme}`, async ({ page }, testInfo) => {
    const errors: string[] = [];
    page.on('pageerror', e => errors.push(e.message));
    await boot(page);
    await page.evaluate(t => { document.documentElement.dataset.theme = t; }, theme);
    await page.evaluate(() => window.__wirescapeTest.load({
      format: 'wirescape.native.patch', version: 2,
      modules: [{ id: 1, module: 'guttr' }], connections: [],
      ui: { positions: { 1: [60, 60] }, view: { x: 0, y: 0, zoom: 1 } },
    }, 'GUTTR'));
    await settle(page, 6);
    const card = page.getByTestId('module-1');
    await expect(card).toBeVisible();
    const png = testInfo.outputPath(`guttr-${theme}.png`);
    await card.screenshot({ path: png });
    await testInfo.attach(`GUTTR card, ${theme}`, { path: png, contentType: 'image/png' });
    expect(errors).toEqual([]);
  });
}
