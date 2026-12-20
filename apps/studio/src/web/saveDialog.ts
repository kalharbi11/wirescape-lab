// SPDX-License-Identifier: GPL-3.0-only
/**
 * The web app's Save dialog, standing in for the desktop's native save dialog: a name for the
 * browser's patch library (PATCHES › USER PATCHES), or a downloaded .json file.
 */
import { fileName } from './library';

export type SaveChoice = { kind: 'library'; name: string } | { kind: 'download'; name: string } | null;

export function askSave(suggestion: string, exists: (name: string) => boolean): Promise<SaveChoice> {
  return new Promise(resolve => {
    const shade = document.createElement('div');
    shade.dataset.testid = 'web-save-dialog';
    shade.setAttribute('role', 'dialog');
    shade.setAttribute('aria-label', 'Save patch');
    shade.style.cssText = 'position:fixed;inset:0;z-index:10000;display:flex;align-items:flex-start;justify-content:center;' +
      'background:rgba(0,0,0,.45);padding:12vh 12px 0;font:14px system-ui,sans-serif';
    const box = document.createElement('form');
    box.style.cssText = 'background:#1c1d21;color:#e8e8ea;border:1px solid #3a3b40;border-radius:8px;padding:16px;' +
      'width:min(380px,100%);display:flex;flex-direction:column;gap:10px;box-shadow:0 8px 30px rgba(0,0,0,.5)';
    const title = document.createElement('strong');
    title.textContent = 'Save patch';
    const note = document.createElement('span');
    note.style.cssText = 'opacity:.7;font-size:12px';
    note.textContent = 'Saved in this browser, under PATCHES › USER PATCHES.';
    const input = document.createElement('input');
    input.value = suggestion.replace(/\.json$/i, '');
    input.dataset.testid = 'web-save-name';
    input.setAttribute('aria-label', 'Patch name');
    // 16 px keeps iOS from zooming into the field.
    input.style.cssText = 'font-size:16px;padding:8px;border-radius:5px;border:1px solid #4a4b52;background:#111214;color:inherit';
    const warn = document.createElement('span');
    warn.style.cssText = 'color:#f0b35a;font-size:12px;min-height:1em';
    const row = document.createElement('div');
    row.style.cssText = 'display:flex;gap:8px;justify-content:flex-end;flex-wrap:wrap';
    const button = (label: string, id: string, primary = false) => {
      const b = document.createElement('button');
      b.type = primary ? 'submit' : 'button';
      b.textContent = label;
      b.dataset.testid = id;
      b.style.cssText = 'font:inherit;padding:7px 12px;border-radius:5px;border:1px solid #4a4b52;cursor:pointer;' +
        (primary ? 'background:#3b6fd8;color:#fff;border-color:#3b6fd8' : 'background:transparent;color:inherit');
      return b;
    };
    const cancel = button('Cancel', 'web-save-cancel');
    const download = button('Download file', 'web-save-download');
    const save = button('Save', 'web-save-confirm', true);
    row.append(cancel, download, save);
    box.append(title, note, input, warn, row);
    shade.append(box);
    let confirmed = '';
    const done = (choice: SaveChoice) => { shade.remove(); resolve(choice); };
    const update = () => {
      const name = fileName(input.value);
      save.disabled = download.disabled = !name;
      if (name !== confirmed) { confirmed = ''; save.textContent = 'Save'; }
      warn.textContent = name && exists(name) ? 'A patch with this name exists. Save replaces it.' : '';
    };
    input.addEventListener('input', update);
    box.addEventListener('submit', e => {
      e.preventDefault();
      const name = fileName(input.value);
      if (!name) return;
      if (exists(name) && confirmed !== name) { confirmed = name; save.textContent = 'Replace'; return; }
      done({ kind: 'library', name });
    });
    download.addEventListener('click', () => { const name = fileName(input.value); if (name) done({ kind: 'download', name }); });
    cancel.addEventListener('click', () => done(null));
    shade.addEventListener('pointerdown', e => { if (e.target === shade) done(null); });
    shade.addEventListener('keydown', e => { if (e.key === 'Escape') { e.stopPropagation(); done(null); } });
    document.body.append(shade);
    update();
    input.focus();
    input.select();
  });
}
