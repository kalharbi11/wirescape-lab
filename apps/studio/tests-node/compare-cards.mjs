// SPDX-License-Identifier: GPL-3.0-only
// Compare two directories of card PNGs and DOM/style snapshots (.json) byte for byte. Exit 1 on any difference.
// A136: a file present only in the second (head) directory is allowed when its card belongs to a module ID that
// is in head's catalogue-ids.txt and not in base's (a newly promoted module). Everything else stays strict:
// a base-only file, a head-only file of an existing ID, any byte difference, a missing manifest.
import { existsSync, readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';

const [a, b] = process.argv.slice(2);
if (!a || !b) { console.error('usage: compare-cards.mjs <base-dir> <head-dir>'); process.exit(2); }
const files = d => readdirSync(d, { recursive: true }).filter(f => f.endsWith('.png') || f.endsWith('.json')).sort();
const ids = d => {
  const manifest = join(d, 'catalogue-ids.txt');
  if (!existsSync(manifest)) { console.log(`NO MANIFEST ${manifest}`); process.exit(1); }
  return new Set(readFileSync(manifest, 'utf8').split('\n').filter(Boolean));
};
// <theme>/<module id>.png|json
const cardId = f => f.slice(f.lastIndexOf('/') + 1).replace(/\.(png|json)$/, '');
const baseIds = ids(a), headIds = ids(b);
const newIds = [...headIds].filter(id => !baseIds.has(id)).sort();
const fa = files(a), fb = files(b);
let diff = 0;
for (const f of new Set([...fa, ...fb])) {
  const pa = join(a, f), pb = join(b, f);
  if (!fa.includes(f) || !fb.includes(f)) {
    if (!fa.includes(f) && newIds.includes(cardId(f))) { console.log(`NEW ${f}`); continue; }
    console.log(`MISSING ${f}`); diff++; continue;
  }
  if (!readFileSync(pa).equals(readFileSync(pb))) { console.log(`DIFF ${f}`); diff++; }
}
if (newIds.length) console.log(`new IDs: ${newIds.join(', ')}`);
console.log(`${new Set([...fa, ...fb]).size} files compared, ${diff} differences`);
process.exit(diff ? 1 : 0);
