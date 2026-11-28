// SPDX-License-Identifier: GPL-3.0-only
// A136: compare-cards.mjs allows head-only card files only for IDs new in head's catalogue-ids.txt.
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, mkdirSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const script = new URL('./compare-cards.mjs', import.meta.url).pathname;

// cards: { 'light/a.b.png': 'bytes' }; ids: sorted ID list written as catalogue-ids.txt, or null for no manifest.
function tree(root, name, cards, ids) {
  const dir = join(root, name);
  mkdirSync(join(dir, 'light'), { recursive: true });
  mkdirSync(join(dir, 'dark'), { recursive: true });
  for (const [file, bytes] of Object.entries(cards)) writeFileSync(join(dir, file), bytes);
  if (ids) writeFileSync(join(dir, 'catalogue-ids.txt'), ids.join('\n') + '\n');
  return dir;
}

function run(base, head) {
  const root = mkdtempSync(join(tmpdir(), 'cards-'));
  try {
    const result = spawnSync(process.execPath, [script, tree(root, 'base', ...base), tree(root, 'head', ...head)],
      { encoding: 'utf8' });
    return { code: result.status, out: result.stdout };
  } finally { rmSync(root, { recursive: true, force: true }); }
}

const existing = { 'light/x.one.png': 'p1', 'light/x.one.json': 'j1', 'dark/x.one.png': 'p2', 'dark/x.one.json': 'j2' };
const newCard = { 'light/x.new.png': 'p3', 'light/x.new.json': 'j3', 'dark/x.new.png': 'p4', 'dark/x.new.json': 'j4' };

test('identical trees pass', () => {
  const r = run([existing, ['x.one']], [existing, ['x.one']]);
  assert.equal(r.code, 0, r.out);
  assert.match(r.out, /8 files compared, 0 differences|4 files compared, 0 differences/);
});

test('head-only files of an ID new in head are allowed and reported', () => {
  const r = run([existing, ['x.one']], [{ ...existing, ...newCard }, ['x.new', 'x.one']]);
  assert.equal(r.code, 0, r.out);
  for (const f of Object.keys(newCard)) assert.match(r.out, new RegExp(`NEW ${f.replace('.', '\\.')}`));
  assert.match(r.out, /new IDs: x\.new/);
  assert.doesNotMatch(r.out, /MISSING|DIFF/);
});

test('a stray head-only file of an existing ID fails', () => {
  const r = run([existing, ['x.one']], [{ ...existing, 'light/x.one.extra.png': 'z' }, ['x.one']]);
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /MISSING light\/x\.one\.extra\.png/);
});

test('a head-only file for an ID not in the head manifest fails even next to a new ID', () => {
  const r = run([existing, ['x.one']], [{ ...existing, ...newCard, 'light/x.ghost.png': 'z' }, ['x.new', 'x.one']]);
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /MISSING light\/x\.ghost\.png/);
});

test('a base-only file fails, including a removed new-ID card', () => {
  const r = run([{ ...existing, ...newCard }, ['x.new', 'x.one']], [existing, ['x.one']]);
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /MISSING light\/x\.new\.png/);
});

test('a byte difference in a common file fails, also on a new-ID run', () => {
  const r = run([existing, ['x.one']], [{ ...existing, ...newCard, 'light/x.one.png': 'changed' }, ['x.new', 'x.one']]);
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /DIFF light\/x\.one\.png/);
});

test('a missing manifest on either side fails', () => {
  for (const [base, head] of [[null, ['x.one']], [['x.one'], null]]) {
    const r = run([existing, base], [existing, head]);
    assert.equal(r.code, 1, r.out);
    assert.match(r.out, /catalogue-ids\.txt/);
  }
});

test('base vs base stays strict: an extra file fails even when its ID is listed', () => {
  const r = run([existing, ['x.one', 'x.new']], [{ ...existing, ...newCard }, ['x.one', 'x.new']]);
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /MISSING/);
});
