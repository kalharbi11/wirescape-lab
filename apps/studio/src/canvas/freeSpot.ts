// SPDX-License-Identifier: GPL-3.0-only
export interface Rect { x: number; y: number; w: number; h: number }

const overlaps = (a: Rect, b: Rect, gap: number): boolean =>
  a.x < b.x + b.w + gap && b.x < a.x + a.w + gap && a.y < b.y + b.h + gap && b.y < a.y + a.h + gap;

/**
 * Nearest position to `want` where a card of that size clears every occupied rect by `gap`.
 * Searches outward in square rings of grid steps; ties go to the spot nearest the wanted point.
 * Spots inside `bounds` (when given) are preferred over nearer spots outside it.
 */
export function findFreeSpot(want: Rect, occupied: Rect[], gap = 24, bounds?: Rect, rings = 40): { x: number; y: number } {
  const free = (r: Rect) => !occupied.some(o => overlaps(r, o, gap));
  if (free(want)) return { x: want.x, y: want.y };
  const step = 40;
  const inside = (r: Rect) => !bounds || (r.x >= bounds.x && r.y >= bounds.y
    && r.x + r.w <= bounds.x + bounds.w && r.y + r.h <= bounds.y + bounds.h);
  let fallback: { x: number; y: number } | null = null;
  for (let k = 1; k <= rings; k++) {
    let best: { x: number; y: number; d: number } | null = null;
    let bestOut: { x: number; y: number; d: number } | null = null;
    for (let i = -k; i <= k; i++) for (let j = -k; j <= k; j++) {
      if (Math.max(Math.abs(i), Math.abs(j)) !== k) continue;
      const r = { x: want.x + i * step, y: want.y + j * step, w: want.w, h: want.h };
      if (!free(r)) continue;
      const d = i * i + j * j;
      if (inside(r)) { if (!best || d < best.d) best = { x: r.x, y: r.y, d }; }
      else if (!bestOut || d < bestOut.d) bestOut = { x: r.x, y: r.y, d };
    }
    if (best) return best;
    if (bestOut && !fallback) fallback = bestOut;
    // Keep looking a few rings further for an in-view spot, then settle for the nearest.
    if (fallback && k >= 12) return fallback;
  }
  return fallback ?? { x: want.x, y: want.y };
}
