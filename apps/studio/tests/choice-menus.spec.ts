// SPDX-License-Identifier: GPL-3.0-only
// Owner note 2026-12-17: choice dropdowns (Ensemble mode, Lush Reverb space...) opened empty in the real app,
// because the engine's hello catalogue carries no option labels and replaced the static catalogue wholesale.
import { test, expect } from '@playwright/test';
declare const process: { pid: number; env: Record<string, string | undefined> };
// @ts-expect-error Node is provided by Playwright; Studio's app tsconfig is browser-only.
import { spawn } from 'node:child_process';
// @ts-expect-error Node is provided by Playwright; Studio's app tsconfig is browser-only.
import { existsSync, readFileSync } from 'node:fs';
// @ts-expect-error Node is provided by Playwright; Studio's app tsconfig is browser-only.
import { tmpdir } from 'node:os';
// @ts-expect-error Node is provided by Playwright; Studio's app tsconfig is browser-only.
import { join, resolve } from 'node:path';
import type { ModuleDescriptor } from '../src/modules/types';

const staticMods = (JSON.parse(readFileSync(resolve('public/wirescape_modules.json'), 'utf8')) as { modules: ModuleDescriptor[] }).modules;
const stripped = (m: ModuleDescriptor): ModuleDescriptor => ({
  ...m, parameters: m.parameters.map(({ choices: _c, visibleWhen: _v, ...p }) => p as typeof p),
});

async function expectAllChoicesPresent(live: ModuleDescriptor[]): Promise<number> {
  const { withStaticPresentation } = await import('../src/modules/registry');
  const byId = new Map(staticMods.map(m => [m.id, m]));
  let n = 0;
  for (const m of live.map(withStaticPresentation)) {
    for (const sp of byId.get(m.id)?.parameters ?? []) {
      if (!sp.choices?.length) continue;
      const p = m.parameters.find(q => q.id === sp.id);
      expect(p?.choices, `${m.id}/${sp.id} lost its choices`).toBeTruthy();
      expect(p!.choices!.length, `${m.id}/${sp.id}`).toBe(sp.choices.length);
      for (const c of p!.choices!) { expect(typeof c.label).toBe('string'); expect(c.label.length).toBeGreaterThan(0); expect(Number.isFinite(c.value)).toBe(true); }
      n++;
    }
  }
  return n;
}

test('CM1: a catalogue without choices (as the engine sends it) gets every static choice list back', async () => {
  const { withStaticPresentation } = await import('../src/modules/registry');
  const n = await expectAllChoicesPresent(staticMods.map(stripped));
  expect(n).toBeGreaterThan(100);
  const ens = withStaticPresentation(stripped(staticMods.find(m => m.id === 'essentials.ensemble')!));
  expect(ens.parameters.find(p => p.id === 'mode')!.choices).toHaveLength(5);
});

test('CM2: bare-string choices are normalised, and the engine own {value,label} lists are kept', async () => {
  const { withStaticPresentation } = await import('../src/modules/registry');
  const base = { id: 'x.y', name: 'X', category: 'T', ports: [] };
  const mk = (choices: unknown) => ({ ...base, parameters: [{ id: 'm', name: 'M', unit: '', minimum: 0, maximum: 2, default: 0, taper: 'linear', step: 1, decimals: 0, modulatable: false, choices }] }) as unknown as ModuleDescriptor;
  expect(withStaticPresentation(mk(['A', 'B', 'C'])).parameters[0]!.choices).toEqual([{ value: 0, label: 'A' }, { value: 1, label: 'B' }, { value: 2, label: 'C' }]);
  const own = [{ value: 0, label: 'P' }, { value: 1, label: 'Q' }];
  expect(withStaticPresentation(mk(own)).parameters[0]!.choices).toEqual(own);
});

test('CM3: the real engine hello (--null-audio), run through the registry merge, has all choice lists', async () => {
  const exe = resolve(process.env.WIRESCAPE_ENGINE ?? '../../build/native/Release/wirescape-engine.exe');
  test.skip(!existsSync(exe), 'native engine not built');
  const hello = await new Promise<{ catalogue: { modules: ModuleDescriptor[] } }>((ok, fail) => {
    const child = spawn(exe, ['--null-audio', '--settings', join(tmpdir(), `choice-menus-${process.pid}.json`)], { stdio: ['pipe', 'pipe', 'ignore'] });
    let buf = '';
    const timer = setTimeout(() => { child.kill(); fail(new Error('no hello')); }, 15000);
    child.stdout.on('data', (d: unknown) => {
      buf += String(d);
      const i = buf.indexOf('\n');
      if (i >= 0) { clearTimeout(timer); child.kill(); ok(JSON.parse(buf.slice(0, i))); }
    });
    child.on('error', fail);
  });
  expect(await expectAllChoicesPresent(hello.catalogue.modules)).toBeGreaterThan(100);
});
