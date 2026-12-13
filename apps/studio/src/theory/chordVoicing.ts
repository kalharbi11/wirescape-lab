// SPDX-License-Identifier: GPL-3.0-only
/**
 * Chord (`essentials.chord`) note building, mirrored from `modules/chord/dsp.h` `note_on`
 * step by step (chord-ui). Pure: no DOM, no engine. Keep both sides in step.
 *
 * Mode 0 Shifts: the key plus each enabled shift. Mode 1 Chords: `c[key % 12]` picks a
 * QUALITIES entry (0 = single note). Mode 2 Scale: the key snaps into the scale and the
 * chord stacks every second scale note. Modes 1 and 2 then invert, voice and shift octaves.
 */
import { PC_NAMES, QUALITIES, PICKER_GROUPS, chordName, scaleStack, snapKey, type Quality, type ScaleCtx } from '../groove/chords';
import { SCALE_MASKS } from './scales';

/** The Chord parameters this file reads, by id. */
export interface ChordParams {
  mode: number;
  /** c0..c11: 0 single note, 1..15 QUALITIES index + 1. */
  c: readonly number[];
  inversion: number; voicing: number; octave: number;
  key: number; scale: number; size: number;
  /** enable1..4 and shift1..4 (mode 0). */
  shifts: readonly { on: boolean; st: number }[];
}

export const MODE_SHIFTS = 0, MODE_CHORDS = 1, MODE_SCALE = 2;
export const VOICINGS = ['Close', 'Drop2', 'Spread', 'Open'] as const;
/** Quantizer's scale list without Custom: the Chord `scale` parameter range 0..12. */
export const CHORD_SCALES = 13;

const pc = (k: number): number => ((k % 12) + 12) % 12;
const asc = (a: number, b: number): number => a - b;
const clampInt = (v: number, lo: number, hi: number): number => Math.min(hi, Math.max(lo, Math.round(v)));

/** Read the parameters through a getter (PaneContext.getValue), clamped the way the DSP clamps them. */
export function readParams(get: (id: string) => number): ChordParams {
  return {
    mode: clampInt(get('mode'), 0, 2),
    c: Array.from({ length: 12 }, (_, i) => clampInt(get(`c${i}`), 0, 15)),
    inversion: clampInt(get('inversion'), 0, 3),
    voicing: clampInt(get('voicing'), 0, 3),
    octave: clampInt(get('octave'), -2, 2),
    key: clampInt(get('key'), 0, 11),
    scale: clampInt(get('scale'), 0, 12),
    size: clampInt(get('size'), 0, 1),
    shifts: [1, 2, 3, 4].map(i => ({ on: get(`enable${i}`) >= 0.5, st: clampInt(get(`shift${i}`), -24, 24) })),
  };
}

/** The scale as chords.ts holds it: the key and the intervals of SCALE_MASKS[scale]. */
export function scaleCtx(key: number, scale: number): ScaleCtx {
  const mask = SCALE_MASKS[clampInt(scale, 0, 12)]!;
  const intervals: number[] = [];
  for (let k = 0; k < 12; k++) if ((mask >> k) & 1) intervals.push(k);
  return { root: pc(key), intervals };
}

/** QUALITIES entry for a `c` value 1..15, or undefined for 0 (single note). */
export const qualityOf = (q: number) => (q >= 1 && q <= QUALITIES.length ? QUALITIES[q - 1] : undefined);
/** The `c` value (1..15) of a quality id. */
export const qualityValue = (id: Quality): number => QUALITIES.findIndex(q => q[0] === id) + 1;
/** Picker groups as `c` values, plus the single-note option (0). */
export const PICKER: readonly (readonly [string, readonly number[]])[] =
  PICKER_GROUPS.map(([name, ids]) => [name, ids.map(qualityValue)] as const);

/** Step 1 (modes 1 and 2): the chord root and its offsets, ascending. `q` overrides `c[key % 12]` (a readout). */
export function chordOffsets(key: number, p: ChordParams, q?: number): { root: number; offs: number[]; quality: number } {
  if (p.mode === MODE_SCALE) {
    const s = scaleCtx(p.key, p.scale);
    const root = snapKey(key, s);
    return { root, offs: scaleStack(root, p.size ? 4 : 3, s).map(k => k - root), quality: 0 };
  }
  const quality = q ?? p.c[pc(key)] ?? 0;
  const entry = qualityOf(quality);
  return { root: key, offs: entry ? [...entry[2]] : [0], quality: entry ? quality : 0 };
}

/** Steps 2 and 3: inversion (capped at n - 1), then voicing, on a sorted copy. */
export function voice(offsIn: readonly number[], inversion: number, voicing: number): number[] {
  const offs = [...offsIn].sort(asc);
  const n = offs.length;
  for (let i = 0; i < Math.min(inversion, n - 1); i++) {
    offs[0]! += 12;
    offs.sort(asc);
  }
  if (voicing === 1) { if (n >= 3) offs[n - 2]! -= 12; }
  else if (voicing === 2) offs[0]! -= 12;
  else if (voicing === 3) { if (n > 1) offs[1]! += 12; if (n > 3) offs[3]! += 12; }
  return offs.sort(asc);
}

/**
 * The keys Chord plays for an incoming `key` (steps 1-4), in the order the DSP emits them.
 * Mode 0 keeps the key first, then each enabled shift. Keys outside 0..127 are dropped.
 */
export function chordKeys(key: number, p: ChordParams, q?: number): { root: number; keys: number[]; quality: number } {
  if (p.mode === MODE_SHIFTS) {
    const keys = [key];
    for (const s of p.shifts) if (s.on && key + s.st >= 0 && key + s.st <= 127) keys.push(key + s.st);
    return { root: key, keys, quality: 0 };
  }
  const { root, offs, quality } = chordOffsets(key, p, q);
  const keys = voice(offs, p.inversion, p.voicing).map(o => root + o + 12 * p.octave).filter(k => k >= 0 && k <= 127);
  return { root, keys, quality };
}

const ROMAN = ['I', 'II', 'III', 'IV', 'V', 'VI', 'VII', 'VIII', 'IX', 'X', 'XI', 'XII'];
/** Roman numeral of a scale chord on `root` (`ii`, `V7`, `vii°`, `viiø7`), or undefined off the scale or in Chromatic. */
export function numeral(root: number, offs: readonly number[], p: ChordParams): string | undefined {
  const s = scaleCtx(p.key, p.scale);
  if (p.scale === 0 || offs.length < 3) return undefined;
  const degree = s.intervals.indexOf(pc(root - s.root));
  if (degree < 0) return undefined;
  const [, third, fifth, seventh] = offs;
  const minor = third === 3;
  let r = minor ? ROMAN[degree]!.toLowerCase() : ROMAN[degree]!;
  const dim = minor && fifth === 6, aug = !minor && fifth === 8;
  if (seventh === undefined) return r + (dim ? '°' : aug ? '+' : '');
  if (dim) return r + (seventh === 10 ? 'ø7' : seventh === 9 ? '°7' : '°' + seventh);
  if (aug) r += '+';
  return r + (seventh === 11 ? 'maj7' : '7');
}

/** A note name with its octave (`F♯3`); middle C = C4 = 60. */
export const noteName = (k: number): string => `${PC_NAMES[pc(k)]}${Math.floor(k / 12) - 1}`;

export interface ChordLabel {
  /** Chord symbol (`Dm7`, `G7/B`, `F`), or the note name for a single note. */
  name: string;
  /** Mode 2: the Roman numeral of the chord in the key. */
  numeral?: string;
  /** The keys that sound, low to high. */
  keys: number[];
}

/**
 * Name and notes of a chord from Chord's readouts (`root`, `quality`) and the parameters.
 * `root` is the incoming key in modes 0 and 1 and the snapped root in mode 2 (snapping it again is a no-op).
 */
export function chordLabel(root: number, p: ChordParams, quality?: number): ChordLabel {
  const played = chordKeys(root, p, p.mode === MODE_CHORDS ? quality : undefined);
  const keys = [...played.keys].sort(asc);
  const r = played.root;
  const bass = keys.length ? pc(keys[0]!) : pc(r);
  const slash = bass !== pc(r) ? `/${PC_NAMES[bass]}` : '';
  let name: string;
  if (p.mode === MODE_CHORDS) {
    const entry = qualityOf(played.quality);
    name = entry ? PC_NAMES[pc(r)] + entry[1] + slash : PC_NAMES[pc(r)]!;
  } else {
    name = (keys.length > 1 ? chordName(keys, r) : null) ?? PC_NAMES[pc(r)]! + (keys.length > 1 ? `(${keys.length})` + slash : '');
  }
  if (p.mode !== MODE_SCALE) return { name, keys };
  const n = numeral(r, chordOffsets(r, p).offs, p);
  return n ? { name, numeral: n, keys } : { name, keys };
}

/** The `c` value whose intervals equal `offs` exactly, or 0 when none does. */
export function qualityFor(offs: readonly number[]): number {
  const want = offs.join();
  return QUALITIES.findIndex(q => q[2].join() === want) + 1;
}

/**
 * Fill: c0..c11 from a key and scale. Each in-scale pitch class gets its diatonic triad
 * (sevenths when `sevenths`), named by its quality; out-of-scale classes and stacks no quality
 * names get 0.
 */
export function fillChords(key: number, scale: number, sevenths: boolean): number[] {
  const s = scaleCtx(key, scale);
  return Array.from({ length: 12 }, (_, p) => {
    if (!s.intervals.includes(pc(p - s.root))) return 0;
    const root = 60 + p;
    return qualityFor(scaleStack(root, sevenths ? 4 : 3, s).map(k => k - root));
  });
}

/** The chord a pitch class makes in the current mode (for the key chips). `inScale` is false off the scale in mode 2. */
export function chipLabel(pcIn: number, p: ChordParams): { name: string; inScale: boolean; single: boolean } {
  const key = 60 + pcIn;
  if (p.mode === MODE_SCALE) {
    const s = scaleCtx(p.key, p.scale);
    const inScale = s.intervals.includes(pc(key - s.root));
    const root = snapKey(key, s);
    const stack = scaleStack(root, p.size ? 4 : 3, s);
    return { name: chordName(stack, root) ?? PC_NAMES[pc(root)]!, inScale, single: false };
  }
  if (p.mode === MODE_CHORDS) {
    const entry = qualityOf(p.c[pcIn] ?? 0);
    return { name: PC_NAMES[pcIn] + (entry ? entry[1] : ''), inScale: true, single: !entry };
  }
  const keys = chordKeys(key, p).keys.sort(asc);
  return { name: (keys.length > 1 ? chordName(keys, key) : null) ?? PC_NAMES[pcIn]!, inScale: true, single: keys.length < 2 };
}

const INTERVALS = ['P1', 'm2', 'M2', 'm3', 'M3', 'P4', 'TT', 'P5', 'm6', 'M6', 'm7', 'M7', '8va',
  'm9', 'M9', 'm10', 'M10', 'P11', 'A11', 'P12', 'm13', 'M13', 'm14', 'M14', '15ma'];
/** Shift label: `+4 M3`, `+7 P5`, `+12 8va`, `−12 8vb`, `−24 15mb`. */
export function intervalLabel(st: number): string {
  const a = Math.min(24, Math.abs(Math.round(st)));
  if (st === 0) return '0 P1';
  let name = INTERVALS[a]!;
  if (st < 0 && a === 12) name = '8vb';
  if (st < 0 && a === 24) name = '15mb';
  return `${st < 0 ? '−' : '+'}${a} ${name}`;
}
