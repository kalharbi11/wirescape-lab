// SPDX-License-Identifier: GPL-3.0-only
/** Sound Field (`essentials.sound_field`): geometry, packed readouts and labels. No DOM here. */

export const CLOUDS = 4;
export const TILES = 7;
/** Tile size in field units (the field is drawn 3:2). */
export const TILE_W = 0.3;
export const TILE_H = 0.26;
/** Below this many px the resize grip stays clear of the cloud's handle. */
const GRIP_MIN = 28;

export const clamp = (v: number, lo: number, hi: number) => (v < lo ? lo : v > hi ? hi : v);
export const round4 = (v: number) => Math.round(v * 1e4) / 1e4;

/** Where the grip sits for a cloud of radius `r` px: on the ring, but never under the handle. */
export const gripDistance = (r: number) => (r ** 4 + GRIP_MIN ** 4) ** 0.25;
/** The radius whose grip sits at `d` px. */
export const gripRadius = (d: number) => (d <= GRIP_MIN ? 0 : (d ** 4 - GRIP_MIN ** 4) ** 0.25);

/** One packed readout: `x | y << 11 | extra << 22`; null when the value is not a whole 24-bit number. */
export function unpack(v: unknown): { x: number; y: number; extra: number } | null {
  if (typeof v !== 'number' || !Number.isInteger(v) || v < 0 || v > 0xffffff) return null;
  return { x: (v & 2047) / 2047, y: ((v >> 11) & 2047) / 2047, extra: (v >> 22) & 3 };
}

/** Two-digit hex values to 0..1; null when malformed. */
export function decodePeaks(hex: unknown): number[] | null {
  if (typeof hex !== 'string' || hex.length < 2 || hex.length % 2 || !/^[0-9a-f]+$/i.test(hex)) return null;
  return Array.from({ length: hex.length / 2 }, (_, i) => parseInt(hex.slice(i * 2, i * 2 + 2), 16) / 255);
}

export interface Recording { name: string; peaks: number[] | null }
export function readRecordings(v: unknown): Recording[] {
  if (!Array.isArray(v)) return [];
  return v.map((r, i) => ({
    name: typeof r?.name === 'string' && r.name ? r.name : `Recording ${i + 1}`,
    peaks: decodePeaks(r?.peaks),
  }));
}

const short = (v: number, d: number) => String(Number(v.toFixed(d)));

/** The strip's controls, in order, with their plain-language values. */
export const CONTROLS: { key: string; label: string; text: (v: number) => string; snap?: number }[] = [
  { key: 'reach', label: 'Reach', text: v => `${short(v * 100, v < 0.1 ? 1 : 0)}%` },
  { key: 'size', label: 'Size', text: v => (v < 0.9995 ? `${Math.round(v * 1000)} ms` : `${short(v, 1)} s`) },
  { key: 'density', label: 'Density', text: v => (v < 1 ? 'gaps' : `${short(v, v < 10 ? 1 : 0)} at once`) },
  { key: 'pitch', label: 'Pitch', text: v => `${v >= 0.05 ? '+' : ''}${short(v, 1).replace(/^-0$/, '0')} st`, snap: 1 },
  { key: 'spread', label: 'Spread', text: v => `${Math.round(v * 100)}%` },
  { key: 'level', label: 'Level', text: v => (v <= 0 ? 'off' : `${Math.max(1, Math.round(v * 100))}%`) },
];
