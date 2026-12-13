// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';

// The wasm engine's hello catalogue replaces Studio's registry, so its categories (not the static
// catalogue's) are what the Library shows. They once were all "Native".
test('web library groups modules by category, not one NATIVE group', async ({ page }) => {
  await page.goto('./');
  await page.getByTestId('web-start').click();
  await expect(page.locator('body')).toHaveAttribute('data-ready', 'true');
  const groups = await page.evaluate(() => [...document.querySelectorAll('.library-group')].map(h => h.textContent));
  expect(groups).not.toContain('NATIVE');
  expect(groups.length).toBeGreaterThan(8);
  expect(groups).toEqual(expect.arrayContaining(['OSCILLATOR', 'SYNTH VOICE', 'FILTER', 'EFFECT', 'DYNAMICS', 'OUTPUT']));
});
