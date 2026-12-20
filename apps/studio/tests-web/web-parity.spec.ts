// SPDX-License-Identifier: GPL-3.0-only
// Desktop features in the browser: the user patch library, data slots (setData), the host transport,
// output level and meters, and app.restartEngine. Real WASM engine; no devices.
import { expect, test, type Page } from '@playwright/test';

type Msg = Record<string, any>;
const boot = async (page: Page) => {
  await page.goto('./');
  await page.getByTestId('web-start').click();
  await expect(page.locator('body')).toHaveAttribute('data-ready', 'true');
};
const command = (page: Page, message: Msg): Promise<Msg> => page.evaluate(cmd => new Promise<Msg>(resolve => {
  const bridge = (window as any).__wirescapeWeb;
  const off = bridge.onMessage((reply: Msg) => { if (reply.re === cmd.id) { off(); resolve(reply); } });
  bridge.send(cmd);
}), { v: 0, ...message } as Msg);
const nextPush = (page: Page, type: string, pred = 'true') => page.evaluate(([type, pred]) => new Promise<Msg>(resolve => {
  const test = new Function('m', 'return ' + pred) as (m: Msg) => boolean;
  const off = (window as any).__wirescapeWeb.onMessage((m: Msg) => { if (m.type === type && test(m)) { off(); resolve(m); } });
}), [type, pred] as const);
const peak = (page: Page) => page.evaluate(() => (window as any).__wirescapeWeb.peak as number);
/** Loudest output peak over a short window. */
const loudness = async (page: Page, ms = 600) => {
  let loud = 0;
  for (const until = Date.now() + ms; Date.now() < until;) { loud = Math.max(loud, await peak(page)); await page.waitForTimeout(30); }
  return loud;
};

test('Save stores the patch in the browser library: the name and unsaved mark update, PATCHES lists and reopens it', async ({ page }) => {
  await boot(page);
  await page.getByTestId('save-patch').click();
  await page.getByTestId('web-save-name').fill('Night drive');
  await page.getByTestId('web-save-confirm').click();
  await expect(page.getByTestId('web-save-dialog')).toHaveCount(0);
  await expect(page.getByTestId('patch-name')).toHaveText('Night drive.json');
  await expect(page.getByTestId('dirty-dot')).not.toHaveClass(/\bon\b/);
  // A second Save goes to the same library patch without asking.
  const quiet = await page.evaluate(() => (window as any).__wirescapeWeb.savePatch('{"format":"wirescape.native.patch","version":2,"modules":[],"connections":[]}'));
  expect(quiet).toEqual({ name: 'Night drive.json' });
  await page.evaluate(() => (window as any).__wirescapeWeb.openPatch({ library: 'reset' }));
  // Survives a reload: PATCHES › USER PATCHES lists it and opens it.
  await page.reload();
  await page.getByTestId('web-start').click();
  await expect(page.locator('body')).toHaveAttribute('data-ready', 'true');
  // Headless Firefox can reload before the clean-close mark is stored, which offers crash recovery.
  if (await page.getByTestId('recovery-modal').isVisible()) await page.getByTestId('recovery-decline').click();
  const listed = await page.evaluate(() => (window as any).__wirescapeWeb.openPatch({ library: 'list' }));
  expect(JSON.parse(listed.text)).toEqual(['Night drive.json']);
  await page.getByTestId('open-patch-browser').click();
  await page.getByTestId('user-patch-0').click();
  // The browser closes once the patch has loaded; the restored draft may already show the same name.
  await expect(page.getByTestId('user-patch-0')).toBeHidden();
  await expect(page.getByTestId('patch-name')).toHaveText('Night drive.json');
  // Saving under an existing name asks before replacing it.
  await page.evaluate(() => (window as any).__wirescapeWeb.openPatch({ library: 'reset' }));
  await page.getByTestId('save-patch').click();
  await expect(page.getByTestId('web-save-name')).toHaveValue('Night drive');
  await page.getByTestId('web-save-confirm').click();
  await expect(page.getByTestId('web-save-confirm')).toHaveText('Replace');
  await page.getByTestId('web-save-cancel').click();
  await expect(page.getByTestId('web-save-dialog')).toHaveCount(0);
});

test('the engine declares data slots, transport and output level; setData changes the sound', async ({ page }) => {
  await boot(page);
  const hello = await page.evaluate(() => new Promise<Msg>(resolve => {
    const off = (window as any).__wirescapeWeb.onMessage((m: Msg) => { if (m.type === 'hello') { off(); resolve(m); } });
  }));
  expect(hello.capabilities).toEqual(expect.arrayContaining(['applyGraph', 'transport', 'outputGain']));
  const slots = Object.fromEntries((hello.catalogue.modules as Msg[]).filter(m => m.data_slots).map(m => [m.id, m.data_slots]));
  expect(slots['essentials.sequencer']).toEqual(['pattern']);
  expect(slots['essentials.drum_machine']).toEqual(['pattern']);
  expect(slots['sequencing.groove']).toEqual(['pattern']);

  // Sequencer melody (modules/sequencer/demos/first-melody.json, shortened to two notes).
  const step = (key: number) => ({ kind: 'note', keys: [key, key, key, key, key], key_count: 1, velocity: 0.8, gate: 50 });
  const melody = { format: 1, t1_length: 4, t1_speed: '1/16', t1_steps: [step(48), { kind: 'rest' }, step(55), { kind: 'rest' }] };
  const patch = { format: 'wirescape.native.patch', version: 2, settings: {},
    modules: [{ id: 1, module: 'essentials.sequencer', data: { pattern: {} } }, { id: 2, module: 'essentials.vco' },
      { id: 3, module: 'essentials.adsr' }, { id: 4, module: 'essentials.vca' }, { id: 5, module: 'essentials.output' }],
    connections: [
      { kind: 'signal', from: { module: 1, port: 't1_pitch' }, to: { module: 2, port: 'pitch' } },
      { kind: 'signal', from: { module: 1, port: 't1_gate' }, to: { module: 3, port: 'gate' } },
      { kind: 'signal', from: { module: 2, port: 'audio' }, to: { module: 4, port: 'audio' } },
      { kind: 'signal', from: { module: 3, port: 'envelope' }, to: { module: 4, port: 'gain_cv' } },
      { kind: 'signal', from: { module: 4, port: 'audio' }, to: { module: 5, port: 'audio' } }] };
  expect((await command(page, { id: 'load', type: 'loadGraph', patch })).ok).toBe(true);
  expect(await loudness(page)).toBeLessThan(0.001); // the stored empty pattern loads silent
  expect((await command(page, { id: 'data', type: 'setData', moduleId: 1, slot: 'pattern', value: melody })).ok).toBe(true);
  await expect.poll(() => loudness(page, 300)).toBeGreaterThan(0.05);
  const refused = await command(page, { id: 'bad', type: 'setData', moduleId: 1, slot: 'pattern',
    value: { ...melody, t1_steps: [{ ...step(48), gate: 0 }] } });
  expect(refused).toMatchObject({ ok: false, code: 'invalid' });

  // Transport: status carries it; stopping silences the sequencer, playing again sounds.
  const stopped = nextPush(page, 'status', 'm.status.transport && m.status.transport.playing === false');
  expect((await command(page, { id: 'stop', type: 'setTransport', playing: false })).ok).toBe(true);
  expect((await stopped).status.transport.bpm).toBe(120);
  await page.waitForTimeout(1500);
  expect(await loudness(page)).toBeLessThan(0.001);
  const playing = nextPush(page, 'status', 'm.status.transport && m.status.transport.bpm === 90');
  expect((await command(page, { id: 'play', type: 'setTransport', playing: true, bpm: 90 })).ok).toBe(true);
  expect((await playing).status.transport.playing).toBe(true);
  await expect.poll(() => loudness(page, 300)).toBeGreaterThan(0.05);
  await expect(page.getByTestId('transport-bpm')).toHaveValue('90');

  // Output level: reported in status, remembered for the next visit.
  const quieter = nextPush(page, 'status', 'm.status.audio.outputGainDb === -12');
  expect((await command(page, { id: 'gain', type: 'setOutputGain', db: -12 })).ok).toBe(true);
  await quieter;
  expect(await page.evaluate(() => localStorage.getItem('wirescape.web.outputGainDb'))).toBe('-12');
  expect((await command(page, { id: 'gain0', type: 'setOutputGain', db: 0 })).ok).toBe(true);
});

test('a stereo patch meters both Output modules, and app.restartEngine starts a fresh engine', async ({ page }) => {
  await boot(page);
  const patch = { format: 'wirescape.native.patch', version: 2, settings: {},
    modules: [{ id: 1, module: 'essentials.vco', parameters: { frequency: 220 } }, { id: 2, module: 'essentials.output' },
      { id: 3, module: 'essentials.output' }],
    connections: [{ kind: 'signal', from: { module: 1, port: 'audio' }, to: { module: 2, port: 'audio' } },
      { kind: 'signal', from: { module: 1, port: 'audio' }, to: { module: 3, port: 'audio' } }],
    outputs: [{ module: 2, port: 'audio', bus_channel: 0 }, { module: 3, port: 'audio', bus_channel: 1 }] };
  expect((await command(page, { id: 'load', type: 'loadGraph', patch })).ok).toBe(true);
  const meters = await nextPush(page, 'telemetry', 'm.telemetry.meters["3"] && m.telemetry.meters["3"][1] > 0.1');
  expect(meters.telemetry.meters['2'][0]).toBeGreaterThan(0.1);
  const before = await page.evaluate(() => (window as any).__wirescapeWeb.session as string);
  // (onMessage replays the current hello to a new listener: wait for another session's.)
  const hello = nextPush(page, 'hello', `m.session !== ${JSON.stringify(before)}`);
  expect((await command(page, { id: 'restart', type: 'app.restartEngine' })).ok).toBe(true);
  expect((await hello).session).not.toBe(before);
  // Studio loads its patch again on the new engine, which plays.
  await expect(page.getByTestId('boot-error')).toHaveCount(0);
  await expect.poll(async () => {
    await command(page, { id: 'n' + Date.now(), type: 'noteOn', note: 60, velocity: 1 });
    return peak(page);
  }, { timeout: 15_000 }).toBeGreaterThan(0.001);
});

test('Sound Field recordings download only when a patch uses Sound Field, then it sounds', async ({ page }) => {
  const fetched: string[] = [];
  page.on('request', r => { if (r.url().includes('wirescape-recordings.bin')) fetched.push(r.url()); });
  await boot(page);
  await page.waitForTimeout(500);
  expect(fetched).toEqual([]); // the starter has no Sound Field
  const patch = { format: 'wirescape.native.patch', version: 2,
    modules: [{ id: 1, module: 'essentials.sound_field', version: 1, parameters: {} }, { id: 2, module: 'essentials.output' }],
    connections: [{ kind: 'signal', from: { module: 1, port: 'left' }, to: { module: 2, port: 'audio' } }] };
  expect((await command(page, { id: 'sf', type: 'loadGraph', patch })).ok).toBe(true);
  expect(fetched.length).toBe(1);
  await expect.poll(() => peak(page), { timeout: 15_000 }).toBeGreaterThan(0.001);
  expect((await command(page, { id: 'sf2', type: 'loadGraph', patch })).ok).toBe(true);
  expect(fetched.length).toBe(1); // once per engine
});

test('after NEW, edits wait for an Output instead of landing on the old patch', async ({ page }) => {
  await boot(page);
  await page.evaluate(() => {
    const w = window as any;
    w.__seen = [];
    w.__wirescapeWeb.onMessage((m: Msg) => { if (m.ok === false) w.__seen.push(m.message); });
  });
  await page.getByTestId('new-patch').click();
  const add = async (name: RegExp) => {
    await page.locator('.library-item').filter({ has: page.locator('strong', { hasText: name }) }).first().click();
    await page.waitForTimeout(500);
  };
  await add(/^Sequencer$/);
  await page.locator('.seq-cell').nth(2).click();
  await page.waitForTimeout(500);
  const refusals = () => page.evaluate(() => (window as any).__seen as string[]);
  expect((await refusals()).filter(m => !/needs an Output/.test(m))).toEqual([]);
  // With an Output the whole document, step edit included, runs.
  const before = (await refusals()).length;
  await add(/^Output$/);
  await page.locator('.seq-cell').nth(5).click();
  await page.waitForTimeout(800);
  expect((await refusals()).slice(before)).toEqual([]);
});

test('the patch library reopens a connection the browser closed', async ({ page }) => {
  await boot(page);
  const save = () => page.evaluate(() => (window as any).__wirescapeWeb
    .openPatch({ library: 'list' }).then(() => 'ok', (e: Error) => e.message));
  expect(await save()).toBe('ok');
  await page.evaluate(() => {
    const real = IDBDatabase.prototype.transaction;
    IDBDatabase.prototype.transaction = function (this: IDBDatabase) {
      IDBDatabase.prototype.transaction = real;
      throw new DOMException('closed', 'InvalidStateError');
    } as typeof real;
  });
  expect(await save()).toBe('ok');
});

test('a stalled recordings download does not hold up the engine', async ({ page }) => {
  await page.route('**/wirescape-recordings.bin', () => { /* never answered */ });
  await boot(page);
  const reply = await command(page, { id: 'sf', type: 'loadGraph', patch: { format: 'wirescape.native.patch', version: 2,
    modules: [{ id: 1, module: 'essentials.sound_field' }, { id: 2, module: 'essentials.output' }], connections: [] } });
  expect(reply.ok).toBe(true);
  expect((await command(page, { id: 'after', type: 'setTransport', bpm: 100 })).ok).toBe(true);
});
