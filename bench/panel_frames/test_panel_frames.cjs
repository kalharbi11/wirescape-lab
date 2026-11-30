// SPDX-License-Identifier: GPL-3.0-only
// Helper and checker tests; no browser, network or audio devices.
'use strict';
const assert = require('node:assert/strict');
const { readFileSync, existsSync } = require('node:fs');
const { quant, summary, perFrameBytes, checkResult, patch, OUT } = require('./panel_frames.cjs');

assert.equal(quant([], 50), null);
assert.equal(quant([1, 2, 3, 4], 50), 2);
assert.equal(quant([1, 2, 3, 4], 95), 4);
assert.deepEqual(summary([30, 10, 20, 40]), { frames: 4, p50_ms: 20, p95_ms: 40, max_ms: 40 });
assert.deepEqual(summary([]), { frames: 0, p50_ms: null, p95_ms: null, max_ms: null });
assert.equal(perFrameBytes(1800, 1000, 8), 100);
assert.equal(perFrameBytes(1000, 1000, 0), null);
assert.equal(patch(200).modules.length, 200);

const good = () => ({
  spdx: 'GPL-3.0-only', commit: 'abc1234', date_et: '2026-11-30', machine: { cpu: 'x' },
  results: [0, 1, 8, 32].map(n => ({ frames: n, heap_bytes: 'unmeasured', heap_per_frame_bytes: 'unmeasured',
    raf_p50_ms: 16.7, raf_p95_ms: 17, raf_max_ms: 20 })),
  other_platforms: { 'windows-x64': 'unmeasured', 'linux-arm64': 'unmeasured' },
});
assert.deepEqual(checkResult(good()), []);
let d = good(); delete d.commit; assert.ok(checkResult(d).length);
d = good(); d.results.pop(); assert.ok(checkResult(d).some(m => m.includes('N=32')));
d = good(); d.results[1].raf_p50_ms = 'fast'; assert.ok(checkResult(d).length);
d = good(); d.other_platforms['windows-x64'] = 5; assert.ok(checkResult(d).length);
d = good(); delete d.spdx; assert.ok(checkResult(d).length);

assert.ok(existsSync(OUT), 'committed result file missing: ' + OUT);
const text = readFileSync(OUT, 'utf8');
assert.deepEqual(checkResult(JSON.parse(text)), []);
console.log('panel_frames tests ok');
