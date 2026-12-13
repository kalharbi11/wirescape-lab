// SPDX-License-Identifier: GPL-3.0-only
// Web MIDI through the real WASM engine, with navigator.requestMIDIAccess mocked:
// no real MIDI device is enumerated or opened.
import { test, expect, type Page } from '@playwright/test';

type Mock = { requested: number; play(bytes: number[]): void; open(id: string): boolean; plug(id: string, name: string): void };

/** Installs a fake Web MIDI with one input, "Fake Keys". `mode` decides how the browser answers. */
async function mockMidi(page: Page, mode: 'grant' | 'deny' | 'absent') {
  await page.addInitScript(m => {
    type Handler = ((e: { data: Uint8Array }) => void) | null;
    type Port = { id: string; name: string; state: string; type: string; onmidimessage: Handler };
    const inputs = new Map<string, Port>();
    const port = (id: string, name: string): Port => ({ id, name, state: 'connected', type: 'input', onmidimessage: null });
    inputs.set('fake-keys-1', port('fake-keys-1', 'Fake Keys'));
    const access = { inputs, outputs: new Map(), sysexEnabled: false, onstatechange: null as null | ((e: unknown) => void) };
    const mock = {
      requested: 0,
      play(bytes: number[]) { inputs.get('fake-keys-1')?.onmidimessage?.({ data: new Uint8Array(bytes) }); },
      open(id: string) { return !!inputs.get(id)?.onmidimessage; },
      plug(id: string, name: string) { inputs.set(id, port(id, name)); access.onstatechange?.({ port: inputs.get(id) }); },
    };
    (window as unknown as { __midiMock: typeof mock }).__midiMock = mock;
    if (m === 'absent') {
      delete (Navigator.prototype as unknown as { requestMIDIAccess?: unknown }).requestMIDIAccess;
      return;
    }
    Object.defineProperty(Navigator.prototype, 'requestMIDIAccess', {
      configurable: true, writable: true,
      value: () => { mock.requested++; return m === 'grant' ? Promise.resolve(access) : Promise.reject(new DOMException('denied', 'NotAllowedError')); },
    });
  }, mode);
}

const midi = (page: Page) => ({
  requested: () => page.evaluate(() => (window as unknown as { __midiMock: Mock }).__midiMock.requested),
  play: (bytes: number[]) => page.evaluate(b => (window as unknown as { __midiMock: Mock }).__midiMock.play(b), bytes),
  open: (id: string) => page.evaluate(i => (window as unknown as { __midiMock: Mock }).__midiMock.open(i), id),
  plug: (id: string, name: string) => page.evaluate(([i, n]) => (window as unknown as { __midiMock: Mock }).__midiMock.plug(i!, n!), [id, name]),
});
const peak = (page: Page) => page.evaluate(() => (window as unknown as { __wirescapeWeb: { peak: number } }).__wirescapeWeb.peak);

async function start(page: Page) {
  const errors: string[] = [];
  page.on('pageerror', e => errors.push(e.message));
  await page.goto('./');
  await page.getByTestId('web-start').click();
  await expect(page.locator('body')).toHaveAttribute('data-ready', 'true');
  return errors;
}

test('Connect MIDI asks only on the click, then a MIDI keyboard plays the patch', async ({ page }) => {
  await mockMidi(page, 'grant');
  const errors = await start(page);
  const m = midi(page);
  expect(await m.requested()).toBe(0); // never before a user gesture
  await page.getByTestId('open-settings').click();
  await expect(page.getByTestId('web-midi-note')).toBeVisible();
  await page.getByTestId('web-midi-connect').click();
  await expect(page.getByTestId('midi-device')).toBeVisible();
  expect(await m.requested()).toBe(1);
  await expect(page.getByTestId('midi-device').locator('option')).toHaveText(['Fake Keys']);
  await expect(page.getByTestId('midi-enabled')).toHaveAttribute('aria-pressed', 'true');
  expect(await m.open('fake-keys-1')).toBe(true);
  // The default starter's Keyboard module plays from every enabled MIDI input (silent until then).
  await expect.poll(() => peak(page)).toBeLessThan(0.0005);
  await m.play([0x90, 60, 110]);
  await expect.poll(() => peak(page), { timeout: 15_000 }).toBeGreaterThan(0.001);
  await m.play([0x80, 60, 0]);
  // Switching the input off closes it.
  await page.getByTestId('midi-enabled').click();
  await expect(page.getByTestId('midi-enabled')).toHaveAttribute('aria-pressed', 'false');
  await expect.poll(() => m.open('fake-keys-1')).toBe(false);
  // Hot-plug: a new input appears in the list, enabled.
  await m.plug('fake-pads-2', 'Fake Pads');
  await expect(page.getByText('MIDI: Fake Pads connected.')).toBeVisible();
  await expect.poll(() => m.open('fake-pads-2')).toBe(true);
  expect(errors).toEqual([]);
});

test('the MIDI In starter plays from Web MIDI and its card lists the input', async ({ page }) => {
  await mockMidi(page, 'grant');
  await start(page);
  await page.getByTestId('open-settings').click();
  await page.getByTestId('web-midi-connect').click();
  await expect(page.getByTestId('midi-device')).toBeVisible();
  await page.getByTestId('settings-modal-close').click();
  await page.getByTestId('starter-select').selectOption('midi-keys-and-knobs');
  await expect.poll(() => page.evaluate(() =>
    (window as unknown as { __wirescapeTest: { save(): { modules: { module: string }[] } } })
      .__wirescapeTest.save().modules.some(x => x.module === 'midi.in'))).toBe(true);
  await expect(page.getByTestId('midi-endpoint-1').locator('option')).toContainText(['All enabled devices', 'Fake Keys']);
  const m = midi(page);
  await expect.poll(() => peak(page)).toBeLessThan(0.0005);
  await m.play([0x90, 64, 120]);
  await expect.poll(() => peak(page), { timeout: 15_000 }).toBeGreaterThan(0.001);
  await m.play([0x80, 64, 0]);
});

test('a refused MIDI permission says so and keeps the button', async ({ page }) => {
  await mockMidi(page, 'deny');
  const errors = await start(page);
  await page.getByTestId('open-settings').click();
  await page.getByTestId('web-midi-connect').click();
  await expect(page.getByTestId('web-midi-note')).toContainText('blocked');
  await expect(page.getByTestId('web-midi-connect')).toBeEnabled();
  expect(errors).toEqual([]);
});

test('a browser without Web MIDI says so and still plays', async ({ page }) => {
  await mockMidi(page, 'absent');
  const errors = await start(page);
  await page.getByTestId('open-settings').click();
  await expect(page.getByTestId('web-midi-note')).toContainText('no Web MIDI');
  await expect(page.getByTestId('web-midi-connect')).toHaveCount(0);
  await page.getByTestId('settings-modal-close').click();
  await page.keyboard.down('a');
  await expect.poll(() => peak(page), { timeout: 15_000 }).toBeGreaterThan(0.001);
  await page.keyboard.up('a');
  expect(errors).toEqual([]);
});
