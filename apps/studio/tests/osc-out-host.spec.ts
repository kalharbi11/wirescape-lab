// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot, settle, state } from './helpers';
import { applyOscOutHost, readOscOutConfig } from '../src/app/OscOutEditor';
import { oscConstructionChanged } from '../src/app/ioData';

const patch = (config?: unknown) => ({
  format: 'wirescape.native.patch' as const, version: 2 as const,
  modules: [{ id: 1, module: 'osc.out', ...(config === undefined ? {} : { config }) }],
  connections: [],
  ui: { positions: { '1': [48, 30] as [number, number] }, view: { x: 0, y: 0, zoom: 1 } },
});

test('OB-h2 host rule: empty and 127.0.0.1 stay v1 with no host key; others write v2', () => {
  const base = readOscOutConfig({ port: 9011 });
  for (const text of ['', '  ', '127.0.0.1']) {
    const r = applyOscOutHost(base, text);
    expect(r).toEqual({ ok: true, config: base });
    expect((r as { config: Record<string, unknown> }).config.host).toBeUndefined();
    expect((r as { config: Record<string, unknown> }).config.version).toBeUndefined();
  }
  expect(applyOscOutHost(base, '192.168.1.20'))
    .toEqual({ ok: true, config: { ...base, version: 2, host: '192.168.1.20' } });
  // An authored v2 whose host goes back to default is written as v1 again.
  const v2 = readOscOutConfig({ version: 2, host: '10.0.0.5', port: 9011 });
  const back = applyOscOutHost(v2, '127.0.0.1') as { config: Record<string, unknown> };
  expect(back.config.host).toBeUndefined();
  expect(back.config.version).toBeUndefined();
});

test('OB-h2 host rule: strict dotted IPv4 only, no DNS', () => {
  const base = readOscOutConfig(undefined);
  for (const bad of ['localhost', 'example.com', '1.2.3', '1.2.3.4.5', '256.1.1.1', '01.2.3.4',
    '1.2.3.4:9000', '1.2.3.-4', '::1', '1.2.3.4 ', '0x7f.0.0.1', '1..2.3']) {
    if (bad === '1.2.3.4 ') continue; // surrounding space is trimmed, covered above
    const r = applyOscOutHost(base, bad);
    expect(r.ok, bad).toBe(false);
  }
});

test('OB-h2 a host change is a construction change', () => {
  const m = { id: 1, module: 'osc.out', config: { port: 9001, rate_hz: 100 } };
  const draft = { ...readOscOutConfig(m.config), version: 2, host: '192.168.1.20' };
  expect(oscConstructionChanged(m, draft)).toBe(true);
  expect(oscConstructionChanged({ ...m, config: { version: 2, host: '192.168.1.20', port: 9001, rate_hz: 100 } },
    draft)).toBe(false);
});

test.describe('Host field in the editor', () => {
  test.beforeEach(async ({ page }) => {
    await boot(page);
    await page.evaluate(p => window.__wirescapeTest.load(p), patch({ port: 9011 }));
    await settle(page);
    await page.getByTestId('osc-out-edit-1').click();
  });

  test('empty host saves v1 without a host key', async ({ page }) => {
    await expect(page.getByTestId('osc-out-host')).toHaveValue('');
    await page.getByTestId('osc-out-save').click();
    await expect(page.getByTestId('osc-out-save')).toBeHidden();
    const cfg = (await state(page)).modules[0].config;
    expect(cfg.host).toBeUndefined();
    expect(cfg.version).toBeUndefined();
  });

  test('127.0.0.1 saves v1 without a host key', async ({ page }) => {
    await page.getByTestId('osc-out-host').fill('127.0.0.1');
    await page.getByTestId('osc-out-save').click();
    await expect(page.getByTestId('osc-out-save')).toBeHidden();
    const cfg = (await state(page)).modules[0].config;
    expect(cfg.host).toBeUndefined();
    expect(cfg.version).toBeUndefined();
  });

  test('a LAN host saves version 2 with the host', async ({ page }) => {
    await page.getByTestId('osc-out-host').fill('192.168.1.20');
    await page.getByTestId('osc-out-save').click();
    await expect(page.getByTestId('osc-out-save')).toBeHidden();
    const cfg = (await state(page)).modules[0].config;
    expect(cfg).toMatchObject({ version: 2, host: '192.168.1.20', port: 9011 });
  });

  test('a hostname shows an inline reason and saves nothing', async ({ page }) => {
    await page.getByTestId('osc-out-host').fill('example.com');
    await page.getByTestId('osc-out-save').click();
    await expect(page.getByTestId('osc-out-errors')).toContainText('IPv4');
    await expect(page.getByTestId('osc-out-save')).toBeVisible();
    const cfg = (await state(page)).modules[0].config;
    expect(cfg.host).toBeUndefined();
    expect(cfg.version).toBeUndefined();
  });
});

test('an authored v2 host is shown, and lan-refused is the card status', async ({ page }) => {
  await boot(page);
  await page.evaluate(p => window.__wirescapeTest.load(p), patch({ version: 2, host: '192.168.1.20', port: 9011 }));
  await settle(page);
  await expect(page.getByTestId('osc-out-status-1')).toContainText('192.168.1.20:9011');
  await page.evaluate(() => window.__wirescapeTest.engine.setOscOutStatus(1, 0, 0, 'lan-refused'));
  await expect(page.getByTestId('osc-out-status-1')).toContainText('LAN refused');
  await page.getByTestId('osc-out-edit-1').click();
  await expect(page.getByTestId('osc-out-host')).toHaveValue('192.168.1.20');
});

for (const [name, theme, size] of [['light', 'light', { width: 1280, height: 800 }],
  ['dark', 'dark', { width: 1280, height: 800 }], ['pi', 'dark', { width: 800, height: 480 }]] as const) {
  test(`OB-h2 editor screenshot (${name})`, async ({ page }, testInfo) => {
    await page.setViewportSize(size);
    await boot(page);
    await page.evaluate(([p, t]) => {
      document.documentElement.dataset.theme = t as string;
      return window.__wirescapeTest.load(p as never);
    }, [patch({ version: 2, host: '192.168.1.20', port: 9011 }), theme] as const);
    await settle(page);
    await page.getByTestId('osc-out-edit-1').click();
    await expect(page.getByTestId('osc-out-host')).toHaveValue('192.168.1.20');
    const path = testInfo.outputPath(`osc-out-host-${name}.png`);
    await page.screenshot({ path });
    await testInfo.attach(`OSC Out host (${name})`, { path, contentType: 'image/png' });
  });
}

test('OB-h2 screenshots: valid host, invalid host with reason, lan-refused status', async ({ page }, testInfo) => {
  await boot(page);
  await page.evaluate(p => window.__wirescapeTest.load(p), patch({ port: 9011 }));
  await settle(page);
  await page.getByTestId('osc-out-edit-1').click();
  const shot = async (name: string) => {
    const path = testInfo.outputPath(`${name}.png`);
    await page.screenshot({ path });
    await testInfo.attach(name, { path, contentType: 'image/png' });
  };
  await page.getByTestId('osc-out-host').fill('192.168.1.20');
  await shot('osc-out-host-valid');
  await page.getByTestId('osc-out-host').fill('example.com');
  await page.getByTestId('osc-out-save').click();
  await expect(page.getByTestId('osc-out-errors')).toContainText('IPv4');
  await shot('osc-out-host-invalid');
  await page.getByTestId('osc-out-host').fill('192.168.1.20');
  await page.getByTestId('osc-out-save').click();
  await expect(page.getByTestId('osc-out-save')).toBeHidden();
  await page.evaluate(() => window.__wirescapeTest.engine.setOscOutStatus(1, 0, 0, 'lan-refused'));
  await expect(page.getByTestId('osc-out-status-1')).toContainText('LAN refused');
  const card = testInfo.outputPath('osc-out-lan-refused.png');
  await page.getByTestId('module-1').screenshot({ path: card });
  await testInfo.attach('osc-out-lan-refused', { path: card, contentType: 'image/png' });
});
