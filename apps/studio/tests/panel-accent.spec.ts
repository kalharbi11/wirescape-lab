// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, settle } from './helpers';

// LR-4 (#931): optional panel accent token. Fixture is served by route over an
// existing module (essentials.lfo); no module ID lives in Studio code.
const patch = {
  format: 'wirescape.native.patch', version: 2,
  modules: [{ id: 1, module: 'essentials.lfo' }], connections: [],
  ui: { positions: { 1: [100, 100] }, view: { x: 0, y: 0, zoom: 1 } },
};

async function open(page: Page, override: Record<string, unknown> | null) {
  if (override) await page.route('**/panels/essentials.lfo.json', r => r.fulfill({ json: override }));
  await boot(page);
  await page.evaluate(p => window.__wirescapeTest.load(p), patch);
  await settle(page);
}

const accented = (page: Page) => page.getByTestId('module-1').evaluate(card =>
  [...card.querySelectorAll('[data-accent]')].map(e => `${e.tagName}.${e.className}`).sort());

test('accent sets the token on header strip, code badge and hero knob only', async ({ page }) => {
  await open(page, { roles: { rate: 'hero' }, accent: 'teal' });
  const card = page.getByTestId('module-1');
  await expect(card.locator('.module-header')).toHaveAttribute('data-accent', 'teal');
  await expect(card.locator('.module-code')).toHaveAttribute('data-accent', 'teal');
  await expect(card.getByTestId('knob-1-rate')).toHaveAttribute('data-accent', 'teal');
  const marked = await accented(page);
  expect(marked).toHaveLength(3);
  expect(await card.evaluate(c => c.hasAttribute('data-accent'))).toBe(false);
  // In each look the code badge's computed colour equals the resolved --accent-teal.
  const resolved: string[] = [];
  for (const theme of ['light', 'dark']) {
    await page.evaluate(t => { document.documentElement.dataset.theme = t; }, theme);
    const [code, token] = await card.locator('.module-code').evaluate(e => {
      const probe = document.createElement('span');
      probe.style.color = 'var(--accent-teal)';
      document.body.append(probe);
      const t = getComputedStyle(probe).color;
      probe.remove();
      return [getComputedStyle(e).color, t];
    });
    expect(token).toMatch(/^rgb/);
    expect(code, `${theme} look`).toBe(token);
    resolved.push(token);
  }
  expect(resolved[0]).not.toBe(resolved[1]);
});

test('no accent: the card carries no accent marks', async ({ page }) => {
  await open(page, { roles: { rate: 'hero' } });
  expect(await accented(page)).toEqual([]);
  const card = page.getByTestId('module-1');
  expect(await card.locator('.module-header').getAttribute('class')).toBe('module-header');
  expect(await card.locator('.module-code').getAttribute('class')).toBe('module-code');
  expect(await card.getByTestId('knob-1-rate').getAttribute('class')).toMatch(/^knob-unit tier-L$/);
});

test('an unknown accent token is ignored with a warning', async ({ page }) => {
  const warnings: string[] = [];
  const errors: string[] = [];
  page.on('console', m => { if (m.type() === 'warning') warnings.push(m.text()); });
  page.on('pageerror', e => errors.push(e.message));
  await open(page, { roles: { rate: 'hero' }, accent: 'chartreuse' });
  expect(await accented(page)).toEqual([]);
  expect(warnings.some(w => w.includes('unknown accent "chartreuse"'))).toBe(true);
  expect(errors).toEqual([]);
});

// Workshop: `standard` names the stock look, so a panel can keep an accent entry and match the
// stock cards. Header strip, code badge and hero knob compute the same as with no accent.
test('the standard accent draws the same as no accent, in each look', async ({ page }) => {
  const look = (p: Page) => p.getByTestId('module-1').evaluate(card => {
    const css = (sel: string) => getComputedStyle(card.querySelector(sel)!);
    const h = css('.module-header');
    return {
      header: [h.backgroundColor, h.borderBottomColor, h.borderTopLeftRadius].join(' | '),
      code: css('.module-code').color,
      knob: getComputedStyle(card.querySelector('[data-testid="knob-1-rate"] .val')!).stroke,
    };
  });
  const plain: Record<string, unknown> = {};
  await open(page, { roles: { rate: 'hero' } });
  for (const theme of ['light', 'dark']) {
    await page.evaluate(t => { document.documentElement.dataset.theme = t; }, theme);
    plain[theme] = await look(page);
  }
  await page.unrouteAll();
  await open(page, { roles: { rate: 'hero' }, accent: 'standard' });
  const card = page.getByTestId('module-1');
  await expect(card.locator('.module-header')).toHaveAttribute('data-accent', 'standard');
  for (const theme of ['light', 'dark']) {
    await page.evaluate(t => { document.documentElement.dataset.theme = t; }, theme);
    expect(await look(page), `${theme} look`).toEqual(plain[theme]);
  }
});
