// SPDX-License-Identifier: GPL-3.0-only
// preset-files (workshop): export / import user presets as files, and presets riding in patches and share links.
import { expect, test, type Page } from '@playwright/test';
// @ts-expect-error Node is provided by Playwright; Studio's app tsconfig is browser-only.
import { readFileSync } from 'node:fs';
// @ts-expect-error Node globals come from Playwright.
const asFile = (name: string, text: string) => ({ name, mimeType: 'application/json', buffer: Buffer.from(text) });
import catalogue from '../public/wirescape_modules.json' with { type: 'json' };
import type { ModuleDescriptor } from '../src/modules/types';
import {
  MODULE_PRESETS, PRESET_FILE_FORMAT, buildPresetFile, describeMerge, mergeUserPresets, parsePresetFile,
  saveUserPreset, setUserPresetStorage, userPresets,
} from '../src/app/modulePresets';
import { decodePatch, encodePatch } from '../src/web/share';
import { boot, settle } from './helpers';
import { loadPresetFiles } from './presetData';

const ID = 'essentials.mix_filter';
const d = catalogue.modules.find(m => m.id === ID) as ModuleDescriptor;
const lookup = (id: string) => id === ID ? d : undefined;

class MemoryStorage {
  data = new Map<string, string>();
  getItem(k: string) { return this.data.get(k) ?? null; }
  setItem(k: string, v: string) { this.data.set(k, v); }
}

test.describe('preset files (library)', () => {
  test.beforeEach(() => {
    (MODULE_PRESETS as Record<string, unknown>)[ID] = loadPresetFiles()[ID]!;
    setUserPresetStorage(new MemoryStorage());
  });
  test.afterEach(() => {
    delete (MODULE_PRESETS as Record<string, unknown>)[ID];
    setUserPresetStorage(undefined);
  });

  test('export then import round-trips into an empty store', () => {
    saveUserPreset(d, 'Sub 70', { hp_freq: 30, lp_freq: 70, slope: 1 });
    saveUserPreset(d, 'Wide', { hp_freq: 20, lp_freq: 18000, slope: 0 });
    const file = buildPresetFile(ID)!;
    expect(file.format).toBe(PRESET_FILE_FORMAT);
    expect(file.version).toBe(1);
    const text = JSON.stringify(file);

    setUserPresetStorage(new MemoryStorage());
    expect(buildPresetFile()).toBeNull();
    const report = mergeUserPresets(parsePresetFile(text), lookup);
    expect(report).toMatchObject({ added: 2, renamed: [], unchanged: 0, skipped: 0 });
    expect(userPresets(ID)).toEqual(file.modules[ID]);
  });

  test('a name clash with different values is renamed; identical presets and bad entries are not added', () => {
    saveUserPreset(d, 'Sub 70', { hp_freq: 30, lp_freq: 70, slope: 1 });
    const incoming = {
      [ID]: [
        { name: 'Sub 70', params: { hp_freq: 30, lp_freq: 70, slope: 1 } },      // identical: unchanged
        { name: 'Sub 70', params: { hp_freq: 40, lp_freq: 80, slope: 1 } },      // clash: renamed
        { name: 'Sub feed', params: { hp_freq: 41, lp_freq: 81, slope: 1 } },    // built-in name: renamed
        { name: 'Broken', params: { hp_freq: -5 } },                             // out of range: skipped
        { name: 'No params' },                                                   // malformed: skipped
      ],
      'vendor.unknown': [{ name: 'X', params: {} }],                             // unknown module: skipped
    };
    const report = mergeUserPresets(incoming, lookup);
    expect(report.added).toBe(2);
    expect(report.unchanged).toBe(1);
    expect(report.skipped).toBe(3);
    expect(report.renamed.map(r => [r.from, r.to])).toEqual([['Sub 70', 'Sub 70 (2)'], ['Sub feed', 'Sub feed (2)']]);
    expect(userPresets(ID).map(p => p.name)).toEqual(['Sub 70', 'Sub 70 (2)', 'Sub feed (2)']);
    expect(describeMerge(report)).toContain('"Sub 70" is now "Sub 70 (2)"');
    // The same file again adds nothing.
    expect(mergeUserPresets(incoming, lookup)).toMatchObject({ added: 0 });
  });

  test('files that are not preset files are refused with a message', () => {
    expect(() => parsePresetFile('nope')).toThrow('not JSON');
    expect(() => parsePresetFile('{"format":"wirescape.native.patch"}')).toThrow('not a Wirescape preset file');
    expect(() => parsePresetFile(`{"format":"${PRESET_FILE_FORMAT}","version":2,"modules":{}}`)).toThrow('newer');
  });
});

const card = (page: Page) => page.getByTestId('module-presets-1');
async function addWithPreset(page: Page): Promise<void> {
  await boot(page);
  await page.evaluate(() => localStorage.removeItem('wirescape.modulePresets.v1'));
  await page.evaluate(t => window.__wirescapeTest.addModule(t), ID);
  await settle(page);
  await page.evaluate(() => window.__wirescapeTest.commitParam(1, 'lp_freq', 70));
  await settle(page);
  await page.getByTestId('preset-save-1').click();
  await page.getByTestId('preset-name-1').fill('Sub 70');
  await page.getByTestId('preset-name-1').press('Enter');
  await settle(page);
}
const stored = (page: Page) => page.evaluate(() => localStorage.getItem('wirescape.modulePresets.v1'));

test('card menu: export downloads a preset file, import merges it back and reports a clash', async ({ page }) => {
  await addWithPreset(page);
  await page.getByTestId('preset-menu-1').click();
  const [download] = await Promise.all([
    page.waitForEvent('download'), page.getByTestId('preset-export-1').click()]);
  const file = JSON.parse(readFileSync((await download.path())!, 'utf8'));
  expect(file).toMatchObject({ format: PRESET_FILE_FORMAT, version: 1 });
  expect(file.modules[ID].map((p: any) => p.name)).toEqual(['Sub 70']);
  expect(download.suggestedFilename()).toContain('essentials.mix_filter');

  // Import the same file: identical, nothing new.
  await page.getByTestId('preset-menu-1').click();
  let [chooser] = await Promise.all([page.waitForEvent('filechooser'), page.getByTestId('preset-import-1').click()]);
  await chooser.setFiles(asFile('p.json', JSON.stringify(file)));
  await expect(page.getByTestId('toast').last()).toContainText('Imported 0 presets');

  // Same name, different values: stored as "Sub 70 (2)".
  file.modules[ID][0].params.lp_freq = 90;
  await page.getByTestId('preset-menu-1').click();
  [chooser] = await Promise.all([page.waitForEvent('filechooser'), page.getByTestId('preset-import-1').click()]);
  await chooser.setFiles(asFile('p.json', JSON.stringify(file)));
  await expect(page.getByTestId('toast').last()).toContainText('"Sub 70" is now "Sub 70 (2)"');
  await expect(card(page).locator('optgroup[label="My presets"] option')).toHaveText(['Sub 70', 'Sub 70 (2)']);

  // A file that is not a preset file is refused.
  await page.getByTestId('preset-menu-1').click();
  [chooser] = await Promise.all([page.waitForEvent('filechooser'), page.getByTestId('preset-import-1').click()]);
  await chooser.setFiles(asFile('x.json', '{"format":"wirescape.native.patch"}'));
  await expect(page.getByTestId('toast').last()).toContainText('not a Wirescape preset file');
});

test('export is disabled with no saved presets', async ({ page }) => {
  await boot(page);
  await page.evaluate(() => localStorage.removeItem('wirescape.modulePresets.v1'));
  await page.evaluate(t => window.__wirescapeTest.addModule(t), ID);
  await settle(page);
  await page.getByTestId('preset-menu-1').click();
  await expect(page.getByTestId('preset-export-1')).toBeDisabled();
  await expect(page.getByTestId('preset-export-all-1')).toBeDisabled();
  await expect(page.getByTestId('preset-import-1')).toBeEnabled();
});

test('a saved patch carries the user presets for its modules and merges them on open', async ({ page }) => {
  await addWithPreset(page);
  // A preset for a module the patch does not use must not ride along.
  await page.evaluate(() => {
    const raw = JSON.parse(localStorage.getItem('wirescape.modulePresets.v1')!);
    raw.modules['essentials.vco'] = [{ name: 'Other', params: { frequency: 220 } }];
    localStorage.setItem('wirescape.modulePresets.v1', JSON.stringify(raw));
  });
  const [download] = await Promise.all([page.waitForEvent('download'), page.getByTestId('save-patch').click()]);
  const saved = JSON.parse(readFileSync((await download.path())!, 'utf8'));
  expect(Object.keys(saved.ui.modulePresets)).toEqual([ID]);
  expect(saved.ui.modulePresets[ID][0].name).toBe('Sub 70');

  // Fresh browser state: open the file, presets come back in the menu and in the user store.
  await page.evaluate(() => localStorage.removeItem('wirescape.modulePresets.v1'));
  await page.evaluate(p => window.__wirescapeTest.load(p, 'Carried'), saved);
  await settle(page);
  await expect(page.getByTestId('toast').last()).toContainText('Imported 1 preset');
  await expect(card(page).locator('optgroup[label="My presets"] option')).toHaveText(['Sub 70']);
  // Loading it again adds nothing.
  await page.evaluate(p => window.__wirescapeTest.load(p, 'Carried'), saved);
  await settle(page);
  expect(JSON.parse((await stored(page))!).modules[ID]).toHaveLength(1);
  // The carried data stays in the document, so the engine/host round trip keeps it.
  expect((await page.evaluate(() => window.__wirescapeTest.state())).ui.modulePresets[ID]).toHaveLength(1);
});

test('an old patch with no presets saves and loads unchanged', async ({ page }) => {
  await boot(page);
  await page.evaluate(() => localStorage.removeItem('wirescape.modulePresets.v1'));
  const old = {
    format: 'wirescape.native.patch', version: 2, vendorExtension: { a: 1 },
    modules: [{ id: 1, module: ID, parameters: { hp_freq: 40 } }], connections: [],
    ui: { positions: { 1: [10, 10] }, labels: {}, view: { x: 0, y: 0, zoom: 1 } },
  };
  await page.evaluate(p => window.__wirescapeTest.load(p, 'Old'), old);
  await settle(page);
  const out = await page.evaluate(() => window.__wirescapeTest.saveWithPresets());
  expect(out.ui.modulePresets).toBeUndefined();
  expect(out.vendorExtension).toEqual({ a: 1 });
  expect(await page.evaluate(() => window.__wirescapeTest.state().modules[0].parameters)).toEqual({ hp_freq: 40 });
});

test('presets survive a share link', async ({ page }) => {
  await addWithPreset(page);
  const patch = await page.evaluate(() => window.__wirescapeTest.saveWithPresets());
  const hash = await encodePatch(patch);
  const decoded = await decodePatch(hash);
  expect(decoded?.ui?.modulePresets).toEqual(patch.ui.modulePresets);

  await page.evaluate(() => localStorage.removeItem('wirescape.modulePresets.v1'));
  await page.evaluate(p => window.__wirescapeTest.load(p, 'Shared patch'), decoded);
  await settle(page);
  await expect(card(page).locator('optgroup[label="My presets"] option')).toHaveText(['Sub 70']);
});
