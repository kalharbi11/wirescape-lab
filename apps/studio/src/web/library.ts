// SPDX-License-Identifier: GPL-3.0-only
/**
 * The web app's user patch library: the desktop's `patches` folder, kept in this browser's IndexedDB
 * (one record per file name, the patch text as saved). Nothing leaves the machine. Names follow the
 * desktop's rules: a plain file name ending in .json, at most 240 characters, at most 256 listed.
 */
const DB = 'wirescape-patches', STORE = 'patches';
export const LIBRARY_LIMIT = 256;
const MAX_BYTES = 2 * 1024 * 1024;

export function validName(name: string): boolean {
  return name.length > 5 && name.length <= 240 && !/[\\/\x00-\x1f]/.test(name) && /\.json$/i.test(name);
}

/** A user-typed name as a library file name ("My song" -> "My song.json"), or null if unusable. */
export function fileName(typed: string): string | null {
  const base = typed.trim().replace(/[\\/\x00-\x1f]/g, '-').replace(/\.json$/i, '').slice(0, 235);
  if (!base || base === '.' || base === '..') return null;
  return base + '.json';
}

let opened: Promise<IDBDatabase> | undefined;
function open(): Promise<IDBDatabase> {
  if (typeof indexedDB === 'undefined') return Promise.reject(new Error('This browser cannot store patches.'));
  if (!opened) {
    const connection: Promise<IDBDatabase> = new Promise((resolve, reject) => {
      const request = indexedDB.open(DB, 1);
      request.onupgradeneeded = () => { request.result.createObjectStore(STORE); };
      request.onsuccess = () => {
        const db = request.result;
        // WebKit closes a backgrounded page's connections: open a new one next time.
        db.onclose = db.onversionchange = () => { db.close(); if (opened === connection) opened = undefined; };
        resolve(db);
      };
      request.onerror = () => reject(new Error('This browser cannot store patches (private browsing?).'));
    });
    opened = connection;
    connection.catch(() => { if (opened === connection) opened = undefined; });
  }
  return opened;
}
function run<T>(mode: IDBTransactionMode, body: (store: IDBObjectStore) => IDBRequest<T>, retry = true): Promise<T> {
  return open().then(db => new Promise<T>((resolve, reject) => {
    let tx: IDBTransaction;
    try { tx = db.transaction(STORE, mode); }
    catch {
      // A connection that was closed without telling us.
      opened = undefined;
      if (retry) run(mode, body, false).then(resolve, reject);
      else reject(new Error('Could not access the patch library.'));
      return;
    }
    const request = body(tx.objectStore(STORE));
    tx.oncomplete = () => resolve(request.result);
    tx.onerror = tx.onabort = () => reject(new Error(tx.error?.name === 'QuotaExceededError'
      ? 'The browser has no room left for patches.' : 'Could not access the patch library.'));
  }));
}

export async function listPatches(): Promise<string[]> {
  const keys = await run('readonly', store => store.getAllKeys());
  return keys.filter((k): k is string => typeof k === 'string' && validName(k)).sort().slice(0, LIBRARY_LIMIT);
}
export async function readPatch(name: string): Promise<string | null> {
  if (!validName(name)) throw new Error('Could not access user patch.');
  const text = await run<unknown>('readonly', store => store.get(name));
  return typeof text === 'string' ? text : null;
}
export async function writePatch(name: string, text: string): Promise<void> {
  if (!validName(name)) throw new Error('Invalid patch name.');
  if (new Blob([text]).size > MAX_BYTES) throw new Error('Patch is larger than 2 MiB.');
  const known = await listPatches();
  if (!known.includes(name) && known.length >= LIBRARY_LIMIT) throw new Error('The patch library is full (256 patches).');
  await run('readwrite', store => store.put(text, name));
}
