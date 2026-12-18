// SPDX-License-Identifier: GPL-3.0-only
/**
 * Shape LFO (`essentials.shape_lfo`) display maths. Pure, no DOM.
 * Mirrors `modules/shape_lfo/dsp.h` (the division table, `shape_value`, the
 * level snap and the 6-bit pattern packing of the `pat0..pat3` readouts).
 * Keep in step with it: the IDs, order and formulas are a contract.
 */

/** Division labels, slowest first (index = the `division` parameter value). Whole numbers are bars. */
export const DIVISION_LABELS: readonly string[] = [
  '16', '8', '4', '3', '2', '1', '1/2.', '1/2', '1/4.', '1/2T', '1/4',
  '1/8.', '1/4T', '1/8', '1/16.', '1/8T', '1/16', '1/16T', '1/32', '1/32T', '1/64',
];

/** Cycle length in beats per division (a bar is 4 beats). */
export const DIVISION_BEATS: readonly number[] = [
  64, 32, 16, 12, 8, 4, 3, 2, 1.5, 4 / 3, 1,
  0.75, 2 / 3, 0.5, 0.375, 1 / 3, 0.25, 1 / 6, 0.125, 1 / 12, 0.0625,
];

/** The `shape` parameter's values, in order. */
export const SHAPE_NAMES: readonly string[] = [
  'Sine', 'Triangle', 'Ramp up', 'Ramp down', 'Square', 'Random steps', 'Smooth random',
];
export const RANDOM_STEPS = 5;
export const SMOOTH_RANDOM = 6;
export const isRandomShape = (shape: number): boolean => shape === RANDOM_STEPS || shape === SMOOTH_RANDOM;

const clamp = (v: number, lo: number, hi: number) => (v < lo ? lo : v > hi ? hi : v);
const fract = (x: number) => x - Math.floor(x);

/**
 * `shape_value(shape, p, skew)` for the periodic shapes 0-4, in -1..1.
 * Shapes 5-6 depend on the pattern (see `patternValue`) and return 0 here.
 */
export function shapeValue(shape: number, p: number, skew: number): number {
  p = fract(Number.isFinite(p) ? p : 0);
  const k = Number.isFinite(skew) ? skew : 0.5;
  switch (Math.round(shape)) {
    case 0: return Math.sin(2 * Math.PI * p);
    case 1: {
      // Rises -1 -> 1 over [0, s), falls over [s, 1). s = 0 or 1 is a pure ramp.
      const s = clamp(k, 0, 1);
      if (p < s) return -1 + 2 * p / s;
      return 1 - 2 * (p - s) / (1 - s);
    }
    case 2: return 2 * p - 1;
    case 3: return 1 - 2 * p;
    case 4: return p < clamp(k, 0.01, 0.99) ? 1 : -1;
    default: return 0;
  }
}

/** `levels` n >= 2 snaps to n even levels across -1..1; 1 (Off) leaves the value continuous. */
export function snapLevel(v: number, levels: number): number {
  const n = Math.round(levels);
  if (!(n >= 2)) return v;
  return Math.round((v + 1) / 2 * (n - 1)) / (n - 1) * 2 - 1;
}

/** The S-curve Random's glide and Smooth random use. */
export const sCurve = (u: number): number => u * u * (3 - 2 * u);

/**
 * Shapes 5-6 at phase `p` from the (already snapped) step values.
 * 5 holds step k; 6 glides from step k to step k+1 (wrapping) across the step.
 */
export function patternValue(shape: number, p: number, values: readonly number[], steps: number): number {
  const n = clamp(Math.round(steps) || 1, 1, 16);
  const x = fract(p) * n;
  const k = Math.min(n - 1, Math.floor(x));
  const a = values[k] ?? 0;
  if (shape !== SMOOTH_RANDOM) return a;
  const b = values[(k + 1) % n] ?? 0;
  return a + (b - a) * sCurve(x - k);
}

/**
 * Decode the `pat0..pat3` readouts: slot 4j+i is the 6-bit `q` at bits 6i of
 * word j, and the value is `q / 63 * 2 - 1`. A missing or non-finite word reads as all zeros (q = 0).
 */
export function decodePattern(pat0: number, pat1: number, pat2: number, pat3: number): number[] {
  const out: number[] = [];
  for (const word of [pat0, pat1, pat2, pat3]) {
    const w = Number.isFinite(word) ? clamp(Math.round(word), 0, 0xFFFFFF) : 0;
    for (let i = 0; i < 4; i++) out.push(((w >> (6 * i)) & 63) / 63 * 2 - 1);
  }
  return out;
}

/** Inverse of `decodePattern` (tests and the mockup): values in -1..1, 16 slots. */
export function encodePattern(values: readonly number[]): [number, number, number, number] {
  const w: [number, number, number, number] = [0, 0, 0, 0];
  for (let s = 0; s < 16; s++) {
    const q = clamp(Math.round(((values[s] ?? 0) + 1) / 2 * 63), 0, 63);
    w[s >> 2] += q * 2 ** (6 * (s & 3));
  }
  return w;
}

/** A division index as the owner reads it: `1/4`, `1 bar`, `2 bars`. */
export function divisionLabel(division: number): string {
  const i = clamp(Math.round(Number.isFinite(division) ? division : 5), 0, DIVISION_LABELS.length - 1);
  const l = DIVISION_LABELS[i]!;
  if (l.includes('/')) return l;
  return l === '1' ? '1 bar' : `${l} bars`;
}

/** A cycle length: `0.50 s`, `32.0 s`, `3 min`, `2 min 8 s`, `1 h 4 min`. */
export function cycleTime(seconds: number): string {
  if (seconds < 59.95) return `${seconds.toFixed(seconds < 9.995 ? 2 : 1)} s`;
  const total = Math.round(seconds);
  const h = Math.floor(total / 3600), m = Math.floor(total / 60) % 60, s = total % 60;
  if (h) return m ? `${h} h ${m} min` : `${h} h`;
  return s ? `${m} min ${s} s` : `${m} min`;
}

/** A synced cycle after `slow` (2^slow times longer): whole bars when it comes out even, else `1/4T ÷8`. */
export function slowedDivisionLabel(division: number, slow: number): string {
  const longer = slowFactor(slow);
  if (longer === 1) return divisionLabel(division);
  const i = clamp(Math.round(Number.isFinite(division) ? division : 5), 0, DIVISION_BEATS.length - 1);
  const bars = DIVISION_BEATS[i]! * longer / 4;
  if (!Number.isInteger(bars)) return `${divisionLabel(division)} ÷${longer}`;
  return bars === 1 ? '1 bar' : `${bars} bars`;
}

/** How many times longer the `slow` parameter makes the cycle. */
export const slowFactor = (slow: number): number => 2 ** clamp(Math.round(Number.isFinite(slow) ? slow : 0), 0, 5);

/**
 * The display label: `1/4`, `1 bar`, `2 bars` when synced (with `· 0.50 s` once the
 * `cycle_s` readout arrives), `2.00 Hz` when free, with the time once a cycle takes over a second.
 */
export function rateLabel(o: { sync: number; division: number; rate: number; slow?: number; cycleS?: number | null }): string {
  const slow = o.slow ?? 0;
  if (o.sync >= 0.5) {
    const base = slowedDivisionLabel(o.division, slow);
    const c = o.cycleS;
    return typeof c === 'number' && Number.isFinite(c) && c > 0 ? `${base} · ${cycleTime(c)}` : base;
  }
  const r = (Number.isFinite(o.rate) && o.rate > 0 ? o.rate : 1) / slowFactor(slow);
  const hz = `${r < 0.1 ? Number(r.toPrecision(2)) : r.toFixed(2)} Hz`;
  return r < 0.995 ? `${hz} · ${cycleTime(1 / r)}` : hz;
}

/** A fixed pattern the shape-strip glyphs draw for 5 and 6. */
const GLYPH_STEPS = [0.15, -0.55, 0.85, -0.2];

/** SVG path data for a 20 x 12 glyph of one shape (x 1..19, y 1..11). */
export function glyphPath(shape: number): string {
  const x0 = 1, x1 = 19, cy = 6, A = 5;
  const X = (p: number) => +(x0 + p * (x1 - x0)).toFixed(2);
  const Y = (v: number) => +(cy - v * A).toFixed(2);
  if (shape === RANDOM_STEPS) {
    let d = '';
    GLYPH_STEPS.forEach((v, k) => {
      d += `${k ? 'L' : 'M'}${X(k / 4)} ${Y(v)}L${X((k + 1) / 4)} ${Y(v)}`;
    });
    return d;
  }
  const n = 36;
  if (shape === 4) return `M${X(0)} ${Y(1)}L${X(0.5)} ${Y(1)}L${X(0.5)} ${Y(-1)}L${X(1)} ${Y(-1)}`;
  if (shape === 2) return `M${X(0)} ${Y(-1)}L${X(1)} ${Y(1)}`;
  if (shape === 3) return `M${X(0)} ${Y(1)}L${X(1)} ${Y(-1)}`;
  if (shape === 1) return `M${X(0)} ${Y(-1)}L${X(0.5)} ${Y(1)}L${X(1)} ${Y(-1)}`;
  let d = '';
  for (let i = 0; i <= n; i++) {
    const p = i / n;
    const v = shape === SMOOTH_RANDOM ? patternValue(SMOOTH_RANDOM, p * (1 - 1e-9), GLYPH_STEPS, 4) : shapeValue(0, p, 0.5);
    d += `${i ? 'L' : 'M'}${X(p)} ${Y(v)}`;
  }
  return d;
}
