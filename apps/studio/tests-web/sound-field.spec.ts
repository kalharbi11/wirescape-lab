// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';

// Sound Field on the real browser engine: its built-in recordings sound, its grains reach the pane as readouts, and the
// field is played by mouse and by two fingers. Set SF_SHOTS to a folder to keep screenshots.
declare const process: { env: Record<string, string | undefined> };
const SHOTS = process.env.SF_SHOTS;

const patch = (parameters: Record<string, number> = {}, zoom = 1) => ({
  format: 'wirescape.native.patch', version: 2,
  modules: [{ id: 1, module: 'essentials.sound_field', version: 1, parameters }, { id: 2, module: 'essentials.output', version: 2 }],
  connections: [{ kind: 'signal', from: { module: 1, port: 'left' }, to: { module: 2, port: 'audio' } }],
  outputs: [{ module: 2, port: 'audio', bus_channel: 0 }, { module: 2, port: 'audio', bus_channel: 1 }],
  ui: { positions: { '1': zoom < 1 ? [20, 220] : [60, 30], '2': [860, 60] }, view: { x: 0, y: 0, zoom } },
});
const boot = async (page: Page) => {
  await page.goto('./');
  await page.getByTestId('web-start').click();
  await expect(page.locator('body')).toHaveAttribute('data-ready', 'true');
};
const load = (page: Page, parameters?: Record<string, number>, zoom?: number) =>
  page.evaluate(p => (window as any).__wirescapeTest.load(p, 'Field'), patch(parameters, zoom));
const readouts = (page: Page): Promise<Record<string, number>> =>
  page.evaluate(() => (window as any).__wirescapeTest.ticker.last?.readouts?.[1] ?? {});
const peak = (page: Page): Promise<number> => page.evaluate(() => (window as any).__wirescapeWeb.peak);
const spot = async (page: Page, x: number, y: number) => {
  const b = (await page.getByTestId('sf-field-1').boundingBox())!;
  return { x: b.x + x * b.width, y: b.y + y * b.height };
};
test('plays by itself, shows its grains, and a dragged cloud reaches the engine', async ({ page }) => {
  await boot(page);
  await load(page);
  await expect(page.getByTestId('sf-1')).toBeVisible();
  await expect.poll(() => peak(page)).toBeGreaterThan(0.001);
  const first = (await expect.poll(async () => (await readouts(page)).g1 ?? 0).toBeGreaterThan(0), (await readouts(page)).g1);
  await expect.poll(async () => (await readouts(page)).g1).not.toBe(first);

  const a = await spot(page, 0.22, 0.24), b = await spot(page, 0.5, 0.2);
  await page.mouse.move(a.x, a.y);
  await page.mouse.down();
  await page.mouse.move(b.x, b.y, { steps: 8 });
  await page.mouse.up();
  await expect.poll(async () => ((await readouts(page)).p1 & 2047) / 2047).toBeGreaterThan(0.4);
  if (SHOTS) {
    await page.waitForTimeout(4000);
    await page.screenshot({ path: `${SHOTS}/real-engine.png` });
  }
  // A freshly opened patch subscribes again.
  await load(page, { c1_x: 0.8, drift: 0 });
  await expect.poll(async () => Math.round(((await readouts(page)).p1 & 2047) / 204.7)).toBe(8);
});

test('two fingers move two clouds on a phone', async ({ browser, browserName, baseURL }) => {
  test.skip(browserName !== 'chromium', 'raw touch input needs the Chromium protocol');
  const context = await browser.newContext({ viewport: { width: 390, height: 844 }, hasTouch: true, isMobile: true, deviceScaleFactor: 2, baseURL });
  const page = await context.newPage();
  await boot(page);
  await load(page, { drift: 0, c3_level: 0.6 }, 0.5);
  await expect(page.getByTestId('sf-field-1')).toBeVisible();
  const cdp = await context.newCDPSession(page);
  const from = [await spot(page, 0.22, 0.24), await spot(page, 0.34, 0.8)];
  const to = [await spot(page, 0.4, 0.2), await spot(page, 0.5, 0.6)];
  const points = (k: number) => from.map((f, i) => ({ x: f.x + (to[i].x - f.x) * k, y: f.y + (to[i].y - f.y) * k, id: i }));
  await cdp.send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: points(0) });
  for (let i = 1; i <= 8; i++) await cdp.send('Input.dispatchTouchEvent', { type: 'touchMove', touchPoints: points(i / 8) });
  await cdp.send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
  await expect.poll(async () => (await readouts(page)).p1 & 2047).toBeGreaterThan(0.36 * 2047);
  await expect.poll(async () => (await readouts(page)).p3 & 2047).toBeGreaterThan(0.46 * 2047);
  if (SHOTS) {
    await page.waitForTimeout(3000);
    await page.screenshot({ path: `${SHOTS}/real-engine-phone.png` });
  }
  await context.close();
});
