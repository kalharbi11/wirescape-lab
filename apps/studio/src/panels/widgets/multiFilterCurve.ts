// SPDX-License-Identifier: GPL-3.0-only
/** Q of the Multi Filter's resonant stage (app/modules/multi_filter/dsp.h, `control`). */
export const multiFilterQ = (res: number, slope: number) => {
  const open = slope ? 2 * Math.sin(Math.PI / 8) : Math.SQRT2;
  return 1 / (open * Math.pow(0.04 / open, res));
};

/** The Multi Filter's response in dB: a resonant stage, plus a flat second stage at 24 dB. Drive is not drawn. */
export function multiFilterResp(f: number, fc: number, res: number, mode: number, slope: number): number {
  const x = f / fc, k = 1 / multiFilterQ(res, slope), flat = 2 * Math.cos(Math.PI / 8);
  const stage = (d: number, band: number) =>
    (mode === 0 ? 1 : mode === 1 ? band * x : x * x) / Math.hypot(1 - x * x, d * x);
  const open = 1 / multiFilterQ(0, slope);
  const m = stage(k, k * Math.pow(k / open, -0.4)) * (slope ? stage(flat, flat) : 1);
  return 20 * Math.log10(m + 1e-9);
}
