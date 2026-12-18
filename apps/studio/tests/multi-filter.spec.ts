// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, knob, settle, state } from './helpers';
import { multiFilterQ, multiFilterResp } from '../src/panels/widgets/multiFilterCurve';

const TYPE = 'essentials.multi_filter';
const params = async (page: Page): Promise<Record<string, number>> =>
  (await state(page)).modules.find((m: any) => m.id === 1)?.parameters ?? {};
const picture = (page: Page) => page.getByTestId('filter-1').locator('canvas').evaluate((c: HTMLCanvasElement) => c.toDataURL());

test('the drawn curve has the corner, slope and side of the sound', () => {
  for (const slope of [0, 1]) {
    expect(multiFilterResp(1000, 1000, 0, 0, slope)).toBeCloseTo(-3.01, 1);
    expect(multiFilterResp(1000, 1000, 0, 2, slope)).toBeCloseTo(-3.01, 1);
    expect(multiFilterResp(1000, 1000, 0, 1, slope)).toBeCloseTo(0, 1);
    expect(multiFilterResp(8000, 1000, 0, 0, slope)).toBeCloseTo(slope ? -72.2 : -36.1, 0);
    expect(multiFilterResp(125, 1000, 0, 2, slope)).toBeCloseTo(slope ? -72.2 : -36.1, 0);
    expect(multiFilterResp(8000, 1000, 0, 1, slope)).toBeLessThan(slope ? -30 : -14);
    expect(multiFilterQ(1, slope)).toBeCloseTo(25, 5);
  }
});

test('mode and slope are labelled buttons, and the curve follows them', async ({ page }) => {
  await boot(page);
  await page.evaluate(type => window.__wirescapeTest.load({
    format: 'wirescape.native.patch', version: 2,
    modules: [{ id: 1, module: type }], connections: [],
    ui: { positions: { 1: [80, 60] }, view: { x: 0, y: 0, zoom: 1 } },
  }, 'Filter'), TYPE);
  await settle(page);
  for (const p of ['cutoff', 'resonance', 'drive', 'spread', 'drift', 'track']) await expect(knob(page, 1, p)).toBeVisible();
  let before = await picture(page);
  for (const [label, id, value] of [['Band', 'mode', 1], ['High', 'mode', 2], ['12 dB', 'slope', 0], ['Low', 'mode', 0]] as const) {
    const button = page.getByTestId(`seg-1-${id}-${value}`);
    await expect(button).toHaveText(label);
    await button.click();
    await expect.poll(async () => (await params(page))[id]).toBe(value);
    await expect.poll(() => picture(page)).not.toBe(before);
    before = await picture(page);
  }
});
