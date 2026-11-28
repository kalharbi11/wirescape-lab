// SPDX-License-Identifier: GPL-3.0-only
/** MM3b map mode (0024 §3.7, §3.4; 0026 §4.1): highlighting, CC Learn's full-range default (I6),
 * OSC learn on the controller stream, no fallback. FakeEngine, devices off. */
import { test, expect, type Page } from '@playwright/test';
import { boot, settle, state, knob } from './helpers';
import type { PatchV2 } from '../src/patch/types';
import type { ModuleRegistry } from '../src/modules/registry';
import type { ModuleDescriptor } from '../src/modules/types';

const KEYSTEP = 'Arturia KeyStep|midi:0';
const lfo: ModuleDescriptor = {
  id: 'essentials.lfo', name: 'LFO', category: 'Test', ports: [],
  parameters: [
    { id: 'depth', name: 'Depth', unit: '', minimum: 0, maximum: 1, default: 1, taper: 'linear', step: 0, decimals: 3, modulatable: true },
    { id: 'sync', name: 'Sync', unit: '', minimum: 0, maximum: 1, default: 0, taper: 'linear', step: 1, decimals: 0, modulatable: false },
  ],
};
const registry = { get: (id: string) => id === lfo.id ? lfo : undefined } as ModuleRegistry;
const oscRows = (n = 8, from = 0) => Array.from({ length: n }, (_, i) => ({ pattern: `/ws/knob/${i + from + 1}`,
  argument: 0, kind: 'cv', input_min: 0, input_max: 1, output_min: 0, output_max: 1, smoothing_ms: 5, timeout_ms: 0, stale: 'hold' }));
const oscPatch = (rows = oscRows(), extra: PatchV2['connections'] = []): PatchV2 => ({
  format: 'wirescape.native.patch', version: 2,
  modules: [{ id: 1, module: 'osc.in', config: { port: 9000, lan: false, rows } },
    { id: 2, module: 'essentials.lfo', parameters: { depth: .25 } }, { id: 3, module: 'essentials.lfo' }],
  connections: extra,
});
const at = (address: string, port = 9000) => ({ port, address });

test('MM3b Node: OSC learn reuses a matching row, else rewrites the lowest free default row', async () => {
  const { planOscLearn } = await import('../src/app/mappings');
  const p = oscPatch();
  const before = JSON.stringify(p);
  const reuse = planOscLearn(p, registry, { module: 2, port: 'depth' }, at('/ws/knob/3'), 99);
  expect(reuse.connection).toEqual({ kind: 'modulation', from: { module: 1, port: 'row3' }, to: { module: 2, port: 'depth' }, amount: 1 });
  expect(reuse.patch.modules.find(m => m.id === 2)!.parameters!.depth).toBe(0); // full range: base at the minimum
  expect(JSON.stringify(reuse.patch.modules[0])).toBe(JSON.stringify(p.modules[0])); // row untouched
  const fresh = planOscLearn(p, registry, { module: 2, port: 'depth' }, at('/fader/a'), 99);
  expect(fresh.connection.from).toEqual({ module: 1, port: 'row1' });
  const rows = (fresh.patch.modules[0].data as any)?.routes?.rows ?? (fresh.patch.modules[0].config as any).rows;
  expect(rows[0]).toMatchObject({ pattern: '/fader/a', kind: 'cv', output_min: 0, output_max: 1, enabled: true });
  expect(rows[1].pattern).toBe('/ws/knob/2');
  expect(JSON.stringify(p)).toBe(before);
});

test('MM3b Node: a full OSC In gets a hidden second OSC In on the same port; 65th node refused', async () => {
  const { planOscLearn } = await import('../src/app/mappings');
  const wired = Array.from({ length: 8 }, (_, i) => ({ kind: 'modulation' as const,
    from: { module: 1, port: 'row' + (i + 1) }, to: { module: 3, port: 'rate' }, amount: .1 }));
  const p = oscPatch(oscRows(), wired);
  const plan = planOscLearn(p, registry, { module: 2, port: 'depth' }, at('/fader/a'), 7);
  const added = plan.patch.modules.find(m => m.id === 7)!;
  expect(added.module).toBe('osc.in');
  expect(plan.connection.from).toEqual({ module: 7, port: 'row1' });
  expect(plan.patch.ui?.mappingNodes).toEqual([7]);
  const cfg = { ...(added.config as any), ...((added.data as any)?.routes ?? {}) };
  expect(cfg.port).toBe(9000);
  expect(cfg.lan).toBe(false);
  expect(cfg.rows[0].pattern).toBe('/fader/a');
  const full = oscPatch(oscRows(), wired);
  for (let i = 0; i < 61; i++) full.modules.push({ id: 100 + i, module: 'essentials.lfo' });
  expect(() => planOscLearn(full, registry, { module: 2, port: 'depth' }, at('/fader/a'), 7)).toThrow(/65th node/);
});

test('MM3b Node: OSC learn refuses with the reason — no OSC In on the port, setParam-only, owned', async () => {
  const { planOscLearn } = await import('../src/app/mappings');
  const p = oscPatch();
  expect(() => planOscLearn(p, registry, { module: 2, port: 'depth' }, at('/x', 9100), 9))
    .toThrow('OSC learn needs an OSC In listening on port 9100; add one first.');
  expect(() => planOscLearn(p, registry, { module: 2, port: 'sync' }, at('/x'), 9))
    .toThrow('sets voices or structure; map it in the Player');
  const owned = oscPatch(oscRows(), [{ kind: 'modulation', from: { module: 1, port: 'row2' }, to: { module: 2, port: 'depth' }, amount: .5 }]);
  expect(() => planOscLearn(owned, registry, { module: 2, port: 'depth' }, at('/x'), 9)).toThrow(/^Mapped to OSC \/ws\/knob\/2\./);
});

// ---- Studio (FakeEngine) ----

const vcfPatch = (extra: Partial<PatchV2> = {}): PatchV2 => ({
  format: 'wirescape.native.patch', version: 2,
  modules: [{ id: 2, module: 'essentials.vcf', parameters: { cutoff: 1000, resonance: .5 } },
    { id: 4, module: 'essentials.lfo' }],
  connections: [],
  ui: { positions: { '2': [700, 80], '4': [700, 520] }, labels: {}, view: { x: 0, y: 0, zoom: 1 } },
  ...extra,
});
const withOscIn = (): PatchV2 => {
  const p = vcfPatch();
  p.modules.push({ id: 1, module: 'osc.in', config: { port: 9000, lan: false, rows: oscRows() } });
  p.ui!.positions!['1'] = [40, 80];
  return p;
};
async function setup(page: Page, p: PatchV2) {
  await boot(page);
  await page.evaluate(p => window.__wirescapeTest.load(p, 'MM3b'), p);
  await page.evaluate(() => window.__wirescapeTest.zoomTo(1));
  await settle(page);
  await page.evaluate(() => window.__wirescapeTest.flushHistory());
}
const stream = (page: Page) => page.evaluate(() => (window.__wirescapeTest.engine as any).controllerSetting);
const spy = (page: Page) => page.evaluate(() => {
  const e = window.__wirescapeTest.engine as any, w = window as any;
  w.__calls = [];
  for (const m of ['setParam', 'setModAmount', 'loadGraph', 'applyGraph']) {
    const o = e[m].bind(e);
    e[m] = (...a: any[]) => { w.__calls.push(m); return o(...a); };
  }
});
const calls = (page: Page) => page.evaluate(() => (window as any).__calls as string[]);
const emitOsc = (page: Page, address: string, matched = false, port = 9000) => page.evaluate(e =>
  (window.__wirescapeTest.engine as any).emitController([{ kind: 'osc', t: 1, args: [0.5], ...e }]), { address, matched, port });
const sync = (page: Page) => page.locator('.module[data-id="4"] [data-param="sync"]');
const mapMode = (page: Page) => page.getByTestId('map-mode-btn');

test('MM3b map mode: toolbar toggle highlights mappable, badges owned, dims setParam-only; Esc leaves', async ({ page }) => {
  const p = vcfPatch({ modules: [...vcfPatch().modules, { id: 5, module: 'midi.cc_to_cv' }] });
  p.connections.push({ kind: 'modulation', from: { module: 5, port: 'cc1' }, to: { module: 2, port: 'resonance' }, amount: .3 });
  p.ui!.positions!['5'] = [40, 520];
  await setup(page, p);
  await expect(page.getByTestId('map-bar')).toBeHidden();
  await mapMode(page).click();
  await expect(mapMode(page)).toHaveAttribute('aria-pressed', 'true');
  await expect(page.getByTestId('map-bar')).toBeVisible();
  await expect(knob(page, 2, 'cutoff')).toHaveAttribute('data-map-free', 'true');
  await expect(knob(page, 2, 'resonance')).toHaveAttribute('data-map-source', 'CC 1 · any channel');
  await expect(sync(page)).toHaveAttribute('data-map-dim', 'true');
  await expect(sync(page)).toHaveAttribute('title', 'sets voices or structure; map it in the Player');
  await sync(page).click();
  await expect(page.getByTestId('map-bar')).toContainText('sets voices or structure; map it in the Player');
  await page.keyboard.press('Escape');
  await expect(page.getByTestId('map-bar')).toBeHidden();
  await expect(mapMode(page)).toHaveAttribute('aria-pressed', 'false');
  await expect(knob(page, 2, 'cutoff')).not.toHaveAttribute('data-map-free', 'true');
  await expect(sync(page)).not.toHaveAttribute('data-map-dim', 'true');
});

test('MM3b map mode: clicking an owned parameter selects its row in the Mappings panel', async ({ page }) => {
  const p = vcfPatch({ modules: [...vcfPatch().modules, { id: 5, module: 'midi.cc_to_cv' }] });
  p.connections.push({ kind: 'modulation', from: { module: 5, port: 'cc1' }, to: { module: 2, port: 'resonance' }, amount: .3 });
  await setup(page, p);
  await mapMode(page).click();
  await knob(page, 2, 'resonance').click({ force: true });
  await expect(page.getByTestId('mappings-panel')).toBeVisible();
  await expect(page.getByTestId('mapping-row')).toHaveAttribute('aria-selected', 'true');
  expect((await state(page)).connections).toEqual(p.connections);
});

test('MM3b I6: a CC learned in map mode sweeps the full range; earlier mappings keep base and amount', async ({ page }) => {
  const p = vcfPatch({ modules: [...vcfPatch().modules, { id: 5, module: 'midi.cc_to_cv' }, { id: 6, module: 'midi.in' }] });
  p.connections.push({ kind: 'event', from: { module: 6, port: 'midi' }, to: { module: 5, port: 'midi' } },
    { kind: 'modulation', from: { module: 5, port: 'cc1' }, to: { module: 2, port: 'resonance' }, amount: .3 });
  p.ui!.positions!['5'] = [40, 520]; p.ui!.positions!['6'] = [40, 80];
  await setup(page, p);
  await mapMode(page).click();
  await knob(page, 2, 'cutoff').click();
  await expect(page.getByTestId('learn-bar')).toBeVisible();
  await page.evaluate(d => window.__wirescapeTest.engine.emitMidiCc(d, 1, 74, 99), KEYSTEP);
  await page.getByTestId('learn-confirm').click();
  await settle(page);
  const s = await state(page);
  const vcf = s.modules.find((m: any) => m.id === 2);
  expect(vcf.parameters.cutoff).toBe(20); // the parameter minimum: min 0 %, max 100 %
  expect(vcf.parameters.resonance).toBe(.5); // the earlier mapping keeps its base…
  const mods = s.connections.filter((c: any) => c.kind === 'modulation');
  expect(mods.find((c: any) => c.to.port === 'resonance').amount).toBe(.3); // …and its amount
  expect(mods.find((c: any) => c.to.port === 'cutoff').amount).toBe(1);
  // Re-learning the earlier mapping in place keeps its base and amount (I6).
  await page.keyboard.press('Escape');
  await knob(page, 2, 'resonance').click({ button: 'right', force: true });
  await page.getByTestId('context-midi').click();
  await page.evaluate(d => window.__wirescapeTest.engine.emitMidiCc(d, 1, 75, 99), KEYSTEP);
  await page.getByTestId('learn-confirm').click();
  await settle(page);
  const r = await state(page);
  expect(r.modules.find((m: any) => m.id === 2).parameters.resonance).toBe(.5);
  expect(r.connections.find((c: any) => c.kind === 'modulation' && c.to.port === 'resonance').amount).toBe(.3);
});

test('MM3b OSC learn: arms the controller stream, an unmatched message maps as one applyGraph, one undo step', async ({ page }) => {
  await setup(page, withOscIn());
  const before = await state(page);
  expect(await stream(page)).toEqual({ kinds: [], oscUnmatched: false });
  await mapMode(page).click();
  await knob(page, 2, 'cutoff').click();
  expect(await stream(page)).toEqual({ kinds: ['osc'], oscUnmatched: true });
  await expect(page.getByTestId('map-bar')).toContainText('send an OSC message');
  await spy(page);
  await emitOsc(page, '/fader/a', false, 9100); // a port with no OSC In is ignored
  await emitOsc(page, '/fader/a');
  await expect.poll(() => calls(page)).toEqual(['applyGraph']);
  const s = await state(page);
  expect(s.connections).toContainEqual({ kind: 'modulation', from: { module: 1, port: 'row1' }, to: { module: 2, port: 'cutoff' }, amount: 1 });
  expect(s.modules.find((m: any) => m.id === 2).parameters.cutoff).toBe(20);
  const osc = s.modules.find((m: any) => m.id === 1);
  const rows = osc.data?.routes?.rows ?? osc.config.rows;
  expect(rows[0].pattern).toBe('/fader/a');
  // The stream is off again once the mapping commits; the MIDI Learn bar it shared is closed.
  expect(await stream(page)).toEqual({ kinds: [], oscUnmatched: false });
  await expect(page.getByTestId('learn-bar')).toBeHidden();
  await page.evaluate(() => window.__wirescapeTest.undo());
  await settle(page);
  expect(await state(page)).toEqual(before);
});

test('MM2-u I7: OSC learn on a full OSC In adds a hidden second OSC In; one undo returns the identical document', async ({ page }) => {
  const p = withOscIn();
  p.modules.push({ id: 5, module: 'essentials.lfo' });
  p.ui!.positions!['5'] = [700, 300];
  for (let i = 1; i <= 8; i++)
    p.connections.push({ kind: 'modulation', from: { module: 1, port: 'row' + i }, to: { module: 5, port: 'rate' }, amount: .1 });
  await setup(page, p);
  const before = await state(page);
  await mapMode(page).click();
  await knob(page, 2, 'cutoff').click();
  await spy(page);
  await emitOsc(page, '/fader/a');
  await expect.poll(() => calls(page)).toEqual(['applyGraph']);
  const s = await state(page);
  expect(s.modules.filter((m: any) => m.module === 'osc.in')).toHaveLength(2);
  expect(s.ui.mappingNodes).toHaveLength(1);
  await page.evaluate(() => window.__wirescapeTest.undo());
  await settle(page);
  expect(JSON.stringify(await state(page))).toBe(JSON.stringify(before));
});

test('MM3b OSC learn: Esc sends kinds [] and leaves the patch untouched', async ({ page }) => {
  await setup(page, withOscIn());
  const before = await state(page);
  await mapMode(page).click();
  await knob(page, 2, 'cutoff').click();
  expect(await stream(page)).toEqual({ kinds: ['osc'], oscUnmatched: true });
  await page.keyboard.press('Escape');
  expect(await stream(page)).toEqual({ kinds: [], oscUnmatched: false });
  await expect(page.getByTestId('learn-bar')).toBeHidden();
  await emitOsc(page, '/fader/a');
  await settle(page);
  expect(await state(page)).toEqual(before);
});

test('MM3b OSC learn needs a bound OSC In: map mode says so and does not arm the stream', async ({ page }) => {
  await setup(page, vcfPatch());
  await mapMode(page).click();
  await knob(page, 2, 'cutoff').click();
  await expect(page.getByTestId('map-bar')).toContainText('OSC learn needs an OSC In listening on a port; add one first.');
  expect(await stream(page)).toEqual({ kinds: [], oscUnmatched: false });
  await expect(page.getByTestId('learn-bar')).toBeVisible(); // CC learn still works
});

test('MM3b OSC learn without the controllerStream capability (web build) is disabled with a reason, no fallback', async ({ page }) => {
  await setup(page, withOscIn());
  await page.evaluate(() => {
    const e = window.__wirescapeTest.engine as any, w = window as any;
    e.capabilities.splice(e.capabilities.indexOf('controllerStream'), 1);
    w.__streamCalls = 0;
    const o = e.controllerStream.bind(e);
    e.controllerStream = (s: any) => { w.__streamCalls++; return o(s); };
  });
  const before = await state(page);
  await mapMode(page).click();
  await knob(page, 2, 'cutoff').click();
  await expect(page.getByTestId('map-bar')).toContainText('OSC learn is unavailable: this engine has no controller stream.');
  expect(await page.evaluate(() => (window as any).__streamCalls)).toBe(0);
  await page.keyboard.press('Escape');
  expect(await state(page)).toEqual(before);
});
