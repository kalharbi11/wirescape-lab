// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';
import { boot, settle, state } from './helpers';
import type { PatchV2 } from '../src/patch/types';

// Device-channel routing (patch `outputs`): PatchDoc route writes, the Output card's
// channel picker, undo, and the opened-channel marking.

const outputPatch = (outputs?: PatchV2['outputs']): PatchV2 => ({
  format: 'wirescape.native.patch', version: 2,
  modules: [
    { id: 1, module: 'essentials.noise', parameters: { level: 0.5 } },
    { id: 2, module: 'essentials.output' },
    { id: 3, module: 'essentials.output' },
  ],
  connections: [
    { kind: 'signal', from: { module: 1, port: 'audio' }, to: { module: 2, port: 'audio' } },
    { kind: 'signal', from: { module: 1, port: 'audio' }, to: { module: 3, port: 'audio' } },
  ],
  ...(outputs ? { outputs } : {}),
  ui: { positions: { '1': [30, 30], '2': [420, 30], '3': [420, 330] }, view: { x: 0, y: 0, zoom: 1 }, labels: {} },
});

test('RT1 Node: setRoute replaces one port in place, keeps other routes and their extra fields, [] removes', async () => {
  const { PatchDoc } = await import('../src/patch/PatchDoc');
  const doc = PatchDoc.from(outputPatch([
    { module: 2, port: 'audio', bus_channel: 0 }, { module: 2, port: 'audio', bus_channel: 1 },
    { module: 3, port: 'audio', bus_channel: 5, note: 'kept' },
  ]));
  doc.setRoute(2, 'audio', [3]);
  expect(doc.toJSON().outputs).toEqual([
    { module: 2, port: 'audio', bus_channel: 3 }, { module: 3, port: 'audio', bus_channel: 5, note: 'kept' }]);
  doc.setRoute(3, 'audio', [7, 6, 7]);
  expect(doc.busesFor(3, 'audio')).toEqual([6, 7]);
  doc.setRoute(3, 'audio', []);
  expect(doc.toJSON().outputs).toEqual([{ module: 2, port: 'audio', bus_channel: 3 }]);
  doc.setRoute(2, 'audio', [16, -1, 1.5]); // out of range: nothing valid left
  expect(doc.toJSON().outputs).toEqual([]);
  expect(doc.dirty).toBe(true);
});

test('RT2 Node: a patch without outputs shows the engine default and the first edit authors it', async () => {
  const { PatchDoc } = await import('../src/patch/PatchDoc');
  const doc = PatchDoc.from(outputPatch());
  expect(doc.toJSON().outputs).toBeUndefined(); // load and save stay byte-identical
  expect(doc.busesFor(2, 'audio')).toEqual([0, 1]); // lowest-numbered Output on 0 and 1 (protocol §5)
  expect(doc.busesFor(3, 'audio')).toEqual([]);
  doc.setRoute(3, 'audio', [2]);
  expect(doc.toJSON().outputs).toEqual([
    { module: 2, port: 'audio', bus_channel: 0 }, { module: 2, port: 'audio', bus_channel: 1 },
    { module: 3, port: 'audio', bus_channel: 2 }]);
});

test('RT3 Node: add/remove module routes, free bus and the remaining-route count', async () => {
  const { PatchDoc, routePortFor, defaultRoutes } = await import('../src/patch/PatchDoc');
  expect(routePortFor('essentials.output', 'audio')).toBe('audio');
  expect(routePortFor('essentials.multi_output', 'in16')).toBe('out16');
  expect(routePortFor('essentials.multi_output', 'in17')).toBeUndefined();
  expect(routePortFor('essentials.vca', 'audio')).toBeUndefined();
  expect(defaultRoutes('essentials.multi_output', 9)).toEqual([
    { module: 9, port: 'out1', bus_channel: 0 }, { module: 9, port: 'out2', bus_channel: 1 }]);
  const doc = PatchDoc.from({ ...outputPatch([{ module: 2, port: 'audio', bus_channel: 0 }]) });
  const id = doc.addModule('essentials.multi_output', {}, 0, 0);
  expect(doc.busesFor(id, 'out1')).toEqual([0]);
  expect(doc.busesFor(id, 'out2')).toEqual([1]);
  expect(doc.freeBus()).toBe(2);
  expect(doc.routeCountAfter(id, [{ port: 'out1', buses: [] }, { port: 'out2', buses: [] }])).toBe(1);
  expect(doc.routeCountAfter(2, [{ port: 'audio', buses: [] }])).toBe(2);
  doc.removeModule(id);
  expect(doc.toJSON().outputs).toEqual([{ module: 2, port: 'audio', bus_channel: 0 }]);
  doc.setPortsShown(2, 'input', 3);
  expect(doc.toJSON().ui?.portsShown).toEqual({ '2': { input: 3 } });
});

const load = async (page: Page, patch: PatchV2) => {
  await page.evaluate(p => window.__wirescapeTest.load(p, 'Routing test'), patch);
  await settle(page);
};
const setOpened = (page: Page, channels: number | undefined) => page.evaluate(n => {
  const engine = window.__wirescapeTest.engineObject() as any;
  if (n === undefined) delete engine.status.audio.outputChannels; else engine.status.audio.outputChannels = n;
  engine.pushStatus();
}, channels);
const routesOf = async (page: Page, module: number) =>
  ((await state(page)).outputs ?? []).filter((r: any) => r.module === module).map((r: any) => `${r.port}:${r.bus_channel}`);

test('RT4: the Output picker shows 1+2, writes one channel, and undo puts 1+2 back', async ({ page }) => {
  await boot(page);
  await load(page, outputPatch([
    { module: 2, port: 'audio', bus_channel: 0 }, { module: 2, port: 'audio', bus_channel: 1 },
    { module: 3, port: 'audio', bus_channel: 2 }]));
  const pick = page.getByTestId('route-2-audio');
  await expect(pick).toHaveValue('0,1');
  await expect(page.getByTestId('route-3-audio')).toHaveValue('2');
  await expect(pick.locator('option')).toHaveText(['Off', '1+2', ...Array.from({ length: 16 }, (_, i) => String(i + 1))]);
  await pick.selectOption({ value: '4' });
  await expect.poll(() => routesOf(page, 2)).toEqual(['audio:4']);
  await expect(pick).toHaveValue('4');
  await page.evaluate(() => { window.__wirescapeTest.flushHistory(); window.__wirescapeTest.undo(); });
  await expect.poll(() => routesOf(page, 2)).toEqual(['audio:0', 'audio:1']);
  await expect(page.getByTestId('route-2-audio')).toHaveValue('0,1');
  await page.evaluate(() => window.__wirescapeTest.redo());
  await expect.poll(() => routesOf(page, 2)).toEqual(['audio:4']);
});

test('RT5: a patch without outputs loads unchanged; the last route cannot be switched off', async ({ page }) => {
  await boot(page);
  await load(page, outputPatch());
  expect((await state(page)).outputs).toBeUndefined();
  await expect(page.getByTestId('route-2-audio')).toHaveValue('0,1');
  await expect(page.getByTestId('route-3-audio')).toHaveValue('');
  await page.getByTestId('route-2-audio').selectOption({ value: '' });
  await expect(page.locator('.toast').filter({ hasText: 'At least one output channel' })).toBeVisible();
  await expect(page.getByTestId('route-2-audio')).toHaveValue('0,1');
  expect((await state(page)).outputs).toBeUndefined();
  // Routing the second Output authors the default first, then the new route.
  await page.getByTestId('route-3-audio').selectOption({ value: '2' });
  await expect.poll(() => routesOf(page, 3)).toEqual(['audio:2']);
  expect(await routesOf(page, 2)).toEqual(['audio:0', 'audio:1']);
});

test('RT6: the opened channel count shows on the card and marks routes past it', async ({ page }) => {
  await boot(page);
  await load(page, outputPatch([{ module: 2, port: 'audio', bus_channel: 0 }, { module: 3, port: 'audio', bus_channel: 4 }]));
  await setOpened(page, 4);
  await expect(page.getByTestId('route-note-3')).toHaveText(/4 open/i);
  await expect(page.getByTestId('route-3-audio')).toHaveClass(/beyond/);
  await expect(page.getByTestId('route-2-audio')).not.toHaveClass(/beyond/);
  await expect(page.getByTestId('route-3-audio').locator('option:checked')).toHaveText('5 !');
  await setOpened(page, 6);
  await expect(page.getByTestId('route-3-audio')).not.toHaveClass(/beyond/);
  await setOpened(page, undefined);
  await expect(page.getByTestId('route-note-3')).toHaveText(/not open/i);
});

// ---- Multi Out (essentials.multi_output) ----------------------------------

const visibleInputs = (page: Page, id: number) =>
  page.locator(`[data-testid^="port-${id}-input-in"]`).evaluateAll(ns => ns.map(n => (n as HTMLElement).dataset.port));

test('RT7: a new Multi Out shows Ch 1 and Ch 2 on channels 1 and 2; + routes the next input to the lowest free channel', async ({ page }) => {
  await boot(page);
  const id = await page.evaluate(() => window.__wirescapeTest.addModule('essentials.multi_output'));
  await settle(page);
  await expect.poll(() => routesOf(page, id)).toEqual(['out1:0', 'out2:1']);
  expect(await visibleInputs(page, id)).toEqual(['in1', 'in2']);
  await expect(page.getByTestId(`route-${id}-in1`)).toHaveValue('0');
  await expect(page.getByTestId(`route-${id}-in2`)).toHaveValue('1');
  await expect(page.getByTestId(`route-${id}-in1`).locator('option')).toHaveCount(17); // Off, 1..16; no 1+2
  // Channel 3 is taken by hand first, so + skips it.
  await page.getByTestId(`route-${id}-in2`).selectOption({ value: '2' });
  await expect.poll(() => routesOf(page, id)).toEqual(['out1:0', 'out2:2']);
  await page.getByTestId(`ports-more-${id}-input`).dispatchEvent('pointerdown');
  await expect.poll(() => routesOf(page, id)).toEqual(['out1:0', 'out2:2', 'out3:1']);
  await page.getByTestId(`ports-more-${id}-input`).dispatchEvent('pointerdown');
  await expect.poll(() => routesOf(page, id)).toEqual(['out1:0', 'out2:2', 'out3:1', 'out4:3']);
  await expect.poll(() => visibleInputs(page, id)).toEqual(['in1', 'in2', 'in3', 'in4']);
  await expect(page.getByTestId(`route-${id}-in4`)).toHaveValue('3');
  // − hides the last (unconnected) input and drops its route; undo brings both back.
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
  await page.getByTestId(`ports-less-${id}-input`).dispatchEvent('pointerdown');
  await expect.poll(() => routesOf(page, id)).toEqual(['out1:0', 'out2:2', 'out3:1']);
  await expect.poll(() => visibleInputs(page, id)).toEqual(['in1', 'in2', 'in3']);
  await page.evaluate(() => { window.__wirescapeTest.flushHistory(); window.__wirescapeTest.undo(); });
  await expect.poll(() => routesOf(page, id)).toEqual(['out1:0', 'out2:2', 'out3:1', 'out4:3']);
  await expect.poll(() => visibleInputs(page, id)).toEqual(['in1', 'in2', 'in3', 'in4']);
});

test('RT8: Multi Out keeps a connected input and its route on −, saves and reloads its routes, and delete drops them', async ({ page }) => {
  await boot(page);
  await load(page, {
    format: 'wirescape.native.patch', version: 2,
    modules: [
      { id: 1, module: 'essentials.noise', parameters: { level: 0.5 } },
      { id: 2, module: 'essentials.multi_output', parameters: {} },
      { id: 3, module: 'essentials.output' },
    ],
    connections: [{ kind: 'signal', from: { module: 1, port: 'audio' }, to: { module: 2, port: 'in5' } }],
    outputs: [{ module: 3, port: 'audio', bus_channel: 0 }, { module: 2, port: 'out1', bus_channel: 1 },
      { module: 2, port: 'out5', bus_channel: 9 }],
    ui: { positions: { '1': [30, 30], '2': [420, 30], '3': [420, 420] }, view: { x: 0, y: 0, zoom: 1 }, labels: {} },
  });
  expect(await visibleInputs(page, 2)).toEqual(['in1', 'in2', 'in5']);
  await expect(page.getByTestId('route-2-in5')).toHaveValue('9');
  await expect(page.getByTestId('route-2-in2')).toHaveValue('');
  await page.getByTestId('ports-less-2-input').dispatchEvent('pointerdown'); // hides in2 (no route), keeps in5
  await expect.poll(() => visibleInputs(page, 2)).toEqual(['in1', 'in5']);
  expect(await routesOf(page, 2)).toEqual(['out1:1', 'out5:9']);
  const saved = await state(page);
  await load(page, saved);
  expect(await visibleInputs(page, 2)).toEqual(['in1', 'in5']);
  await expect(page.getByTestId('route-2-in5')).toHaveValue('9');
  await page.evaluate(() => { window.__wirescapeTest.select({ kind: 'modules', ids: [2] }); window.__wirescapeTest.deleteSelection(); });
  await expect.poll(async () => (await state(page)).outputs).toEqual([{ module: 3, port: 'audio', bus_channel: 0 }]);
});

// ---- Output channel count (capability outputChannels) ---------------------

/** Gives the fake's devices output counts: Built-in Audio 2, Scarlett 8; the Scarlett is selected. */
const eightOutDevice = (page: Page) => page.evaluate(() => {
  const e = window.__wirescapeTest.engineObject() as any;
  e.audioDevices[0].outputChannels = 2;
  e.audioDevices[1].outputChannels = 8;
  e.selectAudioDevice('usb:1');
});

test('RT9: Settings offers 2..device outputs, sends the change, shows the opened count, re-clamps on device change', async ({ page }) => {
  await boot(page);
  await eightOutDevice(page);
  await page.getByTestId('open-settings').click();
  const channels = page.getByTestId('audio-channels');
  await expect(channels).toBeVisible();
  await expect(channels.locator('option')).toHaveCount(7); // 2..8
  await expect(channels.locator('option').first()).toHaveText('2 channels');
  await expect(channels.locator('option').last()).toHaveText('8 channels');
  await channels.selectOption('6');
  expect(await page.evaluate(() => (window.__wirescapeTest.engineObject() as any).outputChannelCalls)).toEqual([6]);
  await expect(page.getByTestId('audio-channels-open')).toHaveText('6 device channels open');
  // A stereo device narrows the choices; the engine clamps on its own, so nothing is sent.
  await page.getByTestId('audio-device').selectOption('hw:0');
  await expect(channels.locator('option')).toHaveCount(1);
  await expect(channels).toHaveValue('2');
  await expect(page.getByTestId('audio-channels-open')).toHaveText('2 device channels open');
  expect(await page.evaluate(() => (window.__wirescapeTest.engineObject() as any).outputChannelCalls)).toEqual([6]);
});

test('RT9b: no channel control without the outputChannels capability', async ({ page }) => {
  await boot(page);
  await page.evaluate(() => { (window.__wirescapeTest.engineObject() as any).setOutputChannels = undefined; });
  await page.getByTestId('open-settings').click();
  await expect(page.getByTestId('audio-buffer')).toBeVisible();
  await expect(page.getByTestId('audio-channels')).toHaveCount(0);
});

test('RT10: a route past the opened count offers "open N", which opens more channels and clears the mark', async ({ page }) => {
  await boot(page);
  await eightOutDevice(page);
  await load(page, outputPatch([{ module: 2, port: 'audio', bus_channel: 0 }, { module: 3, port: 'audio', bus_channel: 4 }]));
  await setOpened(page, 2);
  await expect(page.getByTestId('route-3-audio').locator('option:checked')).toHaveText('5 !');
  await expect(page.getByTestId('route-3-audio')).toHaveAttribute('title', /Open more channels/);
  await expect(page.getByTestId('route-open-2')).toHaveCount(0); // its 1 is open
  await expect(page.getByTestId('route-open-3')).toHaveText(/open 5/i);
  await page.getByTestId('route-open-3').dispatchEvent('pointerdown');
  expect(await page.evaluate(() => (window.__wirescapeTest.engineObject() as any).outputChannelCalls)).toEqual([5]);
  await expect(page.getByTestId('route-note-3')).toHaveText(/5 open/i);
  await expect(page.getByTestId('route-3-audio')).not.toHaveClass(/beyond/);
  await expect(page.getByTestId('route-open-3')).toHaveCount(0);
});
