// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, settle, state, port, centre } from './helpers';

/** patching-flow: click-click cables, both drag directions, and an input press that never loses its cable. */

const flowPatch = {
  format: 'wirescape.native.patch', version: 2,
  modules: [
    { id: 1, module: 'essentials.vco' }, { id: 2, module: 'essentials.vca' },
    { id: 3, module: 'essentials.vco' }, { id: 4, module: 'essentials.output' },
  ],
  connections: [],
  ui: { positions: { '1': [80, 120], '2': [700, 120], '3': [80, 520], '4': [1200, 120] }, labels: {}, view: { x: 0, y: 0, zoom: 0.8 } },
};

async function load(page: Page, connections: unknown[] = []): Promise<void> {
  await boot(page);
  await page.evaluate(p => window.__wirescapeTest.load(p, 'Flow'), { ...flowPatch, connections });
  await settle(page);
}

const cables = async (page: Page) => (await state(page)).connections
  .filter((c: any) => c.kind === 'signal')
  .map((c: any) => `${c.from.module}:${c.from.port}>${c.to.module}:${c.to.port}`).sort();

async function clickPort(page: Page, module: number, dir: 'input' | 'output', id: string): Promise<void> {
  const b = await port(page, module, dir, id).boundingBox();
  if (!b) throw new Error(`port ${module}:${id} not visible`);
  const c = centre(b);
  await page.mouse.click(c.x, c.y);
  await settle(page);
}

async function drag(page: Page, a: { x: number; y: number }, b: { x: number; y: number }): Promise<void> {
  await page.mouse.move(a.x, a.y);
  await page.mouse.down();
  await page.mouse.move((a.x + b.x) / 2, (a.y + b.y) / 2 - 30, { steps: 8 });
  await page.mouse.move(b.x, b.y, { steps: 8 });
  await page.mouse.up();
  await settle(page);
}
const at = async (page: Page, module: number, dir: 'input' | 'output', id: string) =>
  centre((await port(page, module, dir, id).boundingBox())!);

test.describe('click-click patching', () => {
  test('output then input makes a cable without dragging', async ({ page }) => {
    await load(page);
    await clickPort(page, 1, 'output', 'audio');
    await expect(page.getByTestId('viewport')).toHaveClass(/click-patching/);
    await clickPort(page, 2, 'input', 'audio');
    expect(await cables(page)).toEqual(['1:audio>2:audio']);
    await expect(page.getByTestId('viewport')).not.toHaveClass(/click-patching/);
  });

  test('input then output works the same way', async ({ page }) => {
    await load(page);
    await clickPort(page, 2, 'input', 'gain_cv');
    await clickPort(page, 3, 'output', 'audio');
    expect(await cables(page)).toEqual(['3:audio>2:gain_cv']);
  });

  test('a click on empty canvas cancels, and the next click starts fresh', async ({ page }) => {
    await load(page);
    await clickPort(page, 1, 'output', 'audio');
    await page.mouse.click(600, 950);
    await settle(page);
    await expect(page.getByTestId('viewport')).not.toHaveClass(/click-patching/);
    await clickPort(page, 2, 'input', 'audio');
    expect(await cables(page)).toEqual([]);
  });

  test('Esc cancels a pending click', async ({ page }) => {
    await load(page);
    await clickPort(page, 1, 'output', 'audio');
    await page.keyboard.press('Escape');
    await expect(page.getByTestId('viewport')).not.toHaveClass(/click-patching/);
  });

  test('a click on a module body picks its first free fitting port', async ({ page }) => {
    await load(page, [{ kind: 'signal', from: { module: 3, port: 'audio' }, to: { module: 2, port: 'audio' } }]);
    await clickPort(page, 1, 'output', 'audio');
    const card = await page.getByTestId('module-2').boundingBox();
    // The card's bottom edge: its body, not a port or a control.
    await page.mouse.click(card!.x + card!.width / 2, card!.y + card!.height - 6);
    await settle(page);
    expect(await cables(page)).toEqual(['1:audio>2:gain_cv', '3:audio>2:audio']);
  });

  test('output then a modulatable knob makes a modulation, as a drop on it does', async ({ page }) => {
    await load(page);
    await clickPort(page, 1, 'output', 'audio');
    const k = await page.getByTestId('knob-2-gain').locator('.dial-wrap').boundingBox();
    await page.mouse.click(k!.x + k!.width / 2, k!.y + k!.height / 2);
    await settle(page);
    const mods = (await state(page)).connections.filter((c: any) => c.kind === 'modulation')
      .map((c: any) => `${c.from.module}:${c.from.port}>${c.to.module}:${c.to.port}`);
    expect(mods).toEqual(['1:audio>2:gain']);
    expect(await cables(page)).toEqual([]);
  });
});

test.describe('pressing an input that has a cable', () => {
  const used = [{ kind: 'signal', from: { module: 1, port: 'audio' }, to: { module: 2, port: 'audio' } }];

  test('a plain click does not remove its cable', async ({ page }) => {
    await load(page, used);
    await clickPort(page, 2, 'input', 'audio');
    await page.keyboard.press('Escape');
    await settle(page);
    expect(await cables(page)).toEqual(['1:audio>2:audio']);
    await expect(page.getByTestId('toast')).not.toContainText('Cable removed');
  });

  test('right-to-left drag onto an output replaces the cable into that input', async ({ page }) => {
    await load(page, used);
    await drag(page, await at(page, 2, 'input', 'audio'), await at(page, 3, 'output', 'audio'));
    expect(await cables(page)).toEqual(['3:audio>2:audio']);
  });

  test('right-to-left drag from an empty input connects', async ({ page }) => {
    await load(page);
    await drag(page, await at(page, 4, 'input', 'audio'), await at(page, 2, 'output', 'audio'));
    expect(await cables(page)).toEqual(['2:audio>4:audio']);
  });

  test('dragging onto another input moves the cable end', async ({ page }) => {
    await load(page, used);
    await drag(page, await at(page, 2, 'input', 'audio'), await at(page, 4, 'input', 'audio'));
    expect(await cables(page)).toEqual(['1:audio>4:audio']);
  });

  test('dragging onto empty canvas pulls the cable off', async ({ page }) => {
    await load(page, used);
    await drag(page, await at(page, 2, 'input', 'audio'), { x: 600, y: 950 });
    expect(await cables(page)).toEqual([]);
  });
});
