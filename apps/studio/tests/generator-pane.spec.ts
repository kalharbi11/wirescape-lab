import { test, expect, type Page } from '@playwright/test';
import { boot, settle, state } from './helpers';

// Generator pane: style chips, Roll, and the lane preview decoded from the readouts. The fake engine sends no
// readouts, so the tests inject the descriptor's readouts the way sequencer-pane.spec.ts does.

const ID = 'essentials.pattern_generator';
const params = async (page: Page, id: number): Promise<any> =>
  (await state(page)).modules.find((m: any) => m.id === id)?.parameters ?? {};

async function add(page: Page): Promise<void> {
  await boot(page);
  await page.evaluate(() => {
    const api = window.__wirescapeTest;
    const d = api.registry.all.find((x: any) => x.id === 'essentials.pattern_generator');
    const r = (id: string, max: number) => ({ id, name: id, unit: '', minimum: 0, maximum: max, hint: 0, decimals: 0 });
    api.registry.replace([...api.registry.all.filter((x: any) => x !== d), { ...d, readouts: [
      r('page', 16777215), ...[1, 2, 3, 4, 5, 6].map(n => r(`d${n}`, 16777215)), r('play', 16777215)] }]);
    api.load({ format: 'wirescape.native.patch', version: 2, modules: [{ id: 5, module: 'essentials.pattern_generator' }],
      connections: [], ui: { positions: { 5: [60, 60] }, view: { x: 0, y: 0, zoom: 1 } } }, 'Gen');
  });
  await settle(page);
}

/** Pack 16 nine-bit codes the way the module's write_readouts does. */
function pack(codes: Record<number, number>): number[] {
  const bits = [0, 0, 0, 0, 0, 0];
  for (let i = 0; i < 16; i++) {
    const code = codes[i] ?? 0;
    for (let b = 0; b < 9; b++) if (code & (1 << b)) bits[Math.floor((i * 9 + b) / 24)]! |= 1 << ((i * 9 + b) % 24);
  }
  return bits;
}

test('renders, chips set the style and the name follows', async ({ page }) => {
  await add(page);
  await expect(page.getByTestId('gen-pane-5')).toBeVisible();
  await expect(page.getByTestId('gen-name-5')).toHaveText('House');
  await expect(page.getByTestId('gen-style-5-0')).toHaveAttribute('aria-pressed', 'true');
  await page.getByTestId('gen-style-5-14').click();
  expect((await params(page, 5)).style).toBe(14);
  await expect(page.getByTestId('gen-name-5')).toHaveText('Amapiano');
  await expect(page.getByTestId('gen-style-5-14')).toHaveAttribute('aria-pressed', 'true');
  await expect(page.getByTestId('gen-style-5-0')).toHaveAttribute('aria-pressed', 'false');
  expect(await page.locator('[data-testid^="gen-style-5-"]').count()).toBe(30);
});

test('Roll sets a new seed in range and it shows', async ({ page }) => {
  await add(page);
  const seen = new Set<number>();
  for (let n = 0; n < 4; n++) {
    await page.getByTestId('gen-roll-5').click();
    const s = (await params(page, 5)).seed;
    expect(Number.isInteger(s)).toBe(true);
    expect(s).toBeGreaterThanOrEqual(0);
    expect(s).toBeLessThanOrEqual(9999);
    await expect(page.getByTestId('gen-seed-5')).toHaveText(String(s));
    seen.add(s);
  }
  expect(seen.size).toBeGreaterThan(1);
});

test('the preview decodes pages from the readouts and the playhead follows play', async ({ page }) => {
  await add(page);
  const cell = (l: number, i: number) => page.getByTestId(`gen-cell-5-${l}-${i}`);
  // Lane 1, chunk 0, length 16, speed index 1 (1/16), generation 3. Codes: loud, mid, loud + alternate sound, soft with a chance, tie.
  const head = 0 | (15 << 4) | (1 << 10) | (3 << 13);
  const d = pack({ 0: 4, 4: 3, 8: 4 | (1 << 3), 12: 5, 2: 1 });
  await page.evaluate(({ head, d }) => {
    window.__wirescapeTest.engine.readoutValues[5] = { page: head, d1: d[0], d2: d[1], d3: d[2], d4: d[3], d5: d[4], d6: d[5], play: 0xffffff };
  }, { head, d });
  await expect(cell(1, 0)).toHaveClass(/\baccent\b/);
  await expect(cell(1, 4)).toHaveAttribute('data-level', '3');
  await expect(cell(1, 8)).toHaveClass(/\balt\b/);
  await expect(cell(1, 12)).toHaveAttribute('data-level', '2');
  await expect(cell(1, 12)).toHaveClass(/\bcond\b/);
  await expect(cell(1, 2)).toHaveAttribute('data-level', '1');
  await expect(cell(1, 1)).toHaveAttribute('data-level', '0');
  await expect(cell(1, 15)).toBeVisible();
  await expect(cell(1, 16)).toBeHidden();
  await expect(page.getByTestId('gen-pane-5')).toHaveAttribute('data-gen', '3');
  await expect(page.locator('.gen-cell.play')).toHaveCount(0);
  // Playing: lane 1 at step 4, lane 2 at 9, lane 3 at 2, lane 4 at 15.
  await page.evaluate(() => { window.__wirescapeTest.engine.readoutValues[5].play = 4 | (9 << 6) | (2 << 12) | (15 << 18); });
  await expect(cell(1, 4)).toHaveClass(/\bplay\b/);
  await expect(cell(2, 9)).toHaveClass(/\bplay\b/);
  await expect(cell(3, 2)).toHaveClass(/\bplay\b/);
  await expect(cell(4, 15)).toHaveClass(/\bplay\b/);
  await expect(page.locator('.gen-cell.play')).toHaveCount(4);
  // A second chunk of lane 1 (length 32) fills steps 16-31 and the lane grows.
  const head2 = 1 | (31 << 4) | (1 << 10);
  const d2 = pack({ 3: 4 });
  await page.evaluate(({ head2, d2 }) => {
    const r = window.__wirescapeTest.engine.readoutValues[5];
    window.__wirescapeTest.engine.readoutValues[5] = { ...r, page: head2, d1: d2[0], d2: d2[1], d3: d2[2], d4: d2[3], d5: d2[4], d6: d2[5] };
  }, { head2, d2 });
  await expect(cell(1, 31)).toBeVisible();
  await expect(cell(1, 19)).toHaveClass(/\baccent\b/);
  await expect(cell(1, 0)).toHaveClass(/\baccent\b/);
});

test('catalogue lists the module and the pane replaces the generic knobs', async ({ page }) => {
  await add(page);
  expect(await page.evaluate((id) => !!window.__wirescapeTest.registry.all.find((x: any) => x.id === id), ID)).toBe(true);
  await expect(page.getByTestId('knob-5-density')).toBeVisible();
  await expect(page.getByTestId('knob-5-shuffle')).toBeVisible();
});
