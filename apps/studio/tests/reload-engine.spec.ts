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

test('Restart engine lives in the status bar next to the engine chip, not the toolbar', async ({ page }) => {
  await boot(page);
  await expect(page.getByTestId('statusbar').getByTestId('reload-engine')).toHaveCount(1);
  await expect(page.locator('.toolbar [data-testid="reload-engine"], header [data-testid="reload-engine"]')).toHaveCount(0);
  const next = await page.evaluate(() =>
    document.querySelector('[data-testid="status-engine"]')?.nextElementSibling?.getAttribute('data-testid'));
  expect(next).toBe('reload-engine');
  await expect(page.getByTestId('reload-engine')).toHaveText('RESTART ENGINE');
  await expect(page.getByTestId('reload-engine')).toHaveAttribute('title', /Restart engine/);
});

test('the button is disabled and says RESTARTING… while a restart runs, and recovers after resolve or reject', async ({ page }) => {
  await boot(page);
  const btn = page.getByTestId('reload-engine');
  for (const outcome of ['resolve', 'reject'] as const) {
    await page.evaluate(o => {
      const eng = window.__wirescapeTest.engineObject() as any;
      (window as any).__finish = undefined;
      eng.restartEngine = () => new Promise<void>((res, rej) => {
        (window as any).__finish = () => (o === 'resolve' ? res() : rej(new Error('boom')));
      });
    }, outcome);
    await btn.click();
    await expect(btn).toBeDisabled();
    await expect(btn).toHaveText('RESTARTING…');
    await page.evaluate(() => (window as any).__finish());
    await expect(btn).toBeEnabled();
    await expect(btn).toHaveText('RESTART ENGINE');
    if (outcome === 'reject') await expect(page.getByTestId('reload-engine-error')).toBeVisible();
  }
});

test('Restart engine keeps document, undo history and selection', async ({ page }) => {
  const before = await setup(page);
  expect(JSON.parse(before.depth).past).toBeGreaterThan(0);
  await page.getByTestId('reload-engine').click();
  await expect(page.getByText('Engine restarted.')).toBeVisible();
  expect(await snap(page)).toEqual(before);
  await page.evaluate(() => window.__wirescapeTest.undo());
  expect((await state(page)).modules.length).toBe(0);
});

test('Dismiss removes the failure box', async ({ page }) => {
  await setup(page);
  await page.evaluate(() => { (window.__wirescapeTest.engineObject() as any).restartFailures = 1; });
  await page.getByTestId('reload-engine').click();
  await expect(page.getByTestId('reload-engine-error')).toBeVisible();
  await page.getByTestId('reload-engine-dismiss').click();
  await expect(page.getByTestId('reload-engine-error')).toHaveCount(0);
});

test('a failed Restart engine shows an error with a retry', async ({ page }) => {
  const before = await setup(page);
  await page.evaluate(() => { (window.__wirescapeTest.engineObject() as any).restartFailures = 1; });
  await page.getByTestId('reload-engine').click();
  await expect(page.getByTestId('reload-engine-error')).toBeVisible();
  expect(await snap(page)).toEqual(before);
  await page.getByTestId('reload-engine-retry').click();
  await expect(page.getByTestId('reload-engine-error')).toHaveCount(0);
  await expect(page.getByText('Engine restarted.')).toBeVisible();
  expect(await snap(page)).toEqual(before);
});
