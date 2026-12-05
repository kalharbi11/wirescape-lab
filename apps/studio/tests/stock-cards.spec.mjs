// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readdirSync, readFileSync, statSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { boot, settle } from './helpers.ts';

// UI-1 (#784): evidence that stock panels are pixel-identical. Renders every catalogue
// module card (FakeEngine, zoom 1, light and dark) and writes the PNGs to WS_CARD_OUT.
// Run on the PR base and the head in the same job, then
// `node tests-node/compare-cards.mjs <base-dir> <head-dir>` must report zero differences.
const OUT = process.env.WS_CARD_OUT;
// Deterministic software rasterisation, so only layout and style can change a card.
test.use({ launchOptions: {
  executablePath: process.env.WIRESCAPE_CHROMIUM ?? '/opt/pw-browsers/chromium',
  args: ['--no-sandbox', '--disable-gpu', '--disable-gpu-rasterization', '--num-raster-threads=1',
    '--force-color-profile=srgb', '--disable-lcd-text', '--disable-font-subpixel-positioning',
    '--font-render-hinting=none', '--disable-partial-raster', '--disable-skia-runtime-opts',
    ...(process.env.WS_CHROMIUM_ARGS ? process.env.WS_CHROMIUM_ARGS.split(' ') : [])],
} });
const catalogue = JSON.parse(readFileSync(new URL('../public/wirescape_modules.json', import.meta.url), 'utf8'));

// A192 (#1130): every card is captured from a freshly booted page in its own browser context, so
// page-global state (PatchCanvas's z-index counter) cannot depend on how many cards came before.
async function bootFrozen(page, theme) {
  await boot(page);
  // Freeze live telemetry drawing so a card shows only its static layout. Also stop the
  // FakeEngine's simulated OSC traffic: each received message starts a 400 ms WAAPI pulse on
  // the OSC card's dot (not stopped by the CSS below), which made osc.in differ base-vs-base.
  await page.evaluate(t => {
    document.documentElement.dataset.theme = t;
    window.__wirescapeTest.ticker.stop();
    window.__wirescapeTest.engine.debug.oscTraffic = false;
  }, theme);
  await page.addStyleTag({ content: '*,*::before,*::after{transition:none!important;animation:none!important}' });
  await settle(page, 10);
}

for (const theme of ['light', 'dark']) {
  test(`stock cards, ${theme}`, async ({ browser, baseURL, viewport, userAgent, deviceScaleFactor }) => {
    test.skip(!OUT, 'set WS_CARD_OUT to a directory to record cards');
    test.setTimeout(240_000);
    const dir = join(OUT, theme);
    mkdirSync(dir, { recursive: true });
    const only = process.env.WS_CARD_ONLY?.split(',');
    const rendered = catalogue.modules.filter(c => !only || only.includes(c.id));
    // Each card boots its own page: allow 10 s per card on top of the base budget.
    test.setTimeout(240_000 + 10_000 * rendered.length);
    // A136: the sorted IDs this run renders, so compare-cards.mjs can tell a newly promoted module from a stray file.
    writeFileSync(join(OUT, 'catalogue-ids.txt'), rendered.map(c => c.id).sort().join('\n') + '\n');
    // A158/A237: hash of each module's panel file bytes (or `none`) and the canonical JSON of its catalogue row,
    // so compare-cards.mjs can tell a declared change from drift (a panel edit or a catalogue-row edit).
    const canon = v => Array.isArray(v) ? `[${v.map(canon).join(',')}]`
      : v && typeof v === 'object' ? `{${Object.keys(v).sort().map(k => `${JSON.stringify(k)}:${canon(v[k])}`).join(',')}}`
        : JSON.stringify(v);
    const panelHash = id => {
      const f = new URL(`../public/panels/${id}.json`, import.meta.url);
      const h = createHash('sha256');
      h.update(existsSync(f) ? readFileSync(f) : 'none');
      h.update('\0');
      h.update(canon(catalogue.modules.find(c => c.id === id)));
      return h.digest('hex');
    };
    // A255/CARD-4: one hash over apps/studio/src/** of the tree this spec runs in (per file: relative path, NUL,
    // bytes, NUL; files sorted by path), so compare-cards.mjs can accept a ruled Studio renderer change (basis "studio").
    const srcDir = fileURLToPath(new URL('../src', import.meta.url));
    const studioHash = () => {
      const h = createHash('sha256');
      const files = readdirSync(srcDir, { recursive: true }).map(String)
        .filter(f => statSync(join(srcDir, f)).isFile()).sort();
      for (const f of files) {
        h.update(f); h.update('\0'); h.update(readFileSync(join(srcDir, f))); h.update('\0');
      }
      return h.digest('hex');
    };
    writeFileSync(join(OUT, 'panel-hashes.txt'),
      rendered.map(c => c.id).sort().map(id => `${id} ${panelHash(id)}`).join('\n') + '\n'
      + `@studio ${studioHash()}\n`);
    for (const m of rendered) {
      const context = await browser.newContext({ baseURL, viewport, userAgent, deviceScaleFactor });
      try {
      const page = await context.newPage();
      await bootFrozen(page, theme);
      await page.evaluate(id => window.__wirescapeTest.load({
        format: 'wirescape.native.patch', version: 2,
        modules: [{ id: 1, module: id }], connections: [],
        ui: { positions: { 1: [60, 60] }, view: { x: 0, y: 0, zoom: 1 } },
      }), m.id);
      await settle(page, 4);
      // Raster anti-aliasing at rounded corners can flicker by one level between captures:
      // keep capturing until two consecutive captures are byte-identical.
      // The OSC card shows a live FakeEngine counter that differs base-vs-base: pin it.
      await page.getByTestId('module-1').evaluate(card => {
        for (const e of card.querySelectorAll('*')) {
          if (!e.children.length && /^Received: \d+$/.test(e.textContent)) e.textContent = 'Received: 0';
        }
      });
      // Tall cards (notably Chaos Lite) can extend behind the fixed status bar.
      // Give the whole card room instead of capturing live engine telemetry over it.
      // Keep zoom, card dimensions and the strict byte comparison unchanged.
      let box = await page.getByTestId('module-1').boundingBox();
      const footer = await page.getByTestId('statusbar').boundingBox();
      const view = page.viewportSize();
      const neededHeight = Math.ceil(box.y + box.height + footer.height + 16);
      if (neededHeight > view.height) {
        await page.setViewportSize({ width: view.width, height: neededHeight });
        await settle(page, 4);
        box = await page.getByTestId('module-1').boundingBox();
      }
      const statusBox = await page.getByTestId('statusbar').boundingBox();
      expect(box.y + box.height + 4, 'entire card clears the live status bar').toBeLessThan(statusBox.y);
      const clip = { x: Math.floor(box.x) - 4, y: Math.floor(box.y) - 4,
        width: Math.ceil(box.width) + 8, height: Math.ceil(box.height) + 8 };
      const shot = () => page.screenshot({ clip, animations: 'disabled' });
      let png = await shot();
      for (let i = 0; i < 6; i++) {
        const again = await shot();
        if (again.equals(png)) break;
        png = again;
      }
      writeFileSync(join(dir, `${m.id}.png`), png);
      // Exact structural record: card DOM, every element's rect and computed style.
      const snap = await page.getByTestId('module-1').evaluate(card => {
        const o = card.getBoundingClientRect();
        const els = [card, ...card.querySelectorAll('*')];
        return els.map(e => {
          const r = e.getBoundingClientRect(), cs = getComputedStyle(e);
          const style = {};
          for (const k of [...cs].filter(k => !k.startsWith('--')).sort()) style[k] = cs.getPropertyValue(k);
          return { tag: e.tagName, cls: e.getAttribute('class'), id: e.getAttribute('data-testid'),
            text: e.children.length ? '' : e.textContent,
            rect: [r.x - o.x, r.y - o.y, r.width, r.height].map(n => Math.round(n * 100) / 100), style };
        });
      });
      writeFileSync(join(dir, `${m.id}.json`), JSON.stringify(snap));
      } finally {
        await context.close();
      }
    }
  });
}
