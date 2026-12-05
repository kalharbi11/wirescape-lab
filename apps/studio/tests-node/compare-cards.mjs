// SPDX-License-Identifier: GPL-3.0-only
// Compare two directories of card PNGs and DOM/style snapshots (.json) byte for byte. Exit 1 on any difference.
// A136: a file present only in the second (head) directory is allowed when its card belongs to a module ID that
// is in head's catalogue-ids.txt and not in base's (a newly promoted module). Everything else stays strict:
// a base-only file, a head-only file of an existing ID, any byte difference, a missing manifest.
// A158, widened by A237 (CARD-2), capped by A251 (CARD-3): a differing common file is accepted only for an ID listed in
// docs/workflow/stock-card-changes.json (at most 3 distinct tasks, compared as strings; unexpired, ET date) whose hash differs between the two
// panel-hashes.txt files. That hash covers the module's panel file bytes (or `none`) and its catalogue row as
// rendered (stock-cards.spec.mjs), so an override that changes only the catalogue row is declarable too.
// A255, CARD-4: an entry with "basis":"studio" is judged instead by the `@studio` line of panel-hashes.txt (a hash of
// apps/studio/src/**): accepted only when both trees have that line and the two differ. Any other basis is a bad list.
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
const listPath = process.env.WS_CARD_CHANGES
  ?? new URL('../../../docs/workflow/stock-card-changes.json', import.meta.url).pathname;
const badList = why => { console.log(`BAD LIST ${why}`); process.exit(1); };
let declared = [];
if (existsSync(listPath)) {
  let list;
  try { list = JSON.parse(readFileSync(listPath, 'utf8')); } catch (e) { badList(`not JSON: ${e.message}`); }
  if (!list || typeof list !== 'object' || list.format !== 1 || !Array.isArray(list.changes)) badList('need {"format":1,"changes":[...]}');
  for (const c of list.changes) {
    const ok = c && typeof c === 'object' && typeof c.id === 'string' && c.id
      && (typeof c.task === 'number' || (typeof c.task === 'string' && c.task))
      && typeof c.expires === 'string' && /^\d{4}-\d{2}-\d{2}$/.test(c.expires)
      && !Number.isNaN(Date.parse(c.expires)) && typeof c.why === 'string' && c.why
      && (c.basis === undefined || c.basis === 'studio');
    if (!ok) badList(`bad entry ${JSON.stringify(c)}`);
  }
  const tasks = new Set(list.changes.map(c => String(c.task)));
  if (tasks.size > 3) { console.log(`TOO MANY DECLARED TASKS ${tasks.size} (max 3)`); process.exit(1); }
  declared = list.changes;
}
const today = new Intl.DateTimeFormat('en-CA', { timeZone: 'America/New_York', year: 'numeric', month: '2-digit', day: '2-digit' }).format(new Date());
const expired = declared.filter(c => today > c.expires);
for (const c of expired) console.log(`EXPIRED ${c.id} (#${c.task}, expired ${c.expires})`);
if (expired.length) process.exit(1);
const panelHashes = d => {
  const f = join(d, 'panel-hashes.txt');
  if (!existsSync(f)) return null;
  return new Map(readFileSync(f, 'utf8').split('\n').filter(Boolean).map(l => l.split(' ')));
};
const baseIds = ids(a), headIds = ids(b);
const newIds = [...headIds].filter(id => !baseIds.has(id)).sort();
const fa = files(a), fb = files(b);
let diff = 0;
const hashA = declared.length ? panelHashes(a) : null, hashB = declared.length ? panelHashes(b) : null;
for (const f of new Set([...fa, ...fb])) {
  const pa = join(a, f), pb = join(b, f);
  if (!fa.includes(f) || !fb.includes(f)) {
    if (!fa.includes(f) && newIds.includes(cardId(f))) { console.log(`NEW ${f}`); continue; }
    console.log(`MISSING ${f}`); diff++; continue;
  }
  if (!readFileSync(pa).equals(readFileSync(pb))) {
    const d = declared.find(c => c.id === cardId(f));
    const declaredChange = !d || !hashA || !hashB ? false
      : d.basis === 'studio'
        ? hashA.has('@studio') && hashB.has('@studio') && hashA.get('@studio') !== hashB.get('@studio')
        : hashA.get(d.id) !== undefined && hashA.get(d.id) !== hashB.get(d.id);
    if (declaredChange) {
      console.log(`DECLARED ${f} (#${d.task}, expires ${d.expires})`); continue;
    }
    console.log(`DIFF ${f}`); diff++;
  }
}
if (newIds.length) console.log(`new IDs: ${newIds.join(', ')}`);
console.log(`${new Set([...fa, ...fb]).size} files compared, ${diff} differences`);
process.exit(diff ? 1 : 0);
