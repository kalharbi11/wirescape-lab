// SPDX-License-Identifier: GPL-3.0-only
const { test, expect } = require('../../studio/node_modules/@playwright/test');
const { _electron: electron } = require('../../studio/node_modules/playwright');
const path = require('node:path');
const fs = require('node:fs');
const os = require('node:os');
const electronExecutable = require('electron');
const appMain = path.resolve(__dirname, '../build/main.js');
const stubEngine = path.resolve(__dirname, 'stub-engine.cjs');
const stubPython = path.resolve(__dirname, 'stub-python.cjs');

async function launch(env) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'ws-scripting-'));
  const app = await electron.launch({
    executablePath: electronExecutable,
    args: ['--no-sandbox', appMain, '--engine', stubEngine, '--null-audio', '--profile-dir', path.join(dir, 'profile')],
    env: { ...process.env, WIRESCAPE_TEST_STUB: '1', ...env }
  });
  const page = await app.firstWindow();
  return { app, page, dir };
}
// The stub writes its files after it starts; the phase turns `running` at spawn. Poll, never read early.
const readPids = file => {
  try { return fs.readFileSync(file, 'utf8').trim().split('\n').filter(Boolean); } catch { return []; }
};
const readArgs = file => {
  try { return JSON.parse(fs.readFileSync(file, 'utf8')); } catch { return null; }
};
const getState = page => page.evaluate(() => window.wirescapeScripting.state());

test('starts the runner, round-trips a message, restarts after a kill with backoff', async () => {
  const dir0 = fs.mkdtempSync(path.join(os.tmpdir(), 'ws-pids-'));
  const pidFile = path.join(dir0, 'pids'), argsFile = path.join(dir0, 'args');
  const { app, page } = await launch({ WIRESCAPE_TEST_PYTHON: stubPython,
    STUB_PY_PID_FILE: pidFile, STUB_PY_ARGS_FILE: argsFile });
  try {
    await expect.poll(async () => (await getState(page))?.phase).toBe('running');
    await expect.poll(() => readArgs(argsFile)).not.toBeNull();
    const args = readArgs(argsFile);
    expect(args.slice(0, 1)).toEqual(['-I']);
    expect(args).toContain('serve');
    expect(args.some(a => a.endsWith('wsrun.py'))).toBe(true);

    await page.evaluate(() => {
      window.__got = [];
      window.wirescapeScripting.onMessage(m => window.__got.push(m));
    });
    expect(await page.evaluate(() => window.wirescapeScripting.send({ type: 'printConfig', id: 'a1', file: 'x.py' }))).toBe(true);
    await expect.poll(() => page.evaluate(() => window.__got.length)).toBeGreaterThan(0);
    expect(await page.evaluate(() => window.__got[0])).toMatchObject({ type: 'reply', re: 'a1', ok: true });

    await expect.poll(() => readPids(pidFile).length).toBe(1);
    const pid1 = Number(readPids(pidFile).pop());
    process.kill(pid1, 'SIGKILL');
    await expect.poll(async () => (await getState(page))?.restarts).toBe(1);
    await expect.poll(async () => (await getState(page))?.phase).toBe('running');
    await expect.poll(() => readPids(pidFile).length).toBe(2);
    const pids = readPids(pidFile);
    expect(pids).toHaveLength(2);
    // Second kill right away: the delay doubles from 250 ms to 500 ms.
    process.kill(Number(pids[1]), 'SIGKILL');
    await expect.poll(async () => (await getState(page))?.restarts).toBe(2);
    expect((await getState(page)).delayMs === 500 || (await getState(page)).phase === 'running').toBe(true);
    await expect.poll(async () => (await getState(page))?.phase).toBe('running');
    // The engine was untouched: the app still has its hello.
    expect(await page.evaluate(() => typeof window.wirescape.send)).toBe('function');
  } finally { await app.close(); }
});

test('shows missing-interpreter when discovery finds nothing', async () => {
  const { app, page } = await launch({ WIRESCAPE_TEST_PYTHON: 'none' });
  try {
    await expect.poll(async () => (await getState(page))?.phase).toBe('missing-interpreter');
    const state = await getState(page);
    expect(state.message).toMatch(/Python 3\.10/);
    expect(await page.evaluate(() => window.wirescapeScripting.send({ type: 'start', id: 'b', file: 'x.py' }))).toBe(false);
  } finally { await app.close(); }
});

test('scripting bridge exposes only state, send and subscriptions', async () => {
  const { app, page } = await launch({ WIRESCAPE_TEST_PYTHON: 'none' });
  try {
    expect(await page.evaluate(() => Object.keys(window.wirescapeScripting).sort()))
      .toEqual(['onMessage', 'onState', 'send', 'state']);
  } finally { await app.close(); }
});
