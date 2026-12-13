// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, settle } from './helpers';
import raw from '../public/wirescape_modules.json' with { type: 'json' };

const catalogue = raw as { modules: { id: string; name: string; category: string; keywords?: string[] }[] };

test('every module has at least 3 keywords', () => {
  const lacking = catalogue.modules.filter(m => (m.keywords ?? []).length < 3).map(m => m.id);
  expect(lacking,
    `Modules with fewer than 3 keywords: ${lacking.join(', ')}. Add "keywords": [...] (lowercase words that are not the name: ` +
    'type, function, abbreviations, inspiration) to modules/<x>/presentation.json, or to its entry in ' +
    'apps/studio/public/catalogue-presentation.json for stock modules, then run python tools/gen_ui_catalogue.py.').toEqual([]);
  for (const m of catalogue.modules) for (const k of m.keywords!) expect(k, `${m.id} keyword`).toBe(k.toLowerCase().trim());
});

async function openQuickAdd(page: Page) {
  await boot(page);
  await page.mouse.dblclick(1100, 600);
  await settle(page);
  await expect(page.getByTestId('quick-add')).toBeVisible();
}
const rowIds = (page: Page) => page.evaluate(() =>
  [...document.querySelectorAll<HTMLElement>('[data-testid="quick-add"] .quick-row')].map(r => r.dataset.testid!.slice('quick-add-'.length)));

test('quick-add with an empty query shows category headers in library order', async ({ page }) => {
  await openQuickAdd(page);
  const heads = await page.evaluate(() => [...document.querySelectorAll('[data-testid="quick-add"] .quick-group')].map(h => h.textContent));
  expect(heads.length).toBeGreaterThan(8);
  expect(heads[0]).toBe('OSCILLATOR');
  expect(heads[heads.length - 1]).toBe('OUTPUT');
  expect(new Set(heads).size).toBe(heads.length);
  // Headers are not rows: arrow keys and Enter only ever land on modules.
  const ids = await rowIds(page);
  expect(ids.length).toBe(catalogue.modules.length);
  await page.getByTestId('quick-add-input').press('ArrowDown');
  await page.getByTestId('quick-add-input').press('Enter');
  await settle(page);
  const added = await page.evaluate(() => window.__wirescapeTest.state().modules.map((m: any) => m.module));
  expect(added).toEqual([ids[1]]);
});

test('keyword search finds modules by words that are not their name', async ({ page }) => {
  await openQuickAdd(page);
  const input = page.getByTestId('quick-add-input');
  const ids = async (q: string) => { await input.fill(q); await settle(page, 1); return rowIds(page); };

  // The compressor itself first (name), then modules that only say "compressor" in their keywords.
  const comp = await ids('compressor');
  expect(comp[0]).toBe('essentials.compressor');
  expect(comp).toContain('essentials.limiter');
  expect(comp).not.toContain('fx.reverb');

  const mutable = await ids('mutable');
  for (const id of ['ports.macro_oscillator', 'ports.modal_resonator', 'ports.modal_voice', 'ports.random_sampler', 'ports.texture_cloud'])
    expect(mutable, id).toContain(id);

  const modal = await ids('modal');
  expect(modal.slice(0, 2).sort()).toEqual(['ports.modal_resonator', 'ports.modal_voice']);

  // "vco": the VCO itself (name) ranks above voices that only carry the keyword.
  const vco = await ids('vco');
  expect(vco[0]).toBe('essentials.vco');
  for (const id of ['guttr', 'ports.macro_oscillator', 'ports.modal_voice']) expect(vco, id).toContain(id);
  const voice = await ids('voice');
  expect(voice).toContain('essentials.vco');
  expect(voice).toContain('guttr');

  // Every word must match: "mutable reverb" is Texture Cloud, not every Mutable port.
  expect(await ids('mutable shimmer')).toEqual(['ports.texture_cloud']);
});

test('a keyword-only match shows the keyword, a name match does not', async ({ page }) => {
  await openQuickAdd(page);
  const input = page.getByTestId('quick-add-input');
  await input.fill('compressor');
  await settle(page, 1);
  await expect(page.getByTestId('quick-kw-essentials.limiter')).toHaveText(/compressor/);
  await expect(page.getByTestId('quick-kw-essentials.compressor')).toHaveCount(0);
});

test('library keeps its category groups while searching by keyword', async ({ page }) => {
  await boot(page);
  await page.getByTestId('library-search').fill('mutable');
  await settle(page, 1);
  const groups = await page.evaluate(() => [...document.querySelectorAll('.library-group')].map(h => h.textContent));
  expect(groups).toEqual(['OSCILLATOR', 'SYNTH VOICE', 'EFFECT', 'RANDOM']);
  await expect(page.getByTestId('library-item-ports.modal_voice')).toBeVisible();
});
