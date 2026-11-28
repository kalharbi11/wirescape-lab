// SPDX-License-Identifier: GPL-3.0-only
import { expect, test, type Page } from '@playwright/test';
import { boot, settle } from '../helpers';
import { mockBridge } from './bridge';

/**
 * #771 part 1: the Groove Play/Stop button answers every press at once from its own intent. It never
 * waits for telemetry, never replays a stale press, and never drops or bunches a press.
 * Rising-edge commands reach the engine as `setParam <name> 1` then `0`.
 */
const patch = {
  format: 'wirescape.native.patch', version: 2, connections: [],
  modules: [{ id: 1, module: 'sequencing.groove', version: 2, config: { version: 2, bpm: 120,
    tracks: [{ length: 16, armed: false, steps: [{ kind: 'note', key: 60, velocity: 0.8 }, { kind: 'rest' }] },
      { length: 16, armed: false, steps: [{ kind: 'rest' }] }] } }],
};
const telemetry = (page: Page, playhead: [number, number]) =>
  page.evaluate(p => (window as any).__mockBridge.telemetry({ playhead: { 1: p },
    groove: { 1: [{ step: p[0], loop: 1, playing: p[0] >= 0, fired: true }, { step: p[1], loop: 1, playing: false, fired: true }] } }),
  playhead);
/** Per command name, the values the engine received in order. */
const edges = (page: Page, name: string) => page.evaluate(n => ((window as any).__mockBridge.sent as any[])
  .filter(m => m.type === 'setParam' && m.paramId === n).map(m => m.value), name);
const play = (page: Page) => page.getByTestId('groove-play-1');

test.beforeEach(async ({ page }) => {
  await mockBridge(page);
  await boot(page);
  await expect(page.getByTestId('status-engine')).toHaveText('engine: real');
  await page.evaluate(p => window.__wirescapeTest.load(p, 'Groove'), patch);
  await settle(page);
  await page.evaluate(() => {
    const v = window.__wirescapeTest.canvas.viewport;
    const c = document.querySelector('[data-testid="groove-1"]')!.getBoundingClientRect();
    const r = v.rect();
    v.setView(v.view.x - (c.left - r.left) + 40, v.view.y - (c.top - r.top) + 60, 1);
  });
  await settle(page);
});

test('N rapid Stop presses while running send exactly one STOP edge and never restart', async ({ page }) => {
  await telemetry(page, [4, 4]);
  await expect(page.getByTestId('groove-status-1')).toHaveText('PLAYING 1.2.1');
  for (let i = 0; i < 8; i++) await play(page).click();
  await expect(page.getByTestId('groove-status-1')).toHaveText('STOPS at loop end');
  await expect.poll(() => edges(page, 'stop')).toEqual([1, 0]);
  expect(await edges(page, 'run')).toEqual([]);
});

test('rapid presses from stopped, before telemetry answers, alternate start/stop with every edge delivered', async ({ page }) => {
  await telemetry(page, [-1, -1]);
  for (let i = 0; i < 5; i++) await play(page).click(); // telemetry never moves: the view must not wait for it
  // intent: run, stop, run, stop, run
  await expect.poll(() => edges(page, 'run')).toEqual([1, 0, 1, 0, 1, 0]);
  await expect.poll(() => edges(page, 'stop')).toEqual([1, 0, 1, 0]);
});

test('a press answers on press: the button and status change before any telemetry', async ({ page }) => {
  await telemetry(page, [-1, -1]);
  await expect(page.getByTestId('groove-status-1')).toHaveText('STOPPED');
  const t0 = Date.now();
  await play(page).click();
  await expect(play(page)).toHaveClass(/\bon\b/);
  await expect(page.getByTestId('groove-status-1')).toHaveText('PLAYING');
  test.info().annotations.push({ type: 'ui-timing-ms (recorded only)', description: String(Date.now() - t0) });
});
