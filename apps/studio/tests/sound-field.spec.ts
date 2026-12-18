// SPDX-License-Identifier: GPL-3.0-only
// @ts-expect-error Node is provided by Playwright; Studio's app tsconfig is browser-only.
import { readFileSync } from 'node:fs';
import { expect, test, type Page } from '@playwright/test';
import { addModuleAt, boot, settle, state } from './helpers';

// Sound Field (`essentials.sound_field`): the 'soundfield' pane. The module is injected from its own
// folder, so the spec runs before the catalogue is regenerated and keeps testing the same thing after.
const TYPE = 'essentials.sound_field';
const folder = new URL('../../../modules/sound_field/', import.meta.url);
const read = (name: string) => JSON.parse(readFileSync(new URL(name, folder), 'utf8'));
const presentation = read('presentation.json');
const defaults: Record<string, number> = Object.fromEntries(presentation.parameters.map((p: any) => [p.id, p.default]));
// The engine's hello.catalogue carries the readout table; the static file does not.
const READOUTS = ['g1', 'g2', 'g3', 'g4', 'p1', 'p2', 'p3', 'p4'].map(id =>
  ({ id, name: id, unit: '', minimum: 0, maximum: 16777215, hint: 0, decimals: 0 }));
// Placeholder sounds: the real waveforms come from modules/sound_field/recordings.py.
const NAMES = ['Dawn chorus', 'Pine wind', 'Stream', 'Blackbird', 'Waterfall', 'Night woods'];
const RECORDINGS = NAMES.map((name, r) => ({
  name, seconds: 20,
  peaks: Array.from({ length: 96 }, (_, i) => {
    const v = Math.abs(Math.sin(i * (0.07 + r * 0.031)) * Math.sin(i * 0.41 + r)) ** (r % 2 ? 0.6 : 2) * 0.85 + 0.06;
    return Math.round(v * 255).toString(16).padStart(2, '0');
  }).join(''),
}));

async function inject(page: Page): Promise<void> {
  await page.route('**/wirescape_modules.json', async route => {
    const doc = await (await route.fetch()).json();
    const { 'SPDX-License-Identifier': _, ...module } = presentation;
    doc.modules = [...doc.modules.filter((m: any) => m.id !== TYPE), { version: 1, ...module, readouts: READOUTS }];
    await route.fulfill({ json: doc });
  });
  await page.route('**/panels/index.json', async route => {
    const ids = await (await route.fetch()).json();
    await route.fulfill({ json: [...new Set([...ids, TYPE])] });
  });
  await page.route(`**/panels/${TYPE}.json`, route => {
    const panel = read('panel.json');
    panel.paneOptions.soundfield.recordings = RECORDINGS;
    return route.fulfill({ json: panel });
  });
}

async function open(page: Page, parameters: Record<string, number> = {}, at: [number, number] = [60, 40]): Promise<void> {
  await inject(page);
  await boot(page);
  await page.evaluate(({ type, parameters, at }) => window.__wirescapeTest.load({
    format: 'wirescape.native.patch', version: 2,
    modules: [{ id: 1, module: type, parameters }], connections: [],
    ui: { positions: { 1: at }, view: { x: 0, y: 0, zoom: 1 } },
  }, 'Sound Field'), { type: TYPE, parameters, at });
  await expect(page.getByTestId('sf-1')).toBeVisible();
  await settle(page, 6);
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
}

const value = async (page: Page, id: string): Promise<number> =>
  (await state(page)).modules[0].parameters?.[id] ?? defaults[id];
const zoom = async (page: Page): Promise<number> => (await state(page)).ui.view.zoom;
/** Screen position of a field point. */
async function spot(page: Page, x: number, y: number): Promise<{ x: number; y: number; w: number }> {
  const b = (await page.getByTestId('sf-field-1').boundingBox())!;
  return { x: b.x + x * b.width, y: b.y + y * b.height, w: b.width };
}
async function drag(page: Page, a: { x: number; y: number }, b: { x: number; y: number }): Promise<void> {
  await page.mouse.move(a.x, a.y);
  await page.mouse.down();
  await page.mouse.move((a.x + b.x) / 2, (a.y + b.y) / 2, { steps: 4 });
  await page.mouse.move(b.x, b.y, { steps: 4 });
  await page.mouse.up();
  await settle(page);
}
const steps = (page: Page): Promise<number> => page.evaluate(() => {
  window.__wirescapeTest.flushHistory();
  return window.__wirescapeTest.historyDepth().past;
});
const undo = async (page: Page) => { await page.evaluate(() => window.__wirescapeTest.undo()); await settle(page); };
const pack = (x: number, y: number, extra = 0) => Math.round(x * 2047) | Math.round(y * 2047) << 11 | extra << 22;
const publish = (page: Page, values: Record<string, number>) => page.evaluate(v => {
  const e = window.__wirescapeTest.engine;
  e.readoutValues[1] = { ...e.readoutValues[1], ...v };
}, values);

test('a new one always plays; a saved one without Play keeps its silent places', async ({ page }) => {
  await open(page);
  await expect(page.getByTestId('seg-1-play-1')).toHaveAttribute('aria-checked', 'true');
  await expect(page.getByTestId('port-1-input-level_cv')).toBeVisible();
  expect((await state(page)).modules[0].parameters?.play).toBeUndefined();
  const id = await addModuleAt(page, TYPE, 560, 40);
  expect((await state(page)).modules.find((m: any) => m.id === id).parameters.play).toBe(2);
  await expect(page.getByTestId(`seg-${id}-play-2`)).toHaveAttribute('aria-checked', 'true');
  await page.getByTestId(`seg-${id}-play-0`).click();
  expect((await state(page)).modules.find((m: any) => m.id === id).parameters.play).toBe(0);
});

test.describe('mouse', () => {
  test('dragging a cloud moves it, keeps the card and the view still, and is one undo step', async ({ page }) => {
    await open(page);
    const before = await state(page), past = await steps(page);
    await drag(page, await spot(page, defaults.c1_x, defaults.c1_y), await spot(page, 0.5, 0.7));
    expect(await value(page, 'c1_x')).toBeCloseTo(0.5, 2);
    expect(await value(page, 'c1_y')).toBeCloseTo(0.7, 2);
    const after = await state(page);
    expect(after.ui.positions).toEqual(before.ui.positions);
    expect(after.ui.view).toEqual(before.ui.view);
    expect(await steps(page)).toBe(past + 1);
    await undo(page);
    expect(await value(page, 'c1_x')).toBeCloseTo(defaults.c1_x, 4);
    expect(await value(page, 'c1_y')).toBeCloseTo(defaults.c1_y, 4);
  });

  test('it lands under the pointer in a zoomed canvas', async ({ page }) => {
    await open(page);
    await page.evaluate(() => window.__wirescapeTest.zoomTo(0.6));
    await settle(page);
    await drag(page, await spot(page, defaults.c2_x, defaults.c2_y), await spot(page, 0.4, 0.3));
    expect(await value(page, 'c2_x')).toBeCloseTo(0.4, 2);
    expect(await value(page, 'c2_y')).toBeCloseTo(0.3, 2);
  });

  test('ring edge, grip and wheel change reach; the wheel elsewhere still zooms', async ({ page }) => {
    await open(page);
    const c = await spot(page, defaults.c1_x, defaults.c1_y);
    const past = await steps(page);
    await drag(page, { x: c.x - defaults.c1_reach * c.w, y: c.y }, { x: c.x - 0.12 * c.w, y: c.y });
    expect(await value(page, 'c1_reach')).toBeCloseTo(0.12, 2);
    expect(await value(page, 'c1_x')).toBe(defaults.c1_x);
    expect(await steps(page)).toBe(past + 1);

    const d = 0.12 * c.w * Math.SQRT1_2;
    await drag(page, { x: c.x + d, y: c.y + d }, { x: c.x + d * 1.5, y: c.y + d * 1.5 });
    expect(await value(page, 'c1_reach')).toBeCloseTo(0.18, 2);

    const z = await zoom(page), r = await value(page, 'c1_reach');
    const wheelFrom = await steps(page);
    await page.mouse.move(c.x, c.y);
    for (let i = 0; i < 4; i++) await page.mouse.wheel(0, 100);
    await settle(page);
    expect(await value(page, 'c1_reach')).toBeLessThan(r * 0.75);
    expect(await zoom(page)).toBe(z);
    expect(await steps(page)).toBe(wheelFrom + 1);
    await page.waitForTimeout(450);
    const empty = await spot(page, 0.97, 0.03);
    await page.mouse.move(empty.x, empty.y);
    await page.mouse.wheel(0, 100);
    await settle(page);
    expect(await zoom(page)).toBeLessThan(z);
  });

  test('double-click on a cloud or its chip switches it off and back to its level', async ({ page }) => {
    await open(page, { c1_level: 0.63 });
    const c = await spot(page, defaults.c1_x, defaults.c1_y);
    const chip = page.getByTestId('sf-chip-1-1');
    await expect(chip).toHaveClass(/audible/);
    await page.mouse.dblclick(c.x, c.y);
    await settle(page);
    expect(await value(page, 'c1_level')).toBe(0);
    await expect(chip).not.toHaveClass(/audible/);
    await expect(chip).toHaveAttribute('aria-label', 'Cloud 1, off');
    await expect(page.getByTestId('sf-level-1')).toHaveAttribute('aria-valuetext', 'off');
    await chip.dblclick();
    expect(await value(page, 'c1_level')).toBe(0.63);
    // A silent cloud that was never on gets an audible level.
    await page.getByTestId('sf-chip-1-3').dblclick();
    expect(await value(page, 'c3_level')).toBeGreaterThan(0.3);
  });

  test('the strip follows the selected cloud and reads in plain words', async ({ page }) => {
    await open(page, { c2_size: 1.2, c2_density: 4, c2_pitch: -12, c3_density: 0.5 });
    await page.getByTestId('sf-chip-1-2').click();
    const text = (key: string) => page.getByTestId(`sf-${key}-1`).locator('.sf-slider-value');
    await expect(text('size')).toHaveText('1.2 s');
    await expect(text('density')).toHaveText('4 at once');
    await expect(text('pitch')).toHaveText('-12 st');
    await expect(page.getByTestId('sf-pitch-1')).toHaveAttribute('aria-label', 'Cloud 2 pitch');
    const past = await steps(page);
    const b = (await page.getByTestId('sf-pitch-1').boundingBox())!;
    await drag(page, { x: b.x + b.width * 0.25, y: b.y + b.height - 8 }, { x: b.x + b.width / 2, y: b.y + b.height - 8 });
    expect(await value(page, 'c2_pitch')).toBe(0);
    expect(await steps(page)).toBe(past + 1);
    await page.getByTestId('sf-chip-1-3').click();
    await expect(text('density')).toHaveText('gaps');
    await page.getByTestId('sf-spread-1').focus();
    await page.keyboard.press('End');
    expect(await value(page, 'c3_spread')).toBe(1);
  });

  test('tiles move, change sound, empty and come back', async ({ page }) => {
    await open(page);
    const past = await steps(page);
    await drag(page, await spot(page, 0.92, 0.32), await spot(page, 0.82, 0.42));
    expect(await value(page, 't3_x')).toBeCloseTo(0.72, 2);
    expect(await value(page, 't3_y')).toBeCloseTo(0.34, 2);
    expect(await steps(page)).toBe(past + 1);

    const pane = page.getByTestId('sf-1');
    await expect(pane).toHaveAttribute('data-tile', '3');
    await expect(page.getByTestId('sf-picker-1')).toBeVisible();
    await expect(page.getByTestId('sf-picker-1').getByRole('radio')).toHaveCount(8);
    await expect(page.getByTestId('sf-source-1-4')).toHaveText('Stream');
    await expect(page.getByTestId('sf-source-1-4')).toHaveAttribute('aria-checked', 'true');
    await page.getByTestId('sf-source-1-6').click();
    expect(await value(page, 't3_source')).toBe(6);
    await expect(page.getByTestId('sf-tile-1-3')).toHaveAttribute('aria-label', /Waterfall/);

    await expect(page.getByTestId('sf-add-1')).toBeHidden();
    await page.getByTestId('sf-source-1-0').click();
    await expect(page.getByTestId('sf-tile-1-3')).toBeHidden();
    await expect(page.getByTestId('sf-controls-1')).toBeVisible();
    await page.getByTestId('sf-add-1').click();
    expect(await value(page, 't3_source')).toBe(4); // the one recording not on the field
    expect(await value(page, 't3_x')).toBeCloseTo(0.72, 2);
    await expect(page.getByTestId('sf-add-1')).toBeHidden();
  });

  test('a focused cloud moves with the arrow keys', async ({ page }) => {
    await open(page);
    const before = (await state(page)).ui.positions;
    await page.getByTestId('sf-cloud-1-4').focus();
    await expect(page.getByTestId('sf-1')).toHaveAttribute('data-cloud', '4');
    await page.keyboard.press('ArrowLeft');
    await page.keyboard.press('ArrowLeft');
    await page.keyboard.press('ArrowUp');
    await page.keyboard.press('+');
    expect(await value(page, 'c4_x')).toBeCloseTo(defaults.c4_x - 0.02, 3);
    expect(await value(page, 'c4_y')).toBeCloseTo(defaults.c4_y - 0.015, 3);
    expect(await value(page, 'c4_reach')).toBeGreaterThan(defaults.c4_reach);
    expect((await state(page)).ui.positions).toEqual(before);
  });

  test('grains and live state come only from readouts, and no number rows appear', async ({ page }) => {
    await open(page);
    const pane = page.getByTestId('sf-1');
    await settle(page, 30);
    await expect(pane).not.toHaveAttribute('data-grains', /./);
    await expect.poll(() => page.evaluate(() => window.__wirescapeTest.engine.readoutSubscriptions.at(-1))).toEqual([1]);

    await publish(page, {
      g1: pack(0.2, 0.2, 1), g2: pack(0.6, 0.5), g3: 0, g4: 0,
      p1: pack(0.24, 0.26, 3), p2: pack(0.6, 0.5, 3), p3: pack(0.3, 0.8), p4: pack(0.8, 0.8, 1),
    });
    await expect(pane).toHaveAttribute('data-live', 'recording');
    await settle(page, 10);
    await expect(pane).not.toHaveAttribute('data-grains', /./); // the first count is only a starting point
    await publish(page, { g1: pack(0.22, 0.21, 2) });
    await expect(pane).toHaveAttribute('data-grains', '1');
    await settle(page, 10);
    await expect(pane).toHaveAttribute('data-grains', '1'); // the same count is the same grain
    await publish(page, { g1: pack(0.22, 0.21, 3), g2: pack(0.61, 0.5, 1) });
    await expect(pane).toHaveAttribute('data-grains', '3');
    await expect(page.locator('.readout-row')).toHaveCount(0);
    expect((await state(page)).modules[0].parameters ?? {}).toEqual({}); // display only
  });
});

test.describe('phone', () => {
  test.use({ viewport: { width: 390, height: 844 }, isMobile: true, hasTouch: true, deviceScaleFactor: 2 });

  interface Finger { x: number; y: number }
  /** Fingers land one after another, move together, lift one after another. */
  async function fingers(page: Page, from: Finger[], to: Finger[]): Promise<void> {
    const cdp = await page.context().newCDPSession(page);
    const send = (type: string, pts: Finger[]) =>
      cdp.send('Input.dispatchTouchEvent', { type: type as 'touchStart', touchPoints: pts.map((p, id) => ({ x: p.x, y: p.y, id })) });
    for (let n = 1; n <= from.length; n++) await send('touchStart', from.slice(0, n));
    for (let i = 1; i <= 8; i++)
      await send('touchMove', from.map((p, j) => ({ x: p.x + (to[j]!.x - p.x) * i / 8, y: p.y + (to[j]!.y - p.y) * i / 8 })));
    for (let n = to.length - 1; n >= 0; n--) await send('touchEnd', to.slice(0, n));
    await cdp.detach();
    await settle(page);
  }
  async function openPhone(page: Page): Promise<void> {
    await open(page, {}, [10, 40]);
    await page.evaluate(() => window.__wirescapeTest.fit());
    await settle(page, 12);
  }

  test('two fingers move two clouds at once; the canvas does not zoom', async ({ page }) => {
    await openPhone(page);
    const view = (await state(page)).ui.view;
    await fingers(page,
      [await spot(page, defaults.c1_x, defaults.c1_y), await spot(page, defaults.c2_x, defaults.c2_y)],
      [await spot(page, 0.4, 0.4), await spot(page, 0.8, 0.3)]);
    expect(await value(page, 'c1_x')).toBeCloseTo(0.4, 1);
    expect(await value(page, 'c1_y')).toBeCloseTo(0.4, 1);
    expect(await value(page, 'c2_x')).toBeCloseTo(0.8, 1);
    expect(await value(page, 'c2_y')).toBeCloseTo(0.3, 1);
    expect((await state(page)).ui.view).toEqual(view);
  });

  test('a second finger beside a held cloud pinches its reach in one undo step', async ({ page }) => {
    await openPhone(page);
    const z = await zoom(page), past = await steps(page);
    const a = await spot(page, defaults.c1_x, defaults.c1_y);
    await fingers(page, [a, { x: a.x + 40, y: a.y + 40 }], [a, { x: a.x + 80, y: a.y + 80 }]);
    expect(await value(page, 'c1_reach')).toBeCloseTo(defaults.c1_reach * 2, 2);
    expect(await value(page, 'c1_x')).toBe(defaults.c1_x);
    expect(await value(page, 'c2_x')).toBe(defaults.c2_x);
    expect(await zoom(page)).toBe(z);
    expect(await steps(page)).toBe(past + 1);
  });

  test('two fingers on bare field still zoom the canvas, and a double tap toggles', async ({ page }) => {
    await openPhone(page);
    const c = await spot(page, defaults.c2_x, defaults.c2_y);
    await page.touchscreen.tap(c.x, c.y);
    await page.touchscreen.tap(c.x, c.y);
    await expect.poll(() => value(page, 'c2_level')).toBe(0);
    const z = await zoom(page);
    // Empty all tiles: nothing but bare field between the clouds.
    await page.evaluate(() => { for (let i = 1; i <= 7; i++) window.__wirescapeTest.commitParam(1, `t${i}_source`, 0); });
    const a = await spot(page, 0.93, 0.06), b = await spot(page, 0.93, 0.3);
    await fingers(page, [a, b], [{ x: a.x, y: a.y - 40 }, { x: b.x, y: b.y + 40 }]);
    expect(await zoom(page)).toBeGreaterThan(z * 1.1);
    await expect(page.getByTestId('sf-add-1')).toBeVisible();
  });

  test('touch targets are at least 40 px when the card fills the phone', async ({ page }) => {
    await openPhone(page);
    for (const id of ['sf-chip-1-1', 'sf-size-1']) {
      const z = await zoom(page);
      const b = (await page.getByTestId(id).boundingBox())!;
      expect(b.height / z).toBeGreaterThanOrEqual(40);
    }
    // 18 px off the handle's centre, on screen, still grabs it.
    const c = await spot(page, defaults.c1_x, defaults.c1_y);
    await fingers(page, [{ x: c.x - 18, y: c.y }], [{ x: c.x + 42, y: c.y }]);
    expect(await value(page, 'c1_x')).toBeCloseTo(defaults.c1_x + 60 / c.w, 2);
  });
});
