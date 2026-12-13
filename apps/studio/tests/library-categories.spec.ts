// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot } from './helpers';

/** The library list as [group, [module ids...]] in on-screen order. */
async function libraryGroups(page: import('@playwright/test').Page): Promise<[string, string[]][]> {
  return page.evaluate(() => {
    const out: [string, string[]][] = [];
    const list = document.querySelector('.library-group')?.parentElement;
    for (const node of Array.from(list?.children ?? [])) {
      const el = node as HTMLElement;
      if (el.classList.contains('library-group')) out.push([el.textContent ?? '', []]);
      else if (el.dataset.type && out.length) out[out.length - 1]![1].push(el.dataset.type);
    }
    return out;
  });
}

test('library lists every module once, under its own category, in category order', async ({ page }) => {
  await boot(page);
  const groups = await libraryGroups(page);
  const names = groups.map(([g]) => g);
  // Each category heading appears once, and the fixed order holds for the ones present.
  expect(new Set(names).size).toBe(names.length);
  const order = ['OSCILLATOR', 'SYNTH VOICE', 'FILTER', 'EFFECT', 'DYNAMICS', 'MIXING', 'ENVELOPE',
    'MODULATION', 'RANDOM', 'SEQUENCER', 'CLOCK', 'PITCH', 'MIDI & CONTROL', 'LOGIC & MATH', 'UTILITY', 'OUTPUT'];
  const known = names.filter(n => order.includes(n));
  expect(known).toEqual(order.filter(n => known.includes(n)));
  // Every module sits under the heading of its own category (the old list put Delay under SEQUENCER).
  const catalogue = await page.evaluate(async () => (await (await fetch('wirescape_modules.json')).json()).modules);
  const categoryOf = new Map<string, string>(catalogue.map((m: any) => [m.id, m.category.toUpperCase()]));
  for (const [group, ids] of groups) for (const id of ids) {
    if (categoryOf.has(id)) expect(`${id} → ${group}`).toBe(`${id} → ${categoryOf.get(id)}`);
  }
  const where = new Map(groups.flatMap(([g, ids]) => ids.map(id => [id, g] as const)));
  expect(where.get('fx.delay')).toBe('EFFECT');
  expect(where.get('fx.reverb')).toBe('EFFECT');
  expect(where.get('sound.blend')).toBe('EFFECT');
  expect(where.get('guttr')).toBe('SYNTH VOICE');
  expect(where.get('essentials.output')).toBe('OUTPUT');
});
