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

// A158: declared stock-card changes.
const day = n => new Date(Date.now() + n * 864e5).toISOString().slice(0, 10);
const entry = (id, expires = day(30), task = 931) => ({ id, task, expires, why: 'contract change' });
function runDeclared(list, baseHashes, headHashes, headCards = { ...existing, 'light/x.one.png': 'changed' }) {
  const root = mkdtempSync(join(tmpdir(), 'cards-'));
  try {
    const base = tree(root, 'base', existing, ['x.one']), head = tree(root, 'head', headCards, ['x.one']);
    if (baseHashes) writeFileSync(join(base, 'panel-hashes.txt'), baseHashes);
    if (headHashes) writeFileSync(join(head, 'panel-hashes.txt'), headHashes);
    const lf = join(root, 'list.json');
    writeFileSync(lf, typeof list === 'string' ? list : JSON.stringify({ format: 1, changes: list }));
    const r = spawnSync(process.execPath, [script, base, head], { encoding: 'utf8', env: { ...process.env, WS_CARD_CHANGES: lf } });
    return { code: r.status, out: r.stdout };
  } finally { rmSync(root, { recursive: true, force: true }); }
}

test('declared ID with changed panel hash and differing card passes', () => {
  const r = runDeclared([entry('x.one')], 'x.one aaa\n', 'x.one bbb\n');
  assert.equal(r.code, 0, r.out);
  assert.match(r.out, /DECLARED light\/x\.one\.png \(#931, expires \d{4}-\d{2}-\d{2}\)/);
  assert.match(r.out, /0 differences/);
});
test('declared ID with unchanged panel hash fails', () => {
  const r = runDeclared([entry('x.one')], 'x.one aaa\n', 'x.one aaa\n');
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /DIFF light\/x\.one\.png/);
});
test('undeclared ID with changed panel hash fails', () => {
  const r = runDeclared([entry('x.other')], 'x.one aaa\n', 'x.one bbb\n');
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /DIFF/);
});
test('an expired entry fails even with no differences', () => {
  const r = runDeclared([entry('x.one', day(-2))], 'x.one aaa\n', 'x.one bbb\n', existing);
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /EXPIRED x\.one/);
});
test('six entries of one task plus one entry of a second task pass the cap', () => {
  const list = ['a', 'b', 'c', 'd', 'e', 'f'].map(i => entry(`x.${i}`, day(30), 1414));
  list.push(entry('x.g', day(30), 1415));
  const r = runDeclared(list, null, null, existing);
  assert.equal(r.code, 0, r.out);
  assert.doesNotMatch(r.out, /TOO MANY/);
});
test('task numbers and strings compare as one task', () => {
  const list = [entry('x.a', day(30), 1414), entry('x.b', day(30), '1414'), entry('x.c', day(30), 1415), entry('x.d', day(30), '1416')];
  const r = runDeclared(list, null, null, existing);
  assert.equal(r.code, 0, r.out);
});
test('entries of four distinct tasks fail with TOO MANY DECLARED TASKS', () => {
  const r = runDeclared(['a', 'b', 'c', 'd'].map((i, n) => entry(`x.${i}`, day(30), n + 1)), null, null, existing);
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /TOO MANY DECLARED TASKS 4 \(max 3\)/);
});
test('an expired entry in a multi-entry task still fails', () => {
  const list = [entry('x.a', day(30), 1414), entry('x.b', day(-2), 1414), entry('x.c', day(30), 1414)];
  const r = runDeclared(list, null, null, existing);
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /EXPIRED x\.b \(#1414/);
});
test('a declared entry of a multi-entry task with unchanged hash still prints DIFF', () => {
  const list = [entry('x.one', day(30), 1414), entry('x.two', day(30), 1414)];
  const r = runDeclared(list, 'x.one aaa\nx.two aaa\n', 'x.one aaa\nx.two bbb\n');
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /DIFF light\/x\.one\.png/);
});
test('malformed lists and entries fail', () => {
  for (const bad of ['{not json', JSON.stringify({ format: 1, changes: [{ id: 'x.one' }] }),
    JSON.stringify({ format: 1, changes: [entry('x.one', 'soon')] }), JSON.stringify({ changes: [] })]) {
    const r = runDeclared(bad, null, null, existing);
    assert.equal(r.code, 1, r.out);
    assert.match(r.out, /BAD LIST/);
  }
});
test('missing panel-hashes.txt in one directory fails a declared differing card', () => {
  for (const [bh, hh] of [['x.one aaa\n', null], [null, 'x.one bbb\n']]) {
    const r = runDeclared([entry('x.one')], bh, hh);
    assert.equal(r.code, 1, r.out);
    assert.match(r.out, /DIFF/);
  }
});
test('a missing list file means no declared changes', () => {
  const root = mkdtempSync(join(tmpdir(), 'cards-'));
  try {
    const r = spawnSync(process.execPath, [script, tree(root, 'base', existing, ['x.one']), tree(root, 'head', existing, ['x.one'])],
      { encoding: 'utf8', env: { ...process.env, WS_CARD_CHANGES: join(root, 'none.json') } });
    assert.equal(r.status, 0, r.stdout);
  } finally { rmSync(root, { recursive: true, force: true }); }
});

// A237: the per-ID hash also covers the catalogue row; compare-cards only sees the hash line change.
test('declared ID with only its catalogue row changed (panel bytes same) passes as DECLARED', () => {
  const r = runDeclared([entry('x.one')], 'x.one panel-same+row-old\n', 'x.one panel-same+row-new\n');
  assert.equal(r.code, 0, r.out);
  assert.match(r.out, /DECLARED light\/x\.one\.png/);
});
test('undeclared ID with a changed catalogue row fails', () => {
  const r = runDeclared([entry('x.other')], 'x.one row-old\n', 'x.one row-new\n');
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /DIFF light\/x\.one\.png/);
});
test('base vs base stays strict: identical hashes do not excuse a differing card', () => {
  const r = runDeclared([entry('x.one')], 'x.one row-old\n', 'x.one row-old\n');
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /DIFF/);
});

// A255, CARD-4: basis "studio" is judged by the @studio line (Studio source hash), not by the panel/row hash.
const studio = id => ({ ...entry(id), basis: 'studio' });
test('studio basis with differing @studio lines passes as DECLARED, panel hash unchanged', () => {
  const r = runDeclared([studio('x.one')], 'x.one aaa\n@studio s1\n', 'x.one aaa\n@studio s2\n');
  assert.equal(r.code, 0, r.out);
  assert.match(r.out, /DECLARED light\/x\.one\.png \(#931, expires \d{4}-\d{2}-\d{2}\)/);
  assert.match(r.out, /0 differences/);
});
test('studio basis with equal @studio lines refused, even when the panel hash changed', () => {
  const r = runDeclared([studio('x.one')], 'x.one aaa\n@studio s1\n', 'x.one bbb\n@studio s1\n');
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /DIFF light\/x\.one\.png/);
});
test('studio basis with no @studio line on either side refused', () => {
  const r = runDeclared([studio('x.one')], 'x.one aaa\n', 'x.one bbb\n');
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /DIFF light\/x\.one\.png/);
});
test('studio basis with an @studio line on one side only refused', () => {
  for (const [bh, hh] of [['x.one aaa\n', 'x.one aaa\n@studio s2\n'], ['x.one aaa\n@studio s1\n', 'x.one aaa\n']]) {
    const r = runDeclared([studio('x.one')], bh, hh);
    assert.equal(r.code, 1, r.out);
    assert.match(r.out, /DIFF light\/x\.one\.png/);
  }
});
test('unknown basis is a bad list', () => {
  for (const basis of ['panel', 'Studio', '', null, 1]) {
    const r = runDeclared([{ ...entry('x.one'), basis }], 'x.one aaa\n@studio s1\n', 'x.one bbb\n@studio s2\n');
    assert.equal(r.code, 1, r.out);
    assert.match(r.out, /BAD LIST/);
  }
});
test('an entry without basis ignores @studio lines and keeps the panel rule', () => {
  const r = runDeclared([entry('x.one')], 'x.one aaa\n@studio s1\n', 'x.one aaa\n@studio s2\n');
  assert.equal(r.code, 1, r.out);
  assert.match(r.out, /DIFF light\/x\.one\.png/);
});
