// SPDX-License-Identifier: GPL-3.0-only
import { expect, test, type Page } from '@playwright/test';
import { boot, settle, state } from './helpers';

// A phone: everything the desktop does with the mouse and keyboard has to work with fingers. Real touch
// input through CDP, so pointer capture, long press and ghost clicks behave as in a browser.
test.use({ viewport: { width: 390, height: 844 }, isMobile: true, hasTouch: true, deviceScaleFactor: 2 });

interface At { x: number; y: number }

async function touch<T>(page: Page, run: (send: (type: string, points: At[]) => Promise<void>) => Promise<T>): Promise<T> {
  const cdp = await page.context().newCDPSession(page);
  const out = await run(async (type, points) => {
    await cdp.send('Input.dispatchTouchEvent', { type: type as 'touchStart', touchPoints: points.map((p, i) => ({ ...p, id: i + 1 })) });
  });
  await cdp.detach();
  return out;
}
const tap = (page: Page, at: At) => touch(page, async send => {
  await send('touchStart', [at]);
  await send('touchEnd', []);
});
async function doubleTap(page: Page, at: At): Promise<void> {
  await tap(page, at);
  await page.waitForTimeout(80);
  await tap(page, at);
  await page.waitForTimeout(80);
}
const hold = (page: Page, at: At, ms = 750) => touch(page, async send => {
  await send('touchStart', [at]);
  await page.waitForTimeout(ms);
  await send('touchEnd', []);
});
const drag = (page: Page, from: At, to: At, rest = 0) => touch(page, async send => {
  await send('touchStart', [from]);
  for (let i = 1; i <= 8; i++) {
    await send('touchMove', [{ x: from.x + (to.x - from.x) * i / 8, y: from.y + (to.y - from.y) * i / 8 }]);
  }
  if (rest) await page.waitForTimeout(rest);
  await send('touchEnd', []);
});

async function centre(page: Page, testid: string, sub?: string): Promise<At> {
  const loc = sub ? page.getByTestId(testid).locator(sub).first() : page.getByTestId(testid);
  const b = (await loc.boundingBox())!;
  return { x: b.x + b.width / 2, y: b.y + b.height / 2 };
}

type Mod = [id: number, module: string, x: number, y: number];
async function load(page: Page, mods: Mod[], connections: unknown[] = [], zoom = 0.5): Promise<void> {
  await page.evaluate(([m, c]) => window.__wirescapeTest.load({
    format: 'wirescape.native.patch', version: 2,
    modules: (m as Mod[]).map(([id, module]) => ({ id, module })), connections: c,
    ui: { positions: Object.fromEntries((m as Mod[]).map(([id, , x, y]) => [id, [x, y]])), labels: {}, view: { x: 0, y: 0, zoom: 1 } },
  }, 'Touch'), [mods, connections] as const);
  await page.evaluate(z => window.__wirescapeTest.zoomTo(z), zoom);
  // zoomTo keeps the middle of the screen: put the world's corner back at the canvas's.
  await page.evaluate(() => window.__wirescapeTest.canvas.viewport.setView(0, 0, window.__wirescapeTest.canvas.viewport.view.s));
  await settle(page, 20);
}

const signal = (from: number, out: string, to: number, inp: string) =>
  ({ kind: 'signal', from: { module: from, port: out }, to: { module: to, port: inp } });
const menu = (page: Page) => page.getByTestId('context-menu');

/** Zoom in on an input so that there is cable between its port and the end-grab distance. */
async function closeUpOn(page: Page, testid: string): Promise<void> {
  const view = () => page.evaluate(() => window.__wirescapeTest.canvas.viewport.view as { x: number; y: number; s: number });
  await page.evaluate(() => window.__wirescapeTest.zoomTo(2));
  const at = await centre(page, testid, '.port-jack'), v = await view();
  await page.evaluate(([x, y]) => window.__wirescapeTest.canvas.viewport.setView(x!, y!, 2), [v.x + 260 - at.x, v.y + 320 - at.y]);
  await settle(page, 20);
}

/** A finger's point on a cable within the distance of its far end that means "grab the end" with a mouse. */
const nearCableEnd = (page: Page) => page.evaluate(() => {
  for (const path of document.querySelectorAll<SVGPathElement>('.cable-hit')) {
    const m = path.getScreenCTM()!, total = path.getTotalLength();
    for (let back = 1; back < 22; back++) {
      const at = path.getPointAtLength(total - back), x = m.a * at.x + m.e, y = m.d * at.y + m.f;
      for (const dy of [0, -6, 6, -10, 10, -16, 16, -22, 22, -28, 28, -34, 34]) {
        const end = path.getPointAtLength(total);
        if (Math.hypot(at.x - end.x, at.y + dy / m.d - end.y) < 21.5 &&
            document.elementFromPoint(x, y + dy) === path &&
            // Clear of the port by a fingertip, or the touch goes to the port.
            [[0, 0], [14, 0]].every(([ox, oy]) =>
              !document.elementFromPoint(x + ox!, y + dy + oy!)?.closest('.port'))) return { x, y: y + dy };
      }
    }
  }
  throw new Error('no cable end clear of its port');
});

/** A point of the canvas with nothing on it. */
const blank = (page: Page) => page.evaluate(() => {
  const r = document.querySelector('.viewport')!.getBoundingClientRect();
  for (let y = r.bottom - 60; y > r.top + 40; y -= 20) {
    for (let x = r.left + 40; x < r.right - 40; x += 20) {
      const free = [[0, 0], [-25, 0], [25, 0], [0, -25], [0, 25]].every(([dx, dy]) => {
        const hit = document.elementFromPoint(x + dx!, y + dy!);
        return !!hit?.closest('.viewport') && !hit.closest('.module,.cable-hit,.navigator,.empty-state');
      });
      if (free) return { x, y };
    }
  }
  throw new Error('no blank canvas');
});

async function inside(page: Page, testid: string): Promise<void> {
  const b = (await page.getByTestId(testid).boundingBox())!;
  const size = page.viewportSize()!;
  expect(b.x).toBeGreaterThanOrEqual(0);
  expect(b.y).toBeGreaterThanOrEqual(0);
  expect(b.x + b.width).toBeLessThanOrEqual(size.width + 0.5);
  expect(b.y + b.height).toBeLessThanOrEqual(size.height + 0.5);
}

test('a touch selection can be duplicated, deleted, copied, pasted and extended', async ({ page }) => {
  await boot(page);
  await load(page, [[1, 'essentials.vco', 20, 40], [2, 'essentials.noise', 420, 40]]);
  const bar = page.getByTestId('selection-bar');
  await expect(bar).toBeHidden();

  // A tap only selects: the action bar waits for a finger held on the module.
  await tap(page, await centre(page, 'module-header-1'));
  await expect(page.getByTestId('module-1')).toHaveClass(/selected/);
  await expect(bar).toBeHidden();
  await hold(page, await centre(page, 'module-header-1'));
  await expect(bar).toBeVisible();
  await expect(bar).toContainText('1 selected');
  await inside(page, 'selection-bar');
  // The bar sits over the canvas, clear of the status bar.
  const b = (await bar.boundingBox())!, foot = (await page.locator('.statusbar').boundingBox())!;
  expect(b.y + b.height).toBeLessThanOrEqual(foot.y + 0.5);

  await page.getByTestId('selection-duplicate').tap();
  await expect(page.locator('.module')).toHaveCount(3);
  await page.getByTestId('selection-delete').tap();
  await expect(page.locator('.module')).toHaveCount(2);
  await expect(bar).toBeHidden();

  await hold(page, await centre(page, 'module-header-1'));
  await page.getByTestId('selection-more').tap();
  await tap(page, await centre(page, 'module-header-2'));
  await expect(bar).toContainText('2 selected');
  // A second tap on a selected card takes it out again; a drag moves the group.
  await tap(page, await centre(page, 'module-header-2'));
  await expect(bar).toContainText('1 selected');
  await tap(page, await centre(page, 'module-header-2'));
  const before = (await state(page)).ui.positions;
  const head = await centre(page, 'module-header-1');
  await drag(page, head, { x: head.x, y: head.y + 40 });
  const after = (await state(page)).ui.positions;
  expect(after['1'][1]).toBeGreaterThan(before['1'][1] + 40);
  expect(after['2'][1]).toBeGreaterThan(before['2'][1] + 40);
  await expect(bar).toContainText('2 selected');

  await page.getByTestId('selection-copy').tap();
  await page.getByTestId('selection-done').tap();
  await expect(bar).toBeHidden();
  await hold(page, await blank(page));
  await expect(menu(page)).toBeVisible();
  await inside(page, 'context-menu');
  await page.getByTestId('context-paste').tap();
  await expect(page.locator('.module')).toHaveCount(4);
  await expect(page.locator('.module.selected')).toHaveCount(2);
  await hold(page, await centre(page, 'module-header-1'));
  await expect(bar).toContainText('2 selected');

  await page.setViewportSize({ width: 844, height: 390 });
  await settle(page, 10);
  await inside(page, 'selection-bar');
});

test('a second finger while a module is dragged pinches, and one finger drags again afterwards', async ({ page }) => {
  const errors: string[] = [];
  page.on('pageerror', e => errors.push(e.message));
  await boot(page);
  await load(page, [[1, 'essentials.vco', 20, 40], [2, 'essentials.noise', 420, 40]]);
  const head = await centre(page, 'module-header-1');
  const before = (await state(page)).ui.positions;
  await touch(page, async send => {
    await send('touchStart', [head]);
    await send('touchMove', [{ x: head.x, y: head.y + 10 }]);
    // The second finger lands on the other module's header: the canvas pinches, no module moves.
    const other = await centre(page, 'module-header-2');
    await send('touchStart', [{ x: head.x, y: head.y + 10 }, other]);
    for (let i = 1; i <= 6; i++) await send('touchMove', [{ x: head.x, y: head.y + 10 + i * 6 }, { x: other.x + i * 6, y: other.y }]);
    await send('touchEnd', []);
  });
  await settle(page, 5);
  expect((await state(page)).ui.positions['2']).toEqual(before['2']);
  // A single finger works again once both are up (a stale second finger would keep the pinch alive).
  const again = await centre(page, 'module-header-1');
  await drag(page, again, { x: again.x, y: again.y + 40 });
  await settle(page, 5);
  const after = (await state(page)).ui.positions;
  expect(after['1'][1]).toBeGreaterThan(before['1'][1] + 20);
  expect(errors).toEqual([]);
});

test('a mouse selection shows no touch bar', async ({ page }) => {
  await boot(page);
  await load(page, [[1, 'essentials.vco', 20, 40]]);
  const at = await centre(page, 'module-header-1');
  await page.mouse.click(at.x, at.y);
  await expect(page.getByTestId('module-1')).toHaveClass(/selected/);
  await expect(page.getByTestId('selection-bar')).toBeHidden();
});

test('long press opens the knob, port and cable menus without changing anything', async ({ page }) => {
  await boot(page);
  await load(page, [[1, 'essentials.vco', 20, 40], [2, 'essentials.vca', 640, 40]], [signal(1, 'saw', 2, 'audio')], 0.42);
  const dial = await centre(page, 'module-1', '.dial-wrap');
  const params = async () => (await state(page)).modules.map((m: any) => m.parameters ?? {});
  const before = await params();

  await hold(page, dial);
  await expect(menu(page)).toBeVisible();
  await expect(menu(page)).toContainText('Map from a source');
  await inside(page, 'context-menu');
  await page.waitForTimeout(300);
  await expect(menu(page)).toBeVisible();
  await tap(page, await blank(page));
  await expect(menu(page)).toBeHidden();
  expect(await params()).toEqual(before);

  // A finger that jitters a few pixels while holding leaves the knob where it was.
  await drag(page, dial, { x: dial.x, y: dial.y - 5 }, 800);
  await expect(menu(page)).toBeVisible();
  await tap(page, await blank(page));
  expect(await params()).toEqual(before);

  // A knob drag that pauses is a drag, not a hold.
  await drag(page, dial, { x: dial.x, y: dial.y - 60 }, 800);
  await expect(menu(page)).toBeHidden();
  expect(await params()).not.toEqual(before);

  await hold(page, await centre(page, 'port-1-output-saw', '.port-jack'));
  await expect(menu(page)).toContainText('Map to a parameter');
  await expect(page.locator('.viewport')).not.toHaveClass(/patching|click-patching/);
  await tap(page, await blank(page));
  expect((await state(page)).connections).toHaveLength(1);

  // A tap near the far end of a cable selects it instead of unplugging it.
  await closeUpOn(page, 'port-2-input-audio');
  const nearEnd = await nearCableEnd(page);
  await tap(page, nearEnd);
  expect((await state(page)).connections).toHaveLength(1);
  // A cable has its own tools: no action bar.
  await expect(page.getByTestId('selection-bar')).toBeHidden();
  await expect(page.getByTestId('cable-tools')).toBeVisible();
  await tap(page, await blank(page));

  const middle = await page.evaluate(() => {
    const path = document.querySelector<SVGPathElement>('.cable-hit')!;
    const m = path.getScreenCTM()!, at = path.getPointAtLength(path.getTotalLength() / 2);
    return { x: m.a * at.x + m.e, y: m.d * at.y + m.f };
  });
  await hold(page, middle);
  await expect(menu(page)).toContainText('Remove cable');
  await page.getByTestId('context-remove').tap();
  expect((await state(page)).connections).toHaveLength(0);
});

test('a touch drop onto a used input offers to keep both cables, and a drag near the end still moves it', async ({ page }) => {
  await boot(page);
  await load(page, [[1, 'essentials.vco', 20, 40], [2, 'essentials.noise', 20, 800], [3, 'essentials.vca', 640, 40]],
    [signal(1, 'saw', 3, 'audio')], 0.4);
  const jack = (m: number, dir: 'input' | 'output', id: string) => centre(page, `port-${m}-${dir}-${id}`, '.port-jack');
  await drag(page, await jack(2, 'output', 'audio'), await jack(3, 'input', 'audio'));
  let cables = (await state(page)).connections;
  expect(cables).toHaveLength(1);
  expect(cables[0].from.module).toBe(2);
  const chip = page.getByTestId('keep-both-chip');
  await expect(chip).toBeVisible();
  await inside(page, 'keep-both-chip');
  await tap(page, await centre(page, 'keep-both-chip'));
  cables = (await state(page)).connections;
  expect(cables.map((c: any) => c.from.module).sort()).toEqual([1, 2]);
  await expect(chip).toBeHidden();

  // A drag from near the end still pulls it off onto empty canvas.
  await closeUpOn(page, 'port-3-input-audio');
  const end = await nearCableEnd(page);
  await drag(page, end, await blank(page));
  expect((await state(page)).connections).toHaveLength(1);
});

test('double tap resets knobs, sliders and number boxes, and renames a module', async ({ page }) => {
  await boot(page);
  await load(page, [[1, 'essentials.vco', 20, 40], [2, 'essentials.clock', 420, 40]], [], 0.55);
  const param = async (i: number) => JSON.stringify((await state(page)).modules[i].parameters ?? {});

  const dial = await centre(page, 'module-1', '.dial-wrap');
  await drag(page, dial, { x: dial.x, y: dial.y - 60 });
  const turned = await param(0);
  await doubleTap(page, dial);
  await expect.poll(() => param(0)).not.toBe(turned);

  const box = await centre(page, 'module-2', '.control-number');
  await drag(page, box, { x: box.x + 60, y: box.y });
  const changed = await param(1);
  expect(changed).not.toBe('{}');
  await doubleTap(page, box);
  await expect.poll(() => param(1)).not.toBe(changed);
  // The box the first tap opened is gone, and it did not write the old value back.
  await expect(page.locator('.readout-input')).toHaveCount(0);
  await page.waitForTimeout(200);
  expect(await param(1)).not.toBe(changed);

  let asked = '';
  page.once('dialog', d => { asked = d.message(); void d.accept('Lead'); });
  await doubleTap(page, await centre(page, 'module-1', '.module-title'));
  await expect.poll(async () => (await state(page)).ui.labels['1']).toBe('Lead');
  expect(asked).toContain('Instance label');
});

test('a long parameter list scrolls inside the screen instead of running off it', async ({ page }) => {
  await boot(page);
  await page.setViewportSize({ width: 844, height: 390 });
  await load(page, [[1, 'essentials.lfo', 20, 20], [2, 'essentials.chaos_lite', 620, 20]], [], 0.4);
  await hold(page, await centre(page, 'port-1-output-control', '.port-jack'));
  await page.getByTestId('context-map').tap();
  await tap(page, await centre(page, 'module-header-2'));
  await expect(menu(page)).toBeVisible();
  await inside(page, 'context-menu');
  const sizes = await menu(page).evaluate(el => ({ full: el.scrollHeight, shown: el.clientHeight }));
  expect(sizes.full).toBeGreaterThan(sizes.shown);
  // Scrolling the list must not pick from it.
  const list = (await menu(page).boundingBox())!;
  const from = { x: list.x + list.width / 2, y: list.y + list.height - 20 };
  await drag(page, from, { x: from.x, y: from.y - 120 });
  await expect(menu(page)).toBeVisible();
  expect((await state(page)).connections).toHaveLength(0);
});

test('Chord has a touch button for the sevenths that Shift gives a mouse', async ({ page }) => {
  await boot(page);
  await load(page, [[1, 'essentials.chord', 20, 20]], [], 0.6);
  await page.getByTestId('chord-mode-1-1').tap();
  await expect(page.getByTestId('chord-fill7-1')).toBeVisible();
});

for (const [width, height] of [[390, 844], [844, 390]]) {
  test(`bars stay on screen and Undo is in view at ${width}x${height}`, async ({ page }) => {
    await boot(page);
    await page.setViewportSize({ width, height });
    await settle(page, 20);
    for (const id of ['panic', 'open-settings', 'transport-play', 'transport-bpm', 'menu-toggle', 'undo', 'redo']) {
      const box = (await page.getByTestId(id).boundingBox())!;
      expect(box.x, id).toBeGreaterThanOrEqual(0);
      expect(box.x + box.width, id).toBeLessThanOrEqual(width);
      expect(box.width, id).toBeGreaterThanOrEqual(24);
    }
    // Nothing is wider than the screen, so nothing can be panned sideways off it.
    expect(await page.locator('.main').evaluate(el => el.scrollWidth)).toBeLessThanOrEqual(width);
    // The rest of the top bar is reached by scrolling it, at its full size.
    await page.getByTestId('shortcuts-btn').tap();
    await expect(page.getByTestId('shortcut-touch')).toBeVisible();
  });
}
