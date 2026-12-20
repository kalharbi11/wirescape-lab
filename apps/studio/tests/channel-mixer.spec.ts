// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, centre, knob, patch, patchToKnob, port, settle, state } from './helpers';

// Channel Mixer (`essentials.channel_mixer`): strips, jacks beside them, − / +, stereo patching and meters.
const TYPE = 'essentials.channel_mixer';
const sig = (from: number, fp: string, tp: string) =>
  ({ kind: 'signal', from: { module: from, port: fp }, to: { module: 2, port: tp } });

async function load(page: Page, connections: any[] = [], parameters: Record<string, number> = {}): Promise<void> {
  await boot(page);
  await page.evaluate(({ type, connections, parameters }) => {
    const api = window.__wirescapeTest;
    // The engine's hello.catalogue declares readouts; the static catalogue doesn't.
    const readouts = ['m0', 'm1', 'm2', 'm3', 'm4', 'm5', 'f0', 'f1']
      .map(id => ({ id, name: id, unit: '', minimum: 0, maximum: 16777215, hint: 0, decimals: 0 }));
    api.registry.replace(api.registry.all.map((d: any) => d.id === type ? { ...d, readouts } : d));
    api.load({
      format: 'wirescape.native.patch', version: 2,
      modules: [{ id: 1, module: 'essentials.chaos_lite' }, { id: 2, module: type, parameters }, { id: 3, module: 'fx.delay' }],
      connections,
      ui: { positions: { 1: [0, 40], 2: [1000, 20], 3: [1480, 40] }, labels: { 1: 'Pad with a long name' }, view: { x: 10, y: 0, zoom: 0.7 } },
    }, 'Mixer');
  }, { type: TYPE, connections, parameters });
  await settle(page);
}
const strip = (page: Page, n: number) => page.getByTestId(`cmix-strip-2-${n}`);
const count = async (page: Page) => (await state(page)).modules.find((m: any) => m.id === 2).parameters?.channels;
const cables = async (page: Page) => (await state(page)).connections
  .map((c: any) => `${c.from.module}:${c.from.port}>${c.to.module}:${c.to.port}`).sort();

test('four strips, each with its jacks beside it; + and − change the count, which saves and undoes', async ({ page }) => {
  await load(page);
  await expect(strip(page, 4)).toBeVisible();
  await expect(strip(page, 5)).toBeHidden();
  await expect(port(page, 2, 'input', 'in5_l')).toHaveCount(0);
  for (const n of [1, 4]) {
    const box = (await strip(page, n).boundingBox())!;
    for (const node of [port(page, 2, 'input', `in${n}_l`), port(page, 2, 'input', `in${n}_r`),
      port(page, 2, 'input', `level${n}_cv`), page.getByTestId(`param-port-2-pan${n}`)]) {
      const y = centre((await node.boundingBox())!).y;
      expect(y).toBeGreaterThan(box.y);
      expect(y).toBeLessThan(box.y + box.height);
    }
  }
  const plus = page.getByRole('button', { name: 'Add a channel' }), minus = page.getByRole('button', { name: 'Remove the last channel' });
  await expect(minus).toBeDisabled();
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
  for (const n of [5, 6, 7, 8]) { await plus.click(); await settle(page); await expect(strip(page, n)).toBeVisible(); }
  await expect(plus).toBeDisabled();
  expect(await count(page)).toBe(8);
  await expect(port(page, 2, 'input', 'in8_l')).toBeVisible();
  await page.evaluate(() => window.__wirescapeTest.load(window.__wirescapeTest.state()));
  await settle(page);
  await expect(strip(page, 8)).toBeVisible();
  await minus.click();
  await settle(page);
  await expect(strip(page, 8)).toBeHidden();
  await expect(port(page, 2, 'input', 'in8_l')).toHaveCount(0);
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
  await page.evaluate(() => window.__wirescapeTest.undo());
  await settle(page);
  await expect(strip(page, 8)).toBeVisible();
  await expect(port(page, 2, 'input', 'in8_l')).toBeVisible();
});

test('a patched channel shows whatever the count says, and can not be removed', async ({ page }) => {
  await load(page, [sig(1, 'left', 'in6_l')]);
  await expect(strip(page, 6)).toBeVisible();
  await expect(strip(page, 7)).toBeHidden();
  await expect(strip(page, 6).locator('.cmix-name')).toHaveText('Pad with a long name');
  await expect(page.getByTestId('cmix-count-2')).toHaveText('6 of 8');
  await expect(page.locator('.cmix-btn').first()).toBeDisabled();
});

test('a stereo source offers both cables of one channel, and both outputs', async ({ page }) => {
  await load(page);
  await patch(page, { module: 1, port: 'left' }, { module: 2, port: 'in3_l' });
  await page.getByTestId('stereo-chip').click();
  await settle(page);
  await patch(page, { module: 2, port: 'left' }, { module: 3, port: 'left' });
  await page.getByTestId('stereo-chip').click();
  await settle(page);
  expect(await cables(page)).toEqual(['1:left>2:in3_l', '1:right>2:in3_r', '2:left>3:left', '2:right>3:right']);
});

test('a cable dropped on a fader or on Pan modulates it, with the jack in the same strip', async ({ page }) => {
  await load(page);
  const from = centre((await port(page, 1, 'output', 'left').boundingBox())!);
  const to = centre((await page.getByTestId('knob-2-level2').boundingBox())!);
  await page.mouse.move(from.x, from.y);
  await page.mouse.down();
  await page.mouse.move(to.x, to.y, { steps: 12 });
  await page.mouse.up();
  await settle(page);
  await patchToKnob(page, { module: 1, port: 'right' }, { module: 2, param: 'pan1' });
  const mods = (await state(page)).connections.filter((c: any) => c.kind === 'modulation').map((c: any) => c.to.port).sort();
  expect(mods).toEqual(['level2', 'pan1']);
  const box = (await strip(page, 2).boundingBox())!;
  const y = centre((await page.getByTestId('param-port-2-level2').boundingBox())!).y;
  expect(y).toBeGreaterThan(box.y);
  expect(y).toBeLessThan(box.y + box.height);
  await expect(knob(page, 2, 'pan1')).toHaveAttribute('data-mod-count', '1');
});

test('meters and the moving fader follow the readouts', async ({ page }) => {
  await load(page, [sig(1, 'left', 'in2_l'), sig(1, 'right', 'level2_cv')]);
  await page.evaluate(() => {
    // 2L at 0 dB (code 213), OutR at -60; fader 2 at code 30.
    window.__wirescapeTest.engine.readoutValues[2] = { m0: 213 * 65536, m1: 0, m2: 0, m3: 0, m4: 0, m5: 0, f0: 30 * 64, f1: 0 };
  });
  await expect.poll(async () => Number(await page.getByTestId('cmix-bar-2-2').getAttribute('data-level'))).toBeCloseTo(0.83, 1);
  await expect(page.getByTestId('cmix-bar-2-0')).toHaveAttribute('data-level', '0.000');
  const left = await page.getByTestId('slider-2-level2').locator('.slider-live').evaluate(e => parseFloat((e as HTMLElement).style.left));
  expect(left).toBeCloseTo((30 / 63) * 100, 0);
  await expect(page.getByTestId('readouts-2').locator('.readout-row')).toHaveCount(0);
});
