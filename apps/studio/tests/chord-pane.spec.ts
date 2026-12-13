// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, settle, state } from './helpers';

// chord-ui: the Chord card (variant B "Keys"). New Chords start in Scale mode; key, scale and
// size are written by name; Fill is one undo step; the picker names chords on their note; old
// patches without `mode` stay in Shifts. The fake engine sends no Chord readouts, so the live
// test injects the descriptor's readouts and publishes values the way readouts-panel.spec does.

const params = async (page: Page, id: number): Promise<Record<string, number>> =>
  (await state(page)).modules.find((m: any) => m.id === id)?.parameters ?? {};
const checked = (page: Page, testid: string) => expect(page.getByTestId(testid)).toHaveAttribute('aria-checked', 'true');

test('a new Chord starts in Scale; key, scale, size, Fill and the picker write the patch', async ({ page }) => {
  await boot(page);
  const id: number = await page.evaluate(() => window.__wirescapeTest.addModule('essentials.chord'));
  await settle(page);
  await expect(page.getByTestId(`chord-pane-${id}`)).toBeVisible();
  // Scale mode, C Major.
  await checked(page, `chord-mode-${id}-2`);
  await expect(page.getByTestId(`chord-keysel-${id}`)).toHaveValue('0');
  await expect(page.getByTestId(`chord-scalesel-${id}`)).toHaveValue('1');
  expect((await params(page, id)).mode).toBe(2);
  await expect(page.getByTestId(`chord-chip-${id}-2`)).toHaveText('Dm');
  await expect(page.getByTestId(`chord-chip-${id}-1`)).toHaveClass(/\bout\b/);

  // D Dorian, Sevenths.
  await page.getByTestId(`chord-keysel-${id}`).selectOption('2');
  await page.getByTestId(`chord-scalesel-${id}`).selectOption('4');
  await page.getByTestId(`chord-size-${id}-1`).click();
  let p = await params(page, id);
  expect([p.key, p.scale, p.size]).toEqual([2, 4, 1]);
  await expect(page.getByTestId(`chord-chip-${id}-7`)).toHaveText('G7');

  // Chords mode; Shift+Fill (sevenths) writes c0..c11 in one undo step.
  await page.getByTestId(`chord-mode-${id}-1`).click();
  expect((await params(page, id)).mode).toBe(1);
  await expect(page.getByTestId(`chord-fill-${id}`)).toBeVisible();
  const before = await params(page, id);
  await page.getByTestId(`chord-fill-${id}`).click({ modifiers: ['Shift'] });
  p = await params(page, id);
  // D Dorian sevenths: Cmaj7 . Dm7 . Em7 Fmaj7 . G7 . Am7 . Bm7b5
  expect(Array.from({ length: 12 }, (_, i) => p[`c${i}`])).toEqual([8, 0, 9, 0, 9, 8, 0, 10, 0, 9, 0, 11]);
  await expect(page.getByTestId(`chord-chip-${id}-11`)).toHaveText('Bm7♭5');
  await page.evaluate(() => { window.__wirescapeTest.flushHistory(); window.__wirescapeTest.undo(); });
  await settle(page);
  p = await params(page, id);
  expect(Array.from({ length: 12 }, (_, i) => p[`c${i}`])).toEqual(Array.from({ length: 12 }, (_, i) => before[`c${i}`]));
  expect(p.mode).toBe(1);
  await expect(page.getByTestId(`chord-chip-${id}-11`)).toHaveText('B°');

  // The picker names each option on its note; m9 on E.
  await page.getByTestId(`chord-chip-${id}-4`).click();
  const pop = page.getByTestId(`chord-pop-${id}`);
  await expect(pop).toBeVisible();
  await expect(page.getByTestId(`chord-opt-${id}-2`)).toHaveText('Em');
  await expect(page.getByTestId(`chord-opt-${id}-2`)).toHaveAttribute('aria-pressed', 'true');
  await page.getByTestId(`chord-opt-${id}-15`).click();
  await expect(pop).toHaveCount(0);
  expect((await params(page, id)).c4).toBe(15);
  await expect(page.getByTestId(`chord-chip-${id}-4`)).toHaveText('Em9');
});

test('an old patch without mode stays in Shifts', async ({ page }) => {
  await boot(page);
  await page.evaluate(() => window.__wirescapeTest.load({
    format: 'wirescape.native.patch', version: 2,
    modules: [{ id: 3, module: 'essentials.chord', parameters: { enable1: 1, shift1: 3, enable2: 1, shift2: 7 } }],
    connections: [], ui: { positions: { 3: [60, 60] }, view: { x: 0, y: 0, zoom: 1 } },
  }, 'Old chord'));
  await settle(page);
  await checked(page, 'chord-mode-3-0');
  await expect(page.getByTestId('chord-shift-3-1')).toHaveText('+3 m3');
  await expect(page.getByTestId('chord-shift-3-2')).toHaveText('+7 P5');
  await expect(page.getByTestId('chord-enable-3-3')).toHaveAttribute('aria-pressed', 'false');
  await expect(page.getByTestId('chord-chip-3-0')).toHaveText('Cm');
  expect((await params(page, 3)).mode).toBeUndefined();
});

test('readouts drive now playing, the notes and the progression strip', async ({ page }) => {
  await boot(page);
  await page.evaluate(() => {
    const api = window.__wirescapeTest;
    const chord = api.registry.all.find((d: any) => d.id === 'essentials.chord');
    api.registry.replace([...api.registry.all.filter((d: any) => d !== chord), { ...chord, readouts: [
      { id: 'root', name: 'Root', unit: '', minimum: -1, maximum: 127, hint: 0, decimals: 0 },
      { id: 'quality', name: 'Chord', unit: '', minimum: 0, maximum: 15, hint: 0, decimals: 0 },
      { id: 'held', name: 'Held', unit: '', minimum: 0, maximum: 16, hint: 2, decimals: 0 },
      { id: 'count', name: 'Count', unit: '', minimum: 0, maximum: 16777215, hint: 0, decimals: 0 }] }]);
    api.load({
      format: 'wirescape.native.patch', version: 2,
      modules: [{ id: 4, module: 'essentials.chord', parameters: { mode: 2, size: 1 } }],
      connections: [], ui: { positions: { 4: [60, 60] }, view: { x: 0, y: 0, zoom: 1 } },
    }, 'Live chord');
  });
  const publish = (v: Record<string, number>) =>
    page.evaluate(vals => { window.__wirescapeTest.engine.readoutValues[4] = vals; }, v);
  await expect(page.getByTestId('chord-name-4')).toHaveText('—');
  await expect(page.getByTestId('readouts-4')).toBeHidden();
  await publish({ root: 62, quality: 0, held: 1, count: 1 });
  await expect(page.getByTestId('chord-name-4')).toHaveText('Dm7');
  await expect(page.getByTestId('chord-numeral-4')).toHaveText('ii7');
  await expect(page.getByTestId('chord-notes-4')).toHaveText('D4F4A4C5');
  await expect(page.locator('[data-testid="chord-pane-4"] .chd-now')).toHaveAttribute('data-state', 'live');
  await expect(page.getByTestId('chord-key-4-2')).toHaveClass(/\blive\b/);
  await publish({ root: 62, quality: 0, held: 0, count: 1 });
  await expect(page.locator('[data-testid="chord-pane-4"] .chd-now')).toHaveAttribute('data-state', 'after');
  await publish({ root: 67, quality: 0, held: 1, count: 2 });
  await expect(page.getByTestId('chord-name-4')).toHaveText('G7');
  await publish({ root: 67, quality: 0, held: 0, count: 3 }); // the same chord again is a new chip
  await expect(page.getByTestId('chord-prog-4').locator('.chd-pchip')).toHaveText(['Dm7', 'G7', 'G7']);
  // Telemetry runs at frame rate: wait for each chord before sending the next.
  for (let n = 4; n <= 12; n++) {
    await publish({ root: n % 2 ? 65 : 60, quality: 0, held: 0, count: n });
    await expect(page.getByTestId('chord-name-4')).toHaveText(n % 2 ? 'Fmaj7' : 'Cmaj7');
  }
  await expect(page.getByTestId('chord-prog-4').locator('.chd-pchip')).toHaveCount(8);
  // View only: nothing about the progression is saved.
  expect(JSON.stringify(await state(page))).not.toContain('Dm7');
});
