// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, centre, knob, settle, state } from './helpers';

// Drum Machine pane (option C, notes/items/drum-module-ui.md): grid, strip, step edit with locks, mute, pages, playheads.
const TYPE = 'essentials.drum_machine';
const TRACK_IDS = ['kick', 'snare', 'clap', 'ch', 'oh', 'cym', 'm1', 'm2'];

async function load(page: Page, pattern: Record<string, unknown>, parameters: Record<string, number> = {}, readouts = false): Promise<void> {
  await boot(page);
  await page.evaluate(({ type, pattern, parameters, readouts, ids }) => {
    const api = window.__wirescapeTest;
    if (readouts) {
      // The engine's hello.catalogue declares the readouts; the static catalogue does not.
      const decl = ids.map((id: string) => ({ id, name: id, unit: '', minimum: 0, maximum: 16777215, hint: 0, decimals: 0 }));
      api.registry.replace(api.registry.all.map((d: any) => d.id === type ? { ...d, readouts: decl } : d));
    }
    api.load({
      format: 'wirescape.native.patch', version: 2,
      modules: [{ id: 1, module: type, parameters, data: { pattern } }], connections: [],
      ui: { positions: { 1: [40, 40] }, view: { x: 0, y: 0, zoom: 1 } },
    }, 'Drums');
  }, { type: TYPE, pattern, parameters, readouts, ids: TRACK_IDS });
  await settle(page);
}
const beat = { steps_kick: [{ on: true }, {}, {}, {}, { on: true }], steps_snare: [{}, {}, {}, {}, { on: true, accent: true }], length_cym: 32 };
const cell = (page: Page, track: string, k: number) => page.getByTestId(`drm-cell-1-${track}-${k}`);
const pattern = async (page: Page) => (await state(page)).modules.find((m: any) => m.id === 1).data?.pattern ?? {};
const param = async (page: Page, id: string) => (await state(page)).modules.find((m: any) => m.id === 1).parameters?.[id];

test('renders the strip, eight rows of sixteen steps, and the knob tiers', async ({ page }) => {
  await load(page, beat);
  await expect(page.getByTestId('drm-1')).toBeVisible();
  for (const t of TRACK_IDS) await expect(page.getByTestId(`drm-row-1-${t}`).locator('.drm-cell')).toHaveCount(16);
  await expect(cell(page, 'kick', 0)).toHaveClass(/\bon\b/);
  await expect(cell(page, 'kick', 1)).not.toHaveClass(/\bon\b/);
  await expect(cell(page, 'snare', 4)).toHaveClass(/\bacc\b/);
  // Strip: the kick's sound; Tune and Decay are the pane's 64 px M, the rest Studio's S.
  await expect(page.getByTestId('drm-strip-1-kick')).toBeVisible();
  await expect(page.getByTestId('drm-strip-1-snare')).toBeHidden();
  const size = (id: string) => knob(page, 1, id).locator('svg.knob-svg').getAttribute('width');
  expect(await size('kick_tune')).toBe('64');
  expect(await size('kick_decay')).toBe('64');
  expect(await size('kick_attack')).toBe('38');
  // Row Level/Pan: XS (30 px), bare; globals XS with labels.
  expect(await size('kick_level')).toBe('30');
  await expect(knob(page, 1, 'kick_level').locator('.knob-labels')).toBeHidden();
  expect(await size('seed')).toBe('30');
  await expect(knob(page, 1, 'seed').locator('.control-label')).toHaveText('Seed');
  // Selecting a track shows its strip.
  await page.getByTestId('drm-track-1-m1').click();
  await expect(page.getByTestId('drm-strip-1-m1')).toBeVisible();
  await expect(knob(page, 1, 'm1_model').locator('.control-readout')).toHaveText('Tom');
  await expect(page.getByTestId('drm-screen-1')).toContainText('M1');
});

test('a click toggles a step, writes the pattern slot, and undoes', async ({ page }) => {
  await load(page, beat);
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
  await cell(page, 'kick', 2).click();
  await settle(page);
  await expect(cell(page, 'kick', 2)).toHaveClass(/\bon\b/);
  let p = await pattern(page);
  expect(p.steps_kick[2]).toMatchObject({ on: true });
  expect(p.steps_kick[0]).toMatchObject({ on: true });
  expect(p.length_cym).toBe(32);
  expect(p.speed_kick).toBe('1/16');
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
  // Alt-click accents (and turns on) a step.
  await cell(page, 'clap', 3).click({ modifiers: ['Alt'] });
  await settle(page);
  p = await pattern(page);
  expect(p.steps_clap[3]).toMatchObject({ on: true, accent: true });
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
  await page.evaluate(() => window.__wirescapeTest.undo());
  await settle(page, 6);
  p = await pattern(page);
  expect(p.steps_clap ?? []).toHaveLength(0);
  await expect(cell(page, 'clap', 3)).not.toHaveClass(/\bon\b/);
  await expect(cell(page, 'kick', 2)).toHaveClass(/\bon\b/);
});

test('holding a step and turning a knob writes a lock for that step only', async ({ page }) => {
  await load(page, beat);
  const box = (await cell(page, 'snare', 4).boundingBox())!;
  await page.mouse.move(centre(box).x, centre(box).y);
  await page.mouse.down();
  await page.waitForTimeout(450);
  await page.mouse.up();
  await settle(page);
  await expect(page.getByTestId('drm-step-id-1')).toContainText('SD 05');
  await expect(cell(page, 'snare', 4)).toHaveClass(/\bsel\b/);
  await expect(page.getByTestId('drm-1')).toHaveClass(/lockmode/);
  await expect(knob(page, 1, 'snare_tune')).toHaveClass(/drm-lockable/);
  await expect(knob(page, 1, 'snare_random')).not.toHaveClass(/drm-lockable/);
  // Drag Tune up: a lock, not a track value.
  const dial = (await knob(page, 1, 'snare_tune').locator('.dial-wrap').boundingBox())!;
  await page.mouse.move(centre(dial).x, centre(dial).y);
  await page.mouse.down();
  await page.mouse.move(centre(dial).x, centre(dial).y - 40, { steps: 6 });
  await page.mouse.up();
  await settle(page);
  const p = await pattern(page);
  expect(p.steps_snare[4].lock_mask).toBe(1 << 3);
  expect(p.steps_snare[4].locks[3]).toBeGreaterThan(5);
  expect(p.steps_snare[4].locks).toHaveLength(8);
  expect(await param(page, 'snare_tune')).toBeUndefined();
  await expect(knob(page, 1, 'snare_tune')).toHaveClass(/drm-locked/);
  await expect(cell(page, 'snare', 4)).toHaveClass(/\blk\b/);
  await expect(page.getByTestId('drm-step-locks-1')).toContainText('Tune');
  await expect(page.getByTestId('drm-screen-1')).toContainText('(lock)');
  // The row's Level is lockable too; another row's is not.
  await expect(knob(page, 1, 'snare_level')).toHaveClass(/drm-lockable/);
  await expect(knob(page, 1, 'kick_level')).not.toHaveClass(/drm-lockable/);
  // Step bar edits: ratchet, then clear the lock with its chip.
  await page.getByTestId('drm-step-ratchet-1-3').click();
  await settle(page);
  expect((await pattern(page)).steps_snare[4].ratchet).toBe(3);
  await page.getByTestId('drm-step-unlock-1-tune').click();
  await settle(page);
  expect((await pattern(page)).steps_snare[4].lock_mask).toBeUndefined();
  // Esc leaves step edit; the knob writes the track value again.
  await page.keyboard.press('Escape');
  await settle(page);
  await expect(page.getByTestId('drm-1')).not.toHaveClass(/lockmode/);
  await expect(knob(page, 1, 'snare_tune')).not.toHaveClass(/drm-lockable/);
});

test('mute toggles the track parameter', async ({ page }) => {
  await load(page, beat);
  const mute = page.getByTestId('drm-mute-1-ch');
  await mute.click();
  await settle(page);
  expect(await param(page, 'ch_mute')).toBe(1);
  await expect(mute).toHaveClass(/\bon\b/);
  await mute.click();
  await settle(page);
  expect(await param(page, 'ch_mute')).toBe(0);
  await expect(mute).not.toHaveClass(/\bon\b/);
});

test('page buttons follow the longest track; Len drags the length', async ({ page }) => {
  await load(page, beat);
  await expect(page.getByTestId('drm-page-1-1')).toBeEnabled();
  await expect(page.getByTestId('drm-page-1-2')).toBeDisabled();
  await page.getByTestId('drm-page-1-1').click();
  await settle(page);
  await expect(page.getByTestId('drm-page-1-1')).toHaveClass(/\bon\b/);
  await expect(cell(page, 'cym', 0)).not.toHaveClass(/\bout\b/);
  await expect(cell(page, 'kick', 0)).toHaveClass(/\bout\b/);
  await cell(page, 'cym', 2).click();
  await settle(page);
  expect((await pattern(page)).steps_cym[18]).toMatchObject({ on: true });
  // Drag the kick's Len up by eight steps (6 px a step).
  const len = page.getByTestId('drm-len-1-kick');
  await expect(len).toHaveText('16');
  const b = (await len.boundingBox())!;
  await page.mouse.move(centre(b).x, centre(b).y);
  await page.mouse.down();
  await page.mouse.move(centre(b).x, centre(b).y - 48, { steps: 8 });
  await page.mouse.up();
  await settle(page);
  await expect(len).toHaveText('24');
  expect((await pattern(page)).length_kick).toBe(24);
});

test('playheads, hits and the position come from the readouts', async ({ page }) => {
  await load(page, beat, { ch_lfo_depth: 0.5 }, true);
  // kick: step 5 playing, 1 hit; beat 9.5 (bar 3, beat 2); closed hat LFO at +0.5.
  const pack = (step: number, hits: number, lfo: number, hi: number) =>
    (hi << 18) | (Math.round((lfo + 1) * 127) << 10) | (hits << 7) | step;
  const set = (v: Record<string, number>) => page.evaluate(vals => { window.__wirescapeTest.engine.readoutValues[1] = vals; }, v);
  await set({ kick: pack(5, 1, 0, 9), snare: pack(2, 0, 0, 0), clap: pack(0, 0, 0, 32), ch: pack(0, 0, 0.5, 0), oh: 0, cym: 0, m1: 0, m2: 0 });
  await expect(cell(page, 'kick', 4)).toHaveClass(/\bplay\b/);
  await expect(cell(page, 'snare', 1)).toHaveClass(/\bplay\b/);
  await expect(page.getByTestId('drm-pos-1')).toHaveText('3.2');
  await expect(page.getByTestId('drm-page-1-0')).toHaveClass(/\bph\b/);
  const bar = await page.getByTestId('drm-lfo-1-ch').locator('i').evaluate(e => parseFloat((e as HTMLElement).style.width));
  expect(bar).toBeGreaterThan(15);
  await expect(page.getByTestId('drm-lfo-1-ch')).toContainText('PAN');
});
