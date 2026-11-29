// SPDX-License-Identifier: GPL-3.0-only
import { expect, test } from '@playwright/test';
import { boot, settle, state } from './helpers';

async function setup(page: any) {
  await boot(page);
  await page.evaluate(() => window.__wirescapeTest.addModule('essentials.output'));
  await settle(page);
  await page.evaluate(() => { window.__wirescapeTest.flushHistory(); window.__wirescapeTest.select({ kind: 'modules', ids: [1] }); });
  return page.evaluate(() => ({
    doc: JSON.stringify(window.__wirescapeTest.state()),
    depth: JSON.stringify(window.__wirescapeTest.historyDepth()),
    sel: JSON.stringify(window.__wirescapeTest.selection()),
  }));
}
const snap = (page: any) => page.evaluate(() => ({
  doc: JSON.stringify(window.__wirescapeTest.state()),
  depth: JSON.stringify(window.__wirescapeTest.historyDepth()),
  sel: JSON.stringify(window.__wirescapeTest.selection()),
}));

test('Reload engine keeps document, undo history and selection', async ({ page }) => {
  const before = await setup(page);
  expect(JSON.parse(before.depth).past).toBeGreaterThan(0);
  await page.getByTestId('reload-engine').click();
  await expect(page.getByText('Engine reloaded.')).toBeVisible();
  expect(await snap(page)).toEqual(before);
  await page.evaluate(() => window.__wirescapeTest.undo());
  expect((await state(page)).modules.length).toBe(0);
});

test('a failed Reload engine shows an error with a retry', async ({ page }) => {
  const before = await setup(page);
  await page.evaluate(() => { (window.__wirescapeTest.engineObject() as any).restartFailures = 1; });
  await page.getByTestId('reload-engine').click();
  await expect(page.getByTestId('reload-engine-error')).toBeVisible();
  expect(await snap(page)).toEqual(before);
  await page.getByTestId('reload-engine-retry').click();
  await expect(page.getByTestId('reload-engine-error')).toHaveCount(0);
  await expect(page.getByText('Engine reloaded.')).toBeVisible();
  expect(await snap(page)).toEqual(before);
});
