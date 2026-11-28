// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot } from '../helpers';
import { mockBridge } from './bridge';

const sentStream = (page: import('@playwright/test').Page) => page.evaluate(() =>
  (window as any).__mockBridge.sent.filter((x: any) => x.type === 'controllerStream')
    .map((x: any) => ({ kinds: x.kinds, oscUnmatched: x.oscUnmatched })));

test.describe('controller-stream client (MM3a, 0025 §3.1)', () => {
  test('capability is parsed only when advertised; push is delivered', async ({ page }) => {
    await mockBridge(page);
    await boot(page);
    expect(await page.evaluate(() => typeof window.__wirescapeTest.engine.controllerStream)).toBe('undefined');

    const p2 = await page.context().newPage();
    await mockBridge(p2, { controllerStream: true });
    await boot(p2);
    await expect.poll(() => p2.evaluate(() => typeof window.__wirescapeTest.engine.controllerStream))
      .toBe('function');
    await p2.evaluate(() => {
      (window as any).__ctl = [];
      window.__wirescapeTest.engine.onController((e: any) => (window as any).__ctl.push(...e));
      window.__wirescapeTest.engine.controllerStream({ kinds: ['osc', 'cc', 'cc'] });
    });
    await expect.poll(() => sentStream(p2)).toEqual([{ kinds: ['cc', 'osc'], oscUnmatched: false }]);
    await p2.evaluate(() => (window as any).__mockBridge.controller([
      { kind: 'cc', t: 1, deviceId: 'd', channel: 1, controller: 7, value: 9 },
      { kind: 'osc', t: 2, port: 9000, address: '/a', args: [0.5], matched: true },
      { kind: 'noteOn', t: 3, deviceId: 'd', channel: 1, note: 60, velocity: 90 },
    ]));
    await expect.poll(() => p2.evaluate(() => (window as any).__ctl.map((e: any) => e.kind)))
      .toEqual(['cc', 'osc']);
  });

  test('re-subscribes after every hello', async ({ page }) => {
    await mockBridge(page, { controllerStream: true });
    await boot(page);
    await page.waitForFunction(() => typeof window.__wirescapeTest.engine.controllerStream === 'function');
    await page.evaluate(() => window.__wirescapeTest.engine.controllerStream({ kinds: ['cc', 'osc'] }));
    await expect.poll(() => sentStream(page)).toHaveLength(1);
    await page.evaluate(() => (window as any).__mockBridge.exit());
    await expect.poll(() => sentStream(page)).toHaveLength(2);
    await page.evaluate(() => (window as any).__mockBridge.exit());
    await expect.poll(() => sentStream(page)).toHaveLength(3);
    expect((await sentStream(page)).every((s: any) => s.kinds.join() === 'cc,osc')).toBe(true);
    // Never subscribed -> nothing re-sent; stopped -> nothing re-sent.
    await page.evaluate(() => window.__wirescapeTest.engine.controllerStream({ kinds: [] }));
    await expect.poll(async () => (await sentStream(page)).length).toBe(4);
    await page.evaluate(() => (window as any).__mockBridge.exit());
    await page.waitForFunction(() => (window as any).__mockBridge.getSession() === 's4');
    await page.waitForTimeout(500);
    expect(await sentStream(page)).toHaveLength(4);
  });

  test('oscUnmatched is true only while armed, and kinds [] stops the stream', async ({ page }) => {
    await mockBridge(page, { controllerStream: true });
    await boot(page);
    await page.waitForFunction(() => typeof window.__wirescapeTest.engine.controllerStream === 'function');
    await page.evaluate(() => {
      (window as any).__ctl = [];
      window.__wirescapeTest.engine.onController((e: any) => (window as any).__ctl.push(...e));
      window.__wirescapeTest.engine.controllerStream({ kinds: ['osc'] });
    });
    const unmatched = { kind: 'osc', t: 5, port: 9100, address: '/x', args: [], matched: false };
    await expect.poll(() => sentStream(page)).toHaveLength(1);
    await page.evaluate(u => (window as any).__mockBridge.controller([u]), unmatched);
    await page.waitForTimeout(100);
    expect(await page.evaluate(() => (window as any).__ctl.length)).toBe(0);
    await page.evaluate(() => window.__wirescapeTest.engine.controllerStream({ kinds: ['osc'], oscUnmatched: true }));
    await expect.poll(() => sentStream(page)).toHaveLength(2);
    await page.evaluate(u => (window as any).__mockBridge.controller([u]), unmatched);
    await expect.poll(() => page.evaluate(() => (window as any).__ctl.length)).toBe(1);
    // Esc: disarm and stop.
    await page.evaluate(() => window.__wirescapeTest.engine.controllerStream({ kinds: [] }));
    await expect.poll(() => sentStream(page)).toHaveLength(3);
    expect((await sentStream(page))[2]).toEqual({ kinds: [], oscUnmatched: false });
    await page.evaluate(u => (window as any).__mockBridge.controller([u]), unmatched);
    await page.waitForTimeout(100);
    expect(await page.evaluate(() => (window as any).__ctl.length)).toBe(1);
  });

  test('pushes from a stale session are ignored', async ({ page }) => {
    await mockBridge(page, { controllerStream: true });
    await boot(page);
    await page.waitForFunction(() => typeof window.__wirescapeTest.engine.controllerStream === 'function');
    await page.evaluate(() => {
      (window as any).__ctl = [];
      window.__wirescapeTest.engine.onController((e: any) => (window as any).__ctl.push(...e));
    });
    await page.evaluate(() => (window as any).__mockBridge.rawControllerPush('s0',
      [{ kind: 'cc', t: 1, deviceId: 'd', channel: 1, controller: 1, value: 1 }]));
    await page.waitForTimeout(100);
    expect(await page.evaluate(() => (window as any).__ctl.length)).toBe(0);
  });
});

test.describe('FakeEngine controller stream', () => {
  test('simulates the stream with the same gating', async ({ page }) => {
    await boot(page);
    const r = await page.evaluate(() => {
      const e: any = window.__wirescapeTest.engine;
      const got: string[] = [];
      e.onController((ev: any[]) => got.push(...ev.map(x => x.kind + (x.matched === false ? '!' : ''))));
      e.emitController([{ kind: 'cc', t: 1, deviceId: 'd', channel: 1, controller: 1, value: 1 }]);
      const off = got.length;
      e.controllerStream({ kinds: ['cc', 'osc'] });
      e.emitController([
        { kind: 'cc', t: 1, deviceId: 'd', channel: 1, controller: 1, value: 1 },
        { kind: 'pc', t: 2, deviceId: 'd', channel: 1, program: 3 },
        { kind: 'osc', t: 3, port: 1, address: '/u', args: [], matched: false }]);
      const armedOff = got.slice();
      e.controllerStream({ kinds: ['cc', 'osc'], oscUnmatched: true });
      e.emitController([{ kind: 'osc', t: 3, port: 1, address: '/u', args: [], matched: false }]);
      const withUnmatched = got.slice();
      e.controllerStream({ kinds: [] });
      e.emitController([{ kind: 'cc', t: 1, deviceId: 'd', channel: 1, controller: 1, value: 1 }]);
      return { off, armedOff, withUnmatched, final: got.length };
    });
    expect(r.off).toBe(0);
    expect(r.armedOff).toEqual(['cc']);
    expect(r.withUnmatched).toEqual(['cc', 'osc!']);
    expect(r.final).toBe(2);
  });
});
