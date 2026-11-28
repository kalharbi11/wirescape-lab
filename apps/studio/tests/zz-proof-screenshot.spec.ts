// SPDX-License-Identifier: GPL-3.0-only
// TEMPORARY proof for #819; reverted before the Result.
import { test } from '@playwright/test';
import { boot } from './helpers';

test('transport proof screenshot', async ({ page }, testInfo) => {
  await boot(page);
  await page.screenshot({ path: testInfo.outputPath('transport-proof.png') });
});
