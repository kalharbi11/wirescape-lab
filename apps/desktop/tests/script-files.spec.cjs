// SPDX-License-Identifier: GPL-3.0-only
// SC5a: workspace script files through the real preload and main. Device-free stub engine.
const { test, expect } = require('../../studio/node_modules/@playwright/test');
const { _electron: electron } = require('../../studio/node_modules/playwright');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const main = path.resolve(__dirname, '../build/main.js');

test('workspace script files: list, read, atomic save, and every refusal', async () => {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'wirescape-script-files-'));
  for (const folder of ['user', 'session']) fs.mkdirSync(path.join(dir, folder));
  const scripts = path.join(dir, 'user', 'scripts');
  fs.mkdirSync(scripts);
  const stub = path.join(dir, 'engine.cjs'), wrapper = path.join(dir, 'app.cjs');
  fs.writeFileSync(stub, `const readline = require('node:readline');
const session = 'sf-' + process.pid;
const send = x => process.stdout.write(JSON.stringify({v:0,session,...x})+'\\n');
send({type:'hello',protocol:0,engine:{version:'test',sha:'fixture'},capabilities:[],
 catalogue:{modules:[]},audio:{state:'no-device',deviceId:null,deviceName:null,
 sampleRate:48000,bufferFrames:256,latencyMs:0,cpuPercent:0,dropouts:0},midi:{devices:[],activity:{}}});
readline.createInterface({input:process.stdin}).on('line',line=>{const c=JSON.parse(line);send({re:c.id,ok:true,gen:'0'});})
 .on('close',()=>process.exit(0));\n`);
  fs.writeFileSync(wrapper, `const {app}=require('electron');
app.setPath('userData',${JSON.stringify(path.join(dir, 'user'))});
app.setPath('sessionData',${JSON.stringify(path.join(dir, 'session'))});
require(${JSON.stringify(main)});\n`);
  // Fixtures on disk: one good file, one oversized, one outside symlink, one directory named *.py.
  fs.writeFileSync(path.join(scripts, 'b.py'), 'print("b")\n');
  fs.writeFileSync(path.join(scripts, 'huge.py'), 'x'.repeat(256 * 1024 + 1));
  fs.writeFileSync(path.join(scripts, 'notes.txt'), 'not a script');
  fs.writeFileSync(path.join(dir, 'outside.py'), 'secret');
  fs.symlinkSync(path.join(dir, 'outside.py'), path.join(scripts, 'link.py'));
  fs.mkdirSync(path.join(scripts, 'isdir.py'));
  const env = { ...process.env, WIRESCAPE_TEST_STUB: '1' }; delete env.ELECTRON_RUN_AS_NODE;
  let app;
  try {
    app = await electron.launch({ executablePath: require('electron'),
      args: ['--no-sandbox', wrapper, '--engine', stub, '--null-audio', '--settings', path.join(dir, 'settings.json')], env });
    const page = await app.firstWindow();
    await expect(page.locator('body')).toHaveAttribute('data-ready', 'true');
    const call = (fn, ...args) => page.evaluate(async ([f, a]) => {
      try { return { ok: true, value: await window.wirescapeScriptFiles[f](...a) }; }
      catch (e) { return { ok: false, message: String(e && e.message || e) }; }
    }, [fn, args]);

    // Round trip.
    expect(await call('save', 'a.py', 'print("a")\n')).toEqual({ ok: true, value: null });
    expect(await call('read', 'a.py')).toEqual({ ok: true, value: 'print("a")\n' });
    expect(await call('save', 'a.py', 'print("a2")\n')).toEqual({ ok: true, value: null });
    expect(await call('read', 'a.py')).toEqual({ ok: true, value: 'print("a2")\n' });
    const listed = await call('list');
    expect(listed.ok).toBe(true);
    expect(listed.value).toEqual(['a.py', 'b.py', 'huge.py']); // no txt, temp, symlink or directory
    // No leftover temp file after good saves.
    expect(fs.readdirSync(scripts).filter(n => n.endsWith('.tmp'))).toEqual([]);

    // Bad names are refused for every call, before any file access.
    const before = fs.readdirSync(scripts).sort();
    for (const bad of ['../x.py', 'a/b.py', 'a\\b.py', path.join(dir, 'outside.py'), '/etc/passwd.py',
      'x.txt', 'x.py.txt', 'x', '.hidden.py', '..py', 'a..b.py', '', 'C:x.py']) {
      for (const fn of ['read', 'save']) {
        const r = fn === 'read' ? await call('read', bad) : await call('save', bad, 'x');
        expect(r.ok, `${fn} ${JSON.stringify(bad)}`).toBe(false);
      }
    }
    expect((await call('read', 42)).ok).toBe(false);
    expect(fs.readdirSync(scripts).sort()).toEqual(before);
    expect(fs.existsSync(path.join(dir, 'x.py'))).toBe(false);

    // Oversized: on disk (main refuses to read) and in a save (refused, nothing written).
    expect((await call('read', 'huge.py')).ok).toBe(false);
    expect((await call('save', 'big.py', 'y'.repeat(256 * 1024 + 1))).ok).toBe(false);
    expect(fs.existsSync(path.join(scripts, 'big.py'))).toBe(false);
    expect((await call('save', 'edge.py', 'z'.repeat(256 * 1024))).ok).toBe(true);

    // Symlink out of the folder is not read, and not written through.
    expect((await call('read', 'link.py')).ok).toBe(false);
    expect((await call('save', 'link.py', 'overwritten')).ok).toBe(true);
    expect(fs.readFileSync(path.join(dir, 'outside.py'), 'utf8')).toBe('secret');
    expect(fs.lstatSync(path.join(scripts, 'link.py')).isSymbolicLink()).toBe(false);

    // A failed write (target is a directory) is reported and leaves no temp file.
    expect((await call('save', 'isdir.py', 'x')).ok).toBe(false);
    expect(fs.statSync(path.join(scripts, 'isdir.py')).isDirectory()).toBe(true);
    expect(fs.readdirSync(scripts).filter(n => n.endsWith('.tmp'))).toEqual([]);
    expect((await call('read', 'isdir.py')).ok).toBe(false);
    expect((await call('read', 'missing.py')).ok).toBe(false);

    // The bridge offers exactly these three calls.
    expect(await page.evaluate(() => Object.keys(window.wirescapeScriptFiles).sort())).toEqual(['list', 'read', 'save']);
  } finally { if (app) await app.close(); fs.rmSync(dir, { recursive: true, force: true }); }
});
