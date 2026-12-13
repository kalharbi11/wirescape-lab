// SPDX-License-Identifier: GPL-3.0-only
// Simulate one second of AudioWorklet render frames without opening an audio device.
import { expect, test } from '@playwright/test';

for (const rate of [44100, 48000, 96000, 192000]) {
  test(`worklet telemetry at ${rate} Hz never exceeds 30 reports per audio second`, async ({ page }) => {
    await page.goto('./');
    const result = await page.evaluate(async (sampleRate) => {
      const source = await (await fetch('./web/ws-processor.js')).text();
      const events: { kind: string }[] = [];
      const heap = new ArrayBuffer(65536);
      const bytes = new Uint8Array(heap);
      bytes.set([123, 125, 0], 256); // '{}': catalogue
      bytes.set([123, 125, 0], 512); // '{}': telemetry
      let Processor: any = null;
      class FakeInstance {
        exports = {
          memory: { buffer: heap },
          wsw_init: (_rate: number) => 1,
          wsw_catalogue: () => 256,
          wsw_render: (_frames: number) => 1024,
          wsw_right: () => 2048,
          wsw_telemetry: () => 512,
          wsw_peak: () => 0,
        };
      }
      class FakeWorklet {
        port = { postMessage: (message: { kind: string }) => { events.push(message); }, onmessage: null };
      }
      // Compile the exact served worklet with fake host globals in a test-only scope.
      const compile = new Function('sampleRate', 'currentTime', 'AudioWorkletProcessor',
        'registerProcessor', 'WebAssembly', source);
      compile(sampleRate, 0, FakeWorklet, (name: string, type: unknown) => {
        if (name !== 'wirescape-engine') throw new Error('unexpected worklet name');
        Processor = type;
      }, { Instance: FakeInstance, Module: { imports: () => [] } });
      if (!Processor) throw new Error('worklet was not registered');
      const processor = new Processor({ processorOptions: { module: {} } });
      const frames = 128;
      const rendered = Math.ceil(sampleRate / frames) * frames;
      for (let n = 0; n < rendered; n += frames) {
        if (!processor.process([], [[new Float32Array(frames), new Float32Array(frames)]])) {
          throw new Error('worklet stopped during simulated audio');
        }
      }
      return { ready: events.filter(e => e.kind === 'ready').length,
        count: events.filter(e => e.kind === 'telemetry').length };
    }, rate);
    expect(result.ready).toBe(1);
    expect(result.count).toBeGreaterThanOrEqual(25);
    expect(result.count).toBeLessThanOrEqual(30);
  });
}

// The CPU meter: time in process() over the rendered frames' real-time budget, one `load` message
// per ~0.5 s. The worklet gets a fake clock here, so the expected load is exact.
for (const clock of ['performance.now', 'whole-ms Date.now'] as const) {
  test(`worklet load meter reports render time over the block budget (${clock})`, async ({ page }) => {
    await page.goto('./');
    const loads = await page.evaluate(async (clock) => {
      const source = await (await fetch('./web/ws-processor.js')).text();
      const sampleRate = 48000, frames = 128, budgetMs = frames / sampleRate * 1000;
      // Whole-ms case: blocks start at random points within a millisecond (seeded), as on a real
      // audio thread, and the render takes 0.6 ms, so each reading is 0 or 1 ms.
      const renderMs = clock === 'performance.now' ? budgetMs / 4 : 0.6;
      let t = 1000.25, seed = 7;
      const random = () => ((seed = (seed * 1103515245 + 12345) % 2147483648) / 2147483648);
      const fakePerformance = clock === 'performance.now' ? { now: () => t } : undefined;
      const fakeDate = { now: () => Math.floor(t) };
      const events: { kind: string; cpu?: number }[] = [];
      const heap = new ArrayBuffer(65536);
      new Uint8Array(heap).set([123, 125, 0], 256);
      let Processor: any = null;
      class FakeInstance {
        exports = {
          memory: { buffer: heap }, wsw_init: () => 1, wsw_catalogue: () => 256, wsw_telemetry: () => 256,
          wsw_render: () => { t += renderMs; return 1024; }, wsw_right: () => 2048, wsw_peak: () => 0,
        };
      }
      class FakeWorklet { port = { postMessage: (m: { kind: string }) => { events.push(m); }, onmessage: null }; }
      new Function('sampleRate', 'currentTime', 'AudioWorkletProcessor', 'registerProcessor', 'WebAssembly',
        'performance', 'Date', source)(sampleRate, 0, FakeWorklet, (_: string, type: unknown) => { Processor = type; },
        { Instance: FakeInstance, Module: { imports: () => [] } }, fakePerformance, fakeDate);
      const processor = new Processor({ processorOptions: { module: {} } });
      for (let n = 0; n < sampleRate * 4; n += frames) {
        processor.process([], [[new Float32Array(frames), new Float32Array(frames)]]);
        t += budgetMs - renderMs + (clock === 'performance.now' ? 0 : random() - 0.5);
      }
      return { expected: renderMs / budgetMs * 100, cpu: events.filter(e => e.kind === 'load').map(e => e.cpu!) };
    }, clock);
    expect(loads.cpu.length).toBe(7); // 4 s of audio, one report per 0.5 s window of whole blocks
    if (clock === 'performance.now') for (const cpu of loads.cpu) expect(cpu).toBeCloseTo(loads.expected, 6);
    else {
      const mean = loads.cpu.reduce((a, b) => a + b, 0) / loads.cpu.length;
      expect(Math.abs(mean - loads.expected)).toBeLessThan(2);
      for (const cpu of loads.cpu) expect(Math.abs(cpu - loads.expected)).toBeLessThan(6);
    }
  });
}
