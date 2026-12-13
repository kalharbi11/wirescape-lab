// SPDX-License-Identifier: GPL-3.0-only
import { test, expect, type Page } from '@playwright/test';

// Structural edits are live in the browser engine: an unrelated edit keeps reverb tails, Groove position,
// held notes. A whole-patch restart (new engine + crossfade) would reset every one of these.

type Msg = Record<string, any>;

const boot = async (page: Page) => {
  await page.addInitScript(() => { (window as any).__replies = []; });
  await page.goto('./');
  await page.getByTestId('web-start').click();
  await expect(page.locator('body')).toHaveAttribute('data-ready', 'true');
  // Record every reply (applyGraph results carry result.path) and the hello.
  await page.evaluate(() => {
    const w = (window as any).__wirescapeWeb;
    w.onMessage((m: Msg) => {
      if (m.type === 'hello') (window as any).__hello = m;
      if (m.re !== undefined) (window as any).__replies.push(m);
    });
  });
};
const load = (page: Page, patch: unknown, name = 'Live') =>
  page.evaluate(([p, n]) => (window as any).__wirescapeTest.load(p, n), [patch, name] as const);
/** Sends one raw command and resolves with its reply. */
const cmd = (page: Page, command: Msg) => page.evaluate(c => new Promise<Msg>(resolve => {
  const w = (window as any).__wirescapeWeb;
  const id = 'le-' + Math.random().toString(36).slice(2);
  const off = w.onMessage((m: Msg) => { if (m.re === id) { off(); resolve(m); } });
  w.send({ v: 0, id, ...c });
}), command);
/** Min and max of the engine's output peak over `ms` of wall time, sampled every 15 ms. */
const sample = (page: Page, ms: number) => page.evaluate(span => new Promise<{ min: number; max: number }>(resolve => {
  const w = (window as any).__wirescapeWeb;
  let min = Infinity, max = 0;
  const t0 = performance.now();
  const iv = setInterval(() => {
    min = Math.min(min, w.peak); max = Math.max(max, w.peak);
    if (performance.now() - t0 >= span) { clearInterval(iv); resolve({ min, max }); }
  }, 15);
}), ms);
const peak = (page: Page) => page.evaluate(() => (window as any).__wirescapeWeb.peak as number);
const held = (page: Page) => page.evaluate(() => (window as any).__wirescapeTest.ticker.last?.heldNotes ?? []);
const errorToast = (page: Page) => page.locator('[data-testid="toast"].error.show');

const reverbPatch = {
  format: 'wirescape.native.patch', version: 2,
  modules: [
    { id: 1, module: 'essentials.vco', version: 2, parameters: { frequency: 220 } },
    { id: 2, module: 'essentials.vca', version: 2, parameters: { gain: 0.8 } },
    { id: 3, module: 'fx.reverb', parameters: { size: 1, decay: 10, mix: 1 } },
    { id: 4, module: 'essentials.output', version: 2 },
  ],
  connections: [
    { kind: 'signal', from: { module: 1, port: 'audio' }, to: { module: 2, port: 'audio' } },
    { kind: 'signal', from: { module: 2, port: 'audio' }, to: { module: 3, port: 'left' } },
    { kind: 'signal', from: { module: 3, port: 'left' }, to: { module: 4, port: 'audio' } },
  ],
  outputs: [{ module: 4, port: 'audio', bus_channel: 0 }, { module: 4, port: 'audio', bus_channel: 1 }],
  ui: { positions: { '1': [20, 50], '2': [420, 50], '3': [820, 50], '4': [1220, 50] } },
};

const groovePatch = {
  format: 'wirescape.native.patch', version: 2,
  modules: [
    { id: 1, module: 'sequencing.groove', version: 2,
      config: { version: 2, bpm: 60, tracks: [{ length: 32, armed: true,
        steps: Array.from({ length: 32 }, () => ({ kind: 'note', key: 60, velocity: 0.9, gate: 1 })) }] } },
    { id: 2, module: 'essentials.vco', version: 2, parameters: { frequency: 220 } },
    { id: 3, module: 'essentials.adsr', version: 2, parameters: { attack: 0.005, decay: 0.05, sustain: 0.8, release: 0.1 } },
    { id: 4, module: 'essentials.vca', version: 2, parameters: { gain: 0.6 } },
    { id: 5, module: 'essentials.output', version: 2 },
  ],
  connections: [
    { kind: 'signal', from: { module: 1, port: 't1_pitch' }, to: { module: 2, port: 'pitch' } },
    { kind: 'signal', from: { module: 1, port: 't1_gate' }, to: { module: 3, port: 'gate' } },
    { kind: 'signal', from: { module: 2, port: 'audio' }, to: { module: 4, port: 'audio' } },
    { kind: 'signal', from: { module: 3, port: 'envelope' }, to: { module: 4, port: 'gain_cv' } },
    { kind: 'signal', from: { module: 4, port: 'audio' }, to: { module: 5, port: 'audio' } },
  ],
  outputs: [{ module: 5, port: 'audio', bus_channel: 0 }, { module: 5, port: 'audio', bus_channel: 1 }],
  ui: { positions: { '1': [20, 50], '2': [1350, 50], '3': [1350, 460], '4': [1750, 50], '5': [2100, 50] } },
};

test('hello advertises applyGraph', async ({ page }) => {
  await boot(page);
  const caps = await page.evaluate(() => (window as any).__hello.capabilities as string[]);
  expect(caps).toContain('applyGraph');
});

test('a reverb tail survives addModule, connect and removeModule', async ({ page }) => {
  await boot(page);
  await load(page, reverbPatch);
  await expect.poll(() => peak(page), { timeout: 15_000 }).toBeGreaterThan(0.05);
  // Silence the source; only the reverb's 10 s tail is left.
  expect((await cmd(page, { type: 'setParam', moduleId: 2, paramId: 'gain', value: 0 })).ok).toBe(true);
  await page.waitForTimeout(300);
  const before = await sample(page, 300);
  expect(before.min).toBeGreaterThan(0.003);
  for (const command of [
    { type: 'addModule', moduleId: 9001, moduleType: 'essentials.lfo' },
    { type: 'connect', connection: { kind: 'signal', from: { module: 1, port: 'audio' }, to: { module: 3, port: 'right' } } },
    { type: 'removeModule', moduleId: 9001 },
  ]) {
    const reply = await cmd(page, command);
    expect(reply.ok, JSON.stringify(reply)).toBe(true);
    // A restart's fresh reverb is empty once the 10 ms crossfade ends; the live tail keeps its level.
    const after = await sample(page, 250);
    expect(after.min, command.type).toBeGreaterThan(0.001);
    expect(after.min, command.type).toBeGreaterThan(before.min * 0.2);
  }
});

test('the Groove playhead does not return to step 0 across add, connect and disconnect', async ({ page }) => {
  await boot(page);
  await load(page, groovePatch, 'Groove live');
  await expect(page.getByTestId('groove-1')).toBeVisible();
  await cmd(page, { type: 'setParam', moduleId: 1, paramId: 'run', value: 1 });
  const step = () => page.evaluate(() => (window as any).__wirescapeTest.ticker.last?.groove?.[1]?.[0]?.step as number);
  await expect.poll(step, { timeout: 20_000 }).toBeGreaterThanOrEqual(3);
  const gate = { kind: 'signal', from: { module: 1, port: 't1_gate' }, to: { module: 3, port: 'gate' } };
  let floor = await step();
  for (const command of [
    { type: 'addModule', moduleId: 9002, moduleType: 'essentials.lfo' },
    { type: 'disconnect', connection: gate },
    { type: 'connect', connection: gate },
  ]) {
    const reply = await cmd(page, command);
    expect(reply.ok, JSON.stringify(reply)).toBe(true);
    await page.waitForTimeout(250);
    const now = await step();
    expect(now, command.type).toBeGreaterThanOrEqual(floor);
    floor = now;
  }
  expect(floor).toBeGreaterThanOrEqual(3);
  expect(await page.evaluate(() => (window as any).__wirescapeTest.ticker.last.groove[1][0].playing)).toBe(true);
});

test('a held computer key keeps sounding across an unrelated edit and a re-cabling', async ({ page }) => {
  await boot(page);
  await page.keyboard.down('a');
  await expect.poll(() => held(page)).toEqual([48]);
  await expect.poll(() => peak(page), { timeout: 15_000 }).toBeGreaterThan(0.001);
  const cable = await page.evaluate(() => (window as any).__wirescapeTest.state().connections
    .find((c: Msg) => c.kind === 'modulation'));
  expect(cable).toBeTruthy();
  for (const command of [
    { type: 'addModule', moduleId: 9003, moduleType: 'essentials.lfo' },
    { type: 'disconnect', connection: cable },
    { type: 'connect', connection: cable },
  ]) {
    const reply = await cmd(page, command);
    expect(reply.ok, JSON.stringify(reply)).toBe(true);
    // The note is still held in the engine (a restart would clear it) and still audible.
    await expect.poll(() => held(page), { message: command.type }).toEqual([48]);
    expect((await sample(page, 200)).max, command.type).toBeGreaterThan(0.001);
  }
  await page.keyboard.up('a');
  await expect.poll(() => held(page)).toEqual([]);
});

test('an on-screen key keeps sounding across a connect', async ({ page }) => {
  await boot(page);
  await page.getByTestId('toggle-keyboard').click();
  await page.getByTestId('piano-key-4').hover();
  await page.mouse.down();
  await expect.poll(() => held(page)).toEqual([52]);
  await expect.poll(() => peak(page), { timeout: 15_000 }).toBeGreaterThan(0.001);
  const cable = await page.evaluate(() => (window as any).__wirescapeTest.state().connections
    .find((c: Msg) => c.kind === 'modulation'));
  await cmd(page, { type: 'disconnect', connection: cable });
  expect((await cmd(page, { type: 'connect', connection: cable })).ok).toBe(true);
  expect(await held(page)).toEqual([52]);
  expect((await sample(page, 200)).max).toBeGreaterThan(0.001);
  await page.mouse.up();
  await expect.poll(() => held(page)).toEqual([]);
});

test('undo and redo of an edit take the live path and keep the sound going', async ({ page }) => {
  await boot(page);
  await page.keyboard.down('a');
  await expect.poll(() => held(page)).toEqual([48]);
  await expect.poll(() => peak(page), { timeout: 15_000 }).toBeGreaterThan(0.001);
  const count = () => page.evaluate(() => (window as any).__wirescapeTest.state().modules.length as number);
  const n0 = await count();
  await page.evaluate(() => (window as any).__wirescapeTest.addModule('essentials.lfo'));
  await expect.poll(count).toBe(n0 + 1);
  await page.evaluate(() => (window as any).__wirescapeTest.flushHistory());
  // Undo before the engine confirms the add waits for that reply with the UI blocked, and Studio
  // releases held keys for that wait (App.beginDocumentOperation), on desktop too. Undo after it,
  // as a person would, so the held key tests the engine's live path rather than that race.
  const settled = () => page.evaluate(() => !(window as any).__wirescapeTest.engineObject().hasUnconfirmedEdits());
  await expect.poll(settled).toBe(true);
  const mark = await page.evaluate(() => (window as any).__replies.length as number);
  await page.evaluate(() => (window as any).__wirescapeTest.undo());
  await expect.poll(count, { timeout: 10_000 }).toBe(n0);
  await expect.poll(() => held(page)).toEqual([48]);
  await expect.poll(settled).toBe(true);
  await page.evaluate(() => (window as any).__wirescapeTest.redo());
  await expect.poll(count, { timeout: 10_000 }).toBe(n0 + 1);
  await expect.poll(() => held(page)).toEqual([48]);
  expect((await sample(page, 250)).max).toBeGreaterThan(0.001);
  const replies: Msg[] = await page.evaluate(m => (window as any).__replies.slice(m), mark);
  expect(replies.length).toBeGreaterThan(0);
  expect(replies.every(r => r.ok), JSON.stringify(replies.filter(r => !r.ok))).toBe(true);
  const paths = replies.map(r => r.result?.path).filter(Boolean);
  expect(paths.length, 'undo/redo should use applyGraph').toBeGreaterThan(0);
  expect(paths.every(p => p === 'live'), JSON.stringify(paths)).toBe(true);
  await page.keyboard.up('a');
});

test('applyGraph on a whole document replies path live and keeps held notes', async ({ page }) => {
  await boot(page);
  await page.keyboard.down('a');
  await expect.poll(() => held(page)).toEqual([48]);
  const doc = await page.evaluate(() => (window as any).__wirescapeTest.state());
  doc.modules.push({ id: 9004, module: 'essentials.lfo', version: 2 });
  const reply = await cmd(page, { type: 'applyGraph', patch: doc });
  expect(reply.ok, JSON.stringify(reply)).toBe(true);
  expect(reply.result.path).toBe('live');
  expect(reply.result.unapplied ?? []).toEqual([]);
  await page.waitForTimeout(150);
  expect(await held(page)).toEqual([48]);
  await page.keyboard.up('a');
});

test('Groove construction (speed change + Apply) completes without an error toast', async ({ page }) => {
  await boot(page);
  await load(page, groovePatch, 'Groove construct');
  await expect(page.getByTestId('groove-1')).toBeVisible();
  await page.evaluate(() => {
    const v = (window as any).__wirescapeTest.canvas.viewport;
    const c = document.querySelector('[data-testid="groove-1"]')!.getBoundingClientRect();
    const r = v.rect();
    v.setView(v.view.x - (c.left - r.left) + 35, v.view.y - (c.top - r.top) + 45, 1);
  });
  const mark = await page.evaluate(() => (window as any).__replies.length as number);
  await page.getByTestId('groove-div-2-1').click();
  await expect(page.getByTestId('groove-apply-1')).toBeEnabled();
  await page.getByTestId('groove-apply-1').click();
  await expect(page.getByTestId('toast')).toContainText(/Groove|Pattern/);
  await expect(errorToast(page)).toHaveCount(0);
  const replies: Msg[] = await page.evaluate(m => (window as any).__replies.slice(m), mark);
  expect(replies.filter(r => !r.ok), JSON.stringify(replies)).toEqual([]);
  expect(await page.evaluate(() => (window as any).__wirescapeTest.state().modules[0].config.tracks[0].div)).toBe(2);
});

test('a Macro mapping added and range-edited in the browser applies without an error toast', async ({ page }) => {
  await boot(page);
  await page.evaluate(() => (window as any).__wirescapeTest.load({
    ...(window as any).__wirescapeTest.state(),
    modules: [...(window as any).__wirescapeTest.state().modules, { id: 70, module: 'essentials.macro' }],
  }, 'Map'));
  await expect(page.getByTestId('module-70')).toBeVisible();
  const mark = await page.evaluate(() => (window as any).__replies.length as number);
  await page.evaluate(() => (window as any).__wirescapeTest.addMapping(
    { module: 70, port: 'out1' }, { module: 3, port: 'cutoff' }));
  await expect.poll(() => page.evaluate(() => (window as any).__wirescapeTest.mappings().length)).toBeGreaterThan(0);
  const m = await page.evaluate(() => (window as any).__wirescapeTest.mappings()[0]);
  await page.evaluate(c => (window as any).__wirescapeTest.editMappingRange(c, 'min', 0.2), m.connection);
  await page.waitForTimeout(500);
  await expect(errorToast(page)).toHaveCount(0);
  const replies: Msg[] = await page.evaluate(x => (window as any).__replies.slice(x), mark);
  expect(replies.length).toBeGreaterThan(0);
  expect(replies.filter(r => !r.ok), JSON.stringify(replies)).toEqual([]);
  expect(replies.map(r => r.result?.path).filter(Boolean)).not.toContain('restart');
});

test('output routes change live: a second output route is accepted and the sound keeps going', async ({ page }) => {
  await boot(page);
  await page.keyboard.down('a');
  await expect.poll(() => held(page)).toEqual([48]);
  const doc = await page.evaluate(() => (window as any).__wirescapeTest.state());
  doc.outputs = [{ module: 5, port: 'audio', bus_channel: 0 }, { module: 5, port: 'audio', bus_channel: 1 }];
  const reply = await cmd(page, { type: 'applyGraph', patch: doc });
  expect(reply.ok, JSON.stringify(reply)).toBe(true);
  expect(reply.result.path).toBe('live');
  expect(await held(page)).toEqual([48]);
  expect((await sample(page, 200)).max).toBeGreaterThan(0.001);
  await page.keyboard.up('a');
});
