// SPDX-License-Identifier: GPL-3.0-only
import { test, expect } from '@playwright/test';
import { boot, settle, state } from './helpers';

// TR3 (0008 decisions 8 and 9): one host transport control in the status bar.

test('FakeEngine implements setTransport and reports it in status', async ({ page }) => {
  await boot(page);
  const r = await page.evaluate(async () => {
    const e = window.__wirescapeTest.engine as any;
    const seen: any[] = [];
    e.onStatus((s: any) => seen.push(s.transport && { ...s.transport }));
    const caps = [...e.capabilities];
    await e.setTransport({ bpm: 90, playing: false });
    const stopped = { ...seen[seen.length - 1] };
    await new Promise(r => setTimeout(r, 150));
    const later = { ...seen[seen.length - 1] };
    await e.setTransport({ playing: true, beat: 4 });
    const located = { ...seen[seen.length - 1] };
    const bad: string[] = [];
    for (const t of [{ bpm: 19 }, { bpm: 301 }, { bpm: NaN }, { beat: -1 }, { playing: 'x' }])
      try { await e.setTransport(t); bad.push('accepted'); } catch (err: any) { bad.push(err.detail?.code ?? 'other'); }
    return { caps, stopped, later, located, bad, first: seen[0] };
  });
  expect(r.caps).toContain('transport');
  expect(r.first).toMatchObject({ bpm: 120, playing: true });
  expect(r.stopped).toMatchObject({ bpm: 90, playing: false });
  expect(r.later.beat).toBe(r.stopped.beat); // stop freezes the beat
  expect(r.located).toMatchObject({ bpm: 90, playing: true });
  expect(r.located.beat).toBeGreaterThanOrEqual(4);
  expect(r.bad).toEqual(['invalid', 'invalid', 'invalid', 'invalid', 'invalid']);
});

test('status bar tempo field and play/stop drive the transport; the Clock display is gone', async ({ page }) => {
  await boot(page);
  await page.evaluate(() => {
    const e = window.__wirescapeTest.engine as any;
    void e.loadGraph({ format: 'wirescape.native.patch', version: 2, connections: [],
      modules: [{ id: 1, module: 'essentials.clock', parameters: { bpm: 77, run: 1 } }] });
  });
  await settle(page);
  await expect(page.getByTestId('status-clock')).toHaveCount(0);
  await expect(page.getByTestId('clock-toggle')).toHaveCount(0);
  const bpm = page.getByTestId('transport-bpm');
  await expect(bpm).toHaveValue('120');
  await bpm.fill('90'); await bpm.press('Enter');
  await expect(bpm).toHaveValue('90');
  const play = page.getByTestId('transport-play');
  await expect(play).toHaveText('STOP');
  await play.click();
  await expect(play).toHaveText('PLAY');
  await play.click();
  await expect(play).toHaveText('STOP');
  await bpm.fill('999'); await bpm.press('Enter');
  await expect(bpm).toHaveValue('90'); // out of range: refused, shows the host value
});

test('new Clock modules default to host sync; existing documents are not migrated', async ({ page }) => {
  await boot(page);
  const r = await page.evaluate(async () => {
    const t = window.__wirescapeTest as any;
    const e = t.engine as any;
    await e.loadGraph({ format: 'wirescape.native.patch', version: 2, connections: [],
      modules: [{ id: 1, module: 'essentials.clock', parameters: { bpm: 77, run: 1 } }] });
    return { old: e.nodes.get(1).params.sync, constant: t.newModuleTempoDefault };
  });
  expect(r.old ?? 0).toBe(0);
  expect(r.constant).toBe('host');
});

test('new Groove modules default to tempo_source host in a v2 config; old documents are not migrated (0008 decision 8)', async ({ page }, testInfo) => {
  await boot(page);
  await page.evaluate(() => window.__wirescapeTest.addModule('sequencing.groove'));
  await settle(page);
  await page.screenshot({ path: testInfo.outputPath('new-groove-host-default.png') });
  const saved = await state(page);
  const groove = saved.modules.find((m: any) => m.module === 'sequencing.groove');
  expect(groove.config.version).toBe(2);
  expect(groove.config.tempo_source).toBe('host');
  expect(groove.config.bpm).toBe(120);
  expect(groove.config.tracks.length).toBeGreaterThanOrEqual(1);
  expect(Object.keys(groove.config).sort()).toEqual(['bpm', 'tempo_source', 'tracks', 'version']);

  // A loaded document without tempo_source is unchanged on save.
  const old = { format: 'wirescape.native.patch', version: 2, connections: [],
    modules: [{ id: 1, module: 'sequencing.groove', parameters: {} }] };
  const after = await page.evaluate(async (p) => {
    const t = window.__wirescapeTest as any;
    await t.load(p);
    return t.save();
  }, old);
  const g = after.modules.find((m: any) => m.module === 'sequencing.groove');
  expect(g.config).toBeUndefined();
});
