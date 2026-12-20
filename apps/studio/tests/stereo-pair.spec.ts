// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, settle, state, patch } from './helpers';

/** #178: one gesture connects a stereo pair as two ordinary cables, all or nothing. */

const pairPatch = {
  format: 'wirescape.native.patch', version: 2,
  modules: [{ id: 1, module: 'essentials.chaos_lite' }, { id: 2, module: 'fx.delay' }],
  connections: [],
  ui: { positions: { '1': [80, 120], '2': [1100, 120] }, labels: {}, view: { x: 0, y: 0, zoom: 0.7 } },
};

async function loadPair(page: Page): Promise<void> {
  await boot(page);
  await page.evaluate(p => window.__wirescapeTest.load(p, 'Stereo'), pairPatch);
  await settle(page);
}

const signalCables = async (page: Page) =>
  (await state(page)).connections
    .filter((c: any) => c.kind === 'signal')
    .map((c: any) => `${c.from.module}:${c.from.port}>${c.to.module}:${c.to.port}`)
    .sort();

const occupied = [
  { kind: 'signal', from: { module: 1, port: 'right' }, to: { module: 2, port: 'left' } },
  { kind: 'signal', from: { module: 1, port: 'left' }, to: { module: 2, port: 'right' } },
];
const cableNames = (cs: any[]) => cs
  .filter(c => c.kind === 'signal')
  .map(c => `${c.from.module}:${c.from.port}>${c.to.module}:${c.to.port}`)
  .sort();
const engineCables = (page: Page) => page.evaluate(() =>
  (window.__wirescapeTest.engine as any).conns
    .filter((c: any) => c.kind === 'signal')
    .map((c: any) => `${c.from.module}:${c.from.port}>${c.to.module}:${c.to.port}`).sort());
async function loadOccupied(page: Page): Promise<void> {
  await loadPair(page);
  await page.evaluate(connections => {
    const p = window.__wirescapeTest.state();
    window.__wirescapeTest.load({ ...p, connections }, 'Occupied stereo');
  }, occupied);
  await settle(page);
}

test.describe('stereo pair patching', () => {
  test('descriptor exposes the stereo pair on the ports', async ({ page }) => {
    await loadPair(page);
    await expect(page.getByTestId('port-1-output-left')).toHaveAttribute('data-stereo', 'stereo');
    await expect(page.getByTestId('port-2-input-right')).toHaveAttribute('data-stereo', 'stereo');
  });

  test('the stereo chip makes two ordinary cables that survive save/reload', async ({ page }) => {
    await loadPair(page);
    await patch(page, { module: 1, port: 'left' }, { module: 2, port: 'left' });
    // The first cable is made at once; the chip only offers the other side.
    expect(await signalCables(page)).toEqual(['1:left>2:left']);
    await page.getByTestId('stereo-chip').click();
    await settle(page);
    const want = ['1:left>2:left', '1:right>2:right'];
    expect(await signalCables(page)).toEqual(want);
    await expect(page.getByTestId('stereo-chip')).toHaveCount(0);

    await page.evaluate(() => window.__wirescapeTest.load(window.__wirescapeTest.state()));
    await settle(page);
    expect(await signalCables(page)).toEqual(want);
  });

  test('ignoring the chip keeps one cable, and patching goes on while it shows', async ({ page }) => {
    await loadPair(page);
    await patch(page, { module: 1, port: 'right' }, { module: 2, port: 'right' });
    await expect(page.getByTestId('stereo-chip')).toBeVisible();
    // The next gesture is not blocked: it starts at once and closes the chip.
    await patch(page, { module: 1, port: 'left' }, { module: 2, port: 'left' }, { shift: true });
    await expect(page.getByTestId('stereo-chip')).toHaveCount(0);
    expect(await signalCables(page)).toEqual(['1:left>2:left', '1:right>2:right']);
  });

  test('a click on empty canvas dismisses the chip and changes nothing', async ({ page }) => {
    await loadPair(page);
    await patch(page, { module: 1, port: 'right' }, { module: 2, port: 'right' });
    await page.mouse.click(700, 900);
    await expect(page.getByTestId('stereo-chip')).toHaveCount(0);
    expect(await signalCables(page)).toEqual(['1:right>2:right']);
  });

  test('replacing both occupied inputs through the chip is one Undo/Redo gesture', async ({ page }) => {
    await loadOccupied(page);
    const before = cableNames(occupied);
    expect(await signalCables(page)).toEqual(before);
    expect(await engineCables(page)).toEqual(before);
    await page.evaluate(() => window.__wirescapeTest.flushHistory());
    const depth = await page.evaluate(() => window.__wirescapeTest.historyDepth().past);

    await patch(page, { module: 1, port: 'left' }, { module: 2, port: 'left' });
    await page.getByTestId('stereo-chip').click();
    await settle(page);
    await page.evaluate(() => window.__wirescapeTest.flushHistory());
    const paired = ['1:left>2:left', '1:right>2:right'];
    expect(await signalCables(page)).toEqual(paired);
    expect(await engineCables(page)).toEqual(paired);
    expect(await page.evaluate(() => window.__wirescapeTest.historyDepth().past)).toBe(depth + 1);

    await page.evaluate(() => window.__wirescapeTest.undo());
    await settle(page);
    expect(await signalCables(page)).toEqual(before);
    expect(await engineCables(page)).toEqual(before);
    await page.evaluate(() => window.__wirescapeTest.redo());
    await settle(page);
    expect(await signalCables(page)).toEqual(paired);
    expect(await engineCables(page)).toEqual(paired);
  });

  test('a refused partner keeps the first cable and restores the partner input', async ({ page }) => {
    await loadOccupied(page);
    await page.evaluate(() => {
      const eng = window.__wirescapeTest.engine;
      const connect = eng.connect.bind(eng);
      eng.connect = (c: any) => {
        if (c.from.port === 'right' && c.to.port === 'right') throw new Error('partner refused for test');
        return connect(c);
      };
    });
    await patch(page, { module: 1, port: 'left' }, { module: 2, port: 'left' });
    await page.getByTestId('stereo-chip').click();
    await settle(page);
    // The first cable was its own gesture and stays; the partner input keeps what it had.
    const want = ['1:left>2:left', '1:left>2:right'];
    expect(await signalCables(page)).toEqual(want);
    expect(await engineCables(page)).toEqual(want);
    await expect(page.getByTestId('toast')).toContainText('partner refused for test');
  });

  test('no chip when the partner cable already exists', async ({ page }) => {
    await loadPair(page);
    await page.evaluate(() => {
      const p = window.__wirescapeTest.state();
      window.__wirescapeTest.load({
        ...p, connections: [
          { kind: 'signal', from: { module: 1, port: 'right' }, to: { module: 2, port: 'right' } },
        ],
      }, 'Partly wired stereo');
    });
    await settle(page);
    await patch(page, { module: 1, port: 'left' }, { module: 2, port: 'left' });
    await expect(page.getByTestId('stereo-chip')).toHaveCount(0);
    expect(await signalCables(page)).toEqual(['1:left>2:left', '1:right>2:right']);
  });

  test('shift-drop adds a cable without offering the pair', async ({ page }) => {
    await loadPair(page);
    await patch(page, { module: 1, port: 'left' }, { module: 2, port: 'left' }, { shift: true });
    await expect(page.getByTestId('stereo-chip')).toHaveCount(0);
  });
});
