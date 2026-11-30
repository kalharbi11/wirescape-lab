// SPDX-License-Identifier: GPL-3.0-only
// P0: memory and rAF frame time with N live sandboxed stand-in iframes over a 200-module Studio patch.
// FakeEngine, no audio/MIDI devices. The iframes are a stand-in, not the P3 panel runtime.
'use strict';
const { spawn, execFileSync } = require('node:child_process');
const { mkdirSync, writeFileSync, readFileSync } = require('node:fs');
const path = require('node:path');
const os = require('node:os');
const ROOT = path.resolve(__dirname, '../..');
const OUT = path.join(ROOT, 'facts/app/panel_frames/linux-x64.json');
const COUNTS = [0, 1, 8, 32];
const WINDOW_MS = 10000;
const pause = ms => new Promise(resolve => setTimeout(resolve, ms));

const quant = (sorted, p) => sorted.length ? sorted[Math.ceil(sorted.length * p / 100) - 1] : null;
function summary(values) {
  const v = values.slice().sort((a, b) => a - b);
  return { frames: v.length, p50_ms: quant(v, 50), p95_ms: quant(v, 95), max_ms: v.at(-1) ?? null };
}
// Per-frame heap: (heap with N frames - heap at N=0) / N, in bytes; null when N is 0.
function perFrameBytes(heapN, heap0, n) {
  return n > 0 ? Math.round((heapN - heap0) / n) : null;
}

const STAND_IN = '<canvas id=c width=200 height=150></canvas><script>' +
  'const x=document.getElementById("c").getContext("2d");let i=0;' +
  '(function f(){x.fillStyle="#222";x.fillRect(0,0,200,150);x.fillStyle="#6c6";' +
  'x.fillRect(i++%180,60,20,20);requestAnimationFrame(f);})();<\/script>';

function patch(n) {
  const modules = [], positions = {};
  for (let id = 1; id <= n; id++) {
    modules.push({ id, module: id === 1 ? 'essentials.vco' : 'essentials.vcf' });
    positions[id] = id === 1 ? [80, 80] : id === 2 ? [430, 80] :
      [80 + ((id - 3) % 12) * 300, 700 + Math.floor((id - 3) / 12) * 310];
  }
  return { format: 'wirescape.native.patch', version: 2, modules, connections: [],
    ui: { positions, labels: {}, view: { x: 0, y: 0, zoom: 1 } } };
}

const NUM = v => typeof v === 'number' && Number.isFinite(v);
const numOrUnmeasured = v => NUM(v) || v === 'unmeasured';
// Returns a list of problems; empty means the file is valid.
function checkResult(doc) {
  const bad = [];
  if (typeof doc.spdx !== 'string' || !doc.spdx) bad.push('SPDX missing');
  if (typeof doc.commit !== 'string' || !doc.commit) bad.push('commit missing');
  if (typeof doc.date_et !== 'string' || !/^\d{4}-\d{2}-\d{2}$/.test(doc.date_et)) bad.push('date_et missing');
  if (!doc.machine || typeof doc.machine !== 'object') bad.push('machine missing');
  const rows = Array.isArray(doc.results) ? doc.results : [];
  for (const n of COUNTS) {
    const r = rows.find(x => x.frames === n);
    if (!r) { bad.push(`row N=${n} missing`); continue; }
    for (const k of ['heap_bytes', 'heap_per_frame_bytes', 'raf_p50_ms', 'raf_p95_ms', 'raf_max_ms'])
      if (!numOrUnmeasured(r[k])) bad.push(`N=${n} ${k} neither numeric nor unmeasured`);
  }
  for (const p of ['windows-x64', 'linux-arm64']) if (doc.other_platforms?.[p] !== 'unmeasured') bad.push(`${p} must read unmeasured`);
  return bad;
}

async function measure(browser, n) {
  const context = await browser.newContext({ viewport: { width: 1920, height: 1080 } });
  const page = await context.newPage();
  await page.goto('http://127.0.0.1:4173');
  await page.waitForFunction(() => document.body.dataset.ready === 'true');
  await page.evaluate(p => { window.__wirescapeTest.clearAutosave(); window.__wirescapeTest.load(p, 'P0'); }, patch(200));
  await page.evaluate(({ count, html }) => {
    for (let i = 0; i < count; i++) {
      const f = document.createElement('iframe');
      f.setAttribute('sandbox', 'allow-scripts');
      f.srcdoc = html;
      f.style.cssText = `position:fixed;left:${(i % 8) * 220}px;top:${Math.floor(i / 8) * 170}px;width:200px;height:150px;border:0;z-index:99`;
      document.body.appendChild(f);
    }
  }, { count: n, html: STAND_IN });
  await pause(1500);
  const cdp = await context.newCDPSession(page);
  await cdp.send('HeapProfiler.collectGarbage');
  const metrics = await cdp.send('Performance.getMetrics');
  const heap = metrics.metrics.find(m => m.name === 'JSHeapUsedSize')?.value;
  await page.evaluate(() => {
    const t = []; let prev = 0, on = true;
    const tick = ts => { if (!on) return; if (prev) t.push(ts - prev); prev = ts; requestAnimationFrame(tick); };
    window.__raf = { stop: () => { on = false; return t; } };
    requestAnimationFrame(tick);
  });
  await pause(WINDOW_MS);
  const s = summary(await page.evaluate(() => window.__raf.stop()));
  await context.close();
  return { frames: n, heap_bytes: heap ?? 'unmeasured', raf_frames: s.frames,
    raf_p50_ms: s.p50_ms, raf_p95_ms: s.p95_ms, raf_max_ms: s.max_ms };
}

async function main() {
  const { chromium } = require('../../apps/studio/node_modules/playwright');
  const browser_path = process.env.WIRESCAPE_CHROMIUM || '/opt/pw-browsers/chromium';
  const server = spawn(process.execPath, [path.join(ROOT, 'apps/studio/node_modules/vite/bin/vite.js'),
    'preview', '--host', '127.0.0.1'], { cwd: path.join(ROOT, 'apps/studio'), stdio: 'ignore' });
  let browser;
  try {
    let ready = false;
    for (let i = 0; i < 80 && !ready; i++) {
      try { ready = (await fetch('http://127.0.0.1:4173')).ok; } catch (_) {}
      if (!ready) await pause(250);
    }
    if (!ready) throw new Error('Vite preview not available on localhost:4173');
    browser = await chromium.launch({ executablePath: browser_path, headless: true, args: ['--no-sandbox'] });
    const rows = [];
    for (const n of COUNTS) {
      rows.push(await measure(browser, n));
    }
    const h0 = rows[0].heap_bytes;
    for (const r of rows) r.heap_per_frame_bytes = r.frames && NUM(h0) && NUM(r.heap_bytes)
      ? perFrameBytes(r.heap_bytes, h0, r.frames) : 'unmeasured';
    const doc = {
      spdx: 'GPL-3.0-only',
      commit: execFileSync('git', ['rev-parse', 'HEAD'], { cwd: ROOT, encoding: 'utf8' }).trim(),
      date_et: new Intl.DateTimeFormat('en-CA', { timeZone: 'America/New_York' }).format(new Date()),
      machine: { os: `${os.platform()} ${os.release()}`, arch: os.arch(), cpu: os.cpus()[0]?.model,
        chromium: browser.version(), audio_devices: 'not accessed' },
      method: `Studio preview + FakeEngine, 200-module patch; N sandbox="allow-scripts" srcdoc iframes (one canvas redrawn per rAF); JS heap = CDP Performance.getMetrics JSHeapUsedSize after GC (main frame target only); rAF intervals over ${WINDOW_MS / 1000} s`,
      caveats: ['Stand-in iframes, not the P3 panel runtime.', 'Hosted-runner timings are diagnostics.',
        'JSHeapUsedSize counts the main frame; out-of-process iframe cost is not included.'],
      results: rows,
      other_platforms: { 'windows-x64': 'unmeasured', 'linux-arm64': 'unmeasured' },
    };
    const bad = checkResult(doc, JSON.stringify(doc));
    if (bad.length) throw new Error('result invalid: ' + bad.join('; '));
    mkdirSync(path.dirname(OUT), { recursive: true });
    writeFileSync(OUT, JSON.stringify(doc, null, 2) + '\n');
    console.log(OUT);
  } finally { if (browser) await browser.close(); server.kill('SIGTERM'); }
}
module.exports = { quant, summary, perFrameBytes, checkResult, patch, COUNTS, OUT };
if (require.main === module) main().catch(e => { console.error(e); process.exitCode = 1; });
