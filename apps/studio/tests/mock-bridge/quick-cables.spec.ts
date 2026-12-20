// SPDX-License-Identifier: GPL-3.0-only
import { expect, test, type Page } from '@playwright/test';
import { boot, state } from '../helpers';
import { mockBridge } from './bridge';

/** patching-flow P2/P3: quick cables apply in order, none is lost, and waiting ones share one rebuild. */

const patch = {
  format: 'wirescape.native.patch', version: 2,
  modules: [
    { id: 1, module: 'essentials.vco' }, { id: 2, module: 'essentials.vca' },
    { id: 3, module: 'essentials.vca' }, { id: 4, module: 'essentials.vca' },
    { id: 5, module: 'essentials.output' },
  ],
  connections: [],
};
const want = [[1, 2], [1, 3], [1, 4], [2, 5], [1, 5]].map(([a, b]) => ({
  kind: 'signal', from: { module: a, port: 'audio' }, to: { module: b, port: 'audio' },
}));
const key = (c: any) => `${c.from.module}:${c.from.port}>${c.to.module}:${c.to.port}`;
const docCables = async (page: Page) => (await state(page)).connections.map(key).sort();
const engineCables = async (page: Page) =>
  ((await page.evaluate(() => (window as any).__mockBridge.getGraph())).connections as any[]).map(key).sort();
const sentSince = (page: Page, from: number) =>
  page.evaluate(n => ((window as any).__mockBridge.sent as any[]).slice(n).map(m => m.type), from);

async function setup(page: Page, applyGraph: boolean): Promise<number> {
  await mockBridge(page, { applyGraph });
  await boot(page);
  await expect(page.getByTestId('status-engine')).toHaveText('engine: real');
  await page.evaluate(p => window.__wirescapeTest.load(p), patch);
  await expect.poll(async () => (await page.evaluate(() => (window as any).__mockBridge.getGraph())).modules.length).toBe(5);
  await page.evaluate(() => (window as any).__mockBridge.setDelay(120));
  return page.evaluate(() => (window as any).__mockBridge.sent.length);
}

test('five quick cables all land, and the four that waited go as one applyGraph', async ({ page }) => {
  const from = await setup(page, true);
  await page.evaluate(cs => { for (const c of cs) window.__wirescapeTest.connect(c); }, want);
  const all = want.map(key).sort();
  await expect.poll(() => engineCables(page)).toEqual(all);
  expect(await docCables(page)).toEqual(all);
  const types = (await sentSince(page, from)).filter(t => t === 'connect' || t === 'applyGraph');
  expect(types).toEqual(['connect', 'applyGraph']);
});

test('without applyGraph the cables still land one by one, in order', async ({ page }) => {
  const from = await setup(page, false);
  await page.evaluate(cs => { for (const c of cs) window.__wirescapeTest.connect(c); }, want);
  const all = want.map(key).sort();
  await expect.poll(() => engineCables(page)).toEqual(all);
  expect(await docCables(page)).toEqual(all);
  expect((await sentSince(page, from)).filter(t => t === 'connect')).toHaveLength(5);
});

test('a refused batch is retried edit by edit, so only the bad cable is lost', async ({ page }) => {
  await setup(page, true);
  await page.evaluate(() => (window as any).__mockBridge.refuseNext('applyGraph', 'refused'));
  await page.evaluate(cs => { for (const c of cs) window.__wirescapeTest.connect(c); }, want);
  const all = want.map(key).sort();
  await expect.poll(() => engineCables(page)).toEqual(all);
  expect(await docCables(page)).toEqual(all);
});

test('a "busy" refusal (a replaced module still fading) is retried, not rolled back', async ({ page }) => {
  await setup(page, true);
  await page.evaluate(() => (window as any).__mockBridge.refuseNext('connect', 'busy'));
  await page.evaluate(c => window.__wirescapeTest.connect(c), want[0]);
  await expect.poll(() => engineCables(page)).toEqual([key(want[0])]);
  expect(await docCables(page)).toEqual([key(want[0])]);
});
