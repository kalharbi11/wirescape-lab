// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot, settle } from './helpers';

test('modules added from the Library land in free space, not on top of each other', async ({ page }) => {
  await boot(page);
  const types = ['essentials.vco', 'essentials.noise', 'essentials.vco'];
  for (const t of types) {
    await page.getByTestId(`library-item-${t}`).click();
    await settle(page);
  }
  const ids: number[] = await page.evaluate(() => window.__wirescapeTest.state().modules.map((m: any) => m.id));
  expect(ids).toHaveLength(3);
  const boxes = [];
  for (const id of ids) {
    const card = page.getByTestId(`module-${id}`);
    await expect(card).toBeVisible();
    boxes.push((await card.boundingBox())!);
  }
  for (let i = 0; i < boxes.length; i++) for (let j = i + 1; j < boxes.length; j++) {
    const a = boxes[i]!, b = boxes[j]!;
    const apart = a.x + a.width <= b.x || b.x + b.width <= a.x || a.y + a.height <= b.y || b.y + b.height <= a.y;
    expect(apart, `cards ${ids[i]} and ${ids[j]} overlap`).toBe(true);
  }
});
