// SPDX-License-Identifier: GPL-3.0-only
// Compare two directories of card PNGs and DOM/style snapshots (.json) byte for byte. Exit 1 on any difference.
import { readdirSync, readFileSync, statSync } from 'node:fs';
import { join } from 'node:path';

const [a, b] = process.argv.slice(2);
if (!a || !b) { console.error('usage: compare-cards.mjs <base-dir> <head-dir>'); process.exit(2); }
const files = d => readdirSync(d, { recursive: true }).filter(f => f.endsWith('.png') || f.endsWith('.json')).sort();
const fa = files(a), fb = files(b);
let diff = 0;
for (const f of new Set([...fa, ...fb])) {
  const pa = join(a, f), pb = join(b, f);
  if (!fa.includes(f) || !fb.includes(f)) { console.log(`MISSING ${f}`); diff++; continue; }
  if (!readFileSync(pa).equals(readFileSync(pb))) { console.log(`DIFF ${f}`); diff++; }
}
console.log(`${new Set([...fa, ...fb]).size} files compared, ${diff} differences`);
process.exit(diff ? 1 : 0);
