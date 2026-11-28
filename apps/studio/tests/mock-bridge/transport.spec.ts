// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot } from '../helpers';
import { mockBridge } from './bridge';

test('RealEngine gates the transport control on the capability and shows acknowledged status', async ({ page }) => {
  await mockBridge(page);
  await boot(page);
  await expect.poll(() => page.evaluate(() => typeof window.__wirescapeTest.engine.setTransport)).toBe('function');
  const bpm = page.getByTestId('transport-bpm');
  const play = page.getByTestId('transport-play');
  await expect(bpm).toHaveValue('120');
  await bpm.fill('90'); await bpm.press('Enter');
  await expect(bpm).toHaveValue('90');
  await play.click();
  await expect(play).toHaveText('PLAY');
  const sent = await page.evaluate(() => (window as any).__mockBridge.sent
    .filter((x: any) => x.type === 'setTransport').map((x: any) => ({ bpm: x.bpm, playing: x.playing })));
  expect(sent).toEqual([{ bpm: 90 }, { playing: false }].map(x => ({ bpm: undefined, playing: undefined, ...x })));
});

test('old engine without the transport capability: no control, no command', async ({ page }) => {
  await mockBridge(page, { noTransport: true });
  await boot(page);
  await expect.poll(() => page.evaluate(() => window.__wirescapeTest.engine.state ?? 'real')).toBeTruthy();
  expect(await page.evaluate(() => typeof window.__wirescapeTest.engine.setTransport)).toBe('undefined');
  await expect(page.getByTestId('transport-bpm')).toHaveCount(0);
  await expect(page.getByTestId('transport-play')).toHaveCount(0);
});

test('a refused setTransport leaves the displayed host tempo unchanged', async ({ page }) => {
  await mockBridge(page, { transportBusy: true });
  await boot(page);
  const bpm = page.getByTestId('transport-bpm');
  await expect(bpm).toHaveValue('120');
  await bpm.fill('90'); await bpm.press('Enter');
  await expect(bpm).toHaveValue('120');
});
