// SPDX-License-Identifier: GPL-3.0-only
// Mirrors modules/quantizer/dsp.h `tables` and the Quantizer `scale` enum. Keep in step with it.
export const SCALE_NAMES = ['Chromatic', 'Major', 'Natural minor', 'Harmonic minor', 'Dorian', 'Phrygian',
  'Lydian', 'Mixolydian', 'Locrian', 'Major pent.', 'Minor pent.', 'Blues', 'Whole tone', 'Custom'] as const;
const bits = (...s: number[]) => s.reduce((m, k) => m | (1 << k), 0);
export const SCALE_MASKS: readonly number[] = [
  0xFFF, bits(0,2,4,5,7,9,11), bits(0,2,3,5,7,8,10), bits(0,2,3,5,7,8,11), bits(0,2,3,5,7,9,10),
  bits(0,1,3,5,7,8,10), bits(0,2,4,6,7,9,11), bits(0,2,4,5,7,9,10), bits(0,1,3,5,6,8,10),
  bits(0,2,4,7,9), bits(0,3,5,7,10), bits(0,3,5,6,7,10), bits(0,2,4,6,8,10)];
export const CUSTOM = 13;
/** Absolute pitch-class mask (bit p = pitch class p, C = 0) for a scale rotated to `root`. */
export function absMask(scale: number, root: number, custom = 0): number {
  if (scale === CUSTOM) return custom || 0xFFF;
  let m = 0;
  for (let p = 0; p < 12; p++) if ((SCALE_MASKS[scale] >> ((p - root + 12) % 12)) & 1) m |= 1 << p;
  return m;
}
