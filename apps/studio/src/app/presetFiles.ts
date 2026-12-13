// SPDX-License-Identifier: GPL-3.0-only
// Browser file download and picker for preset files. Both work the same in a browser and inside Electron
// (the download opens the native save dialog; the picker opens the native open dialog), so the desktop app
// needs no bridge call for presets.

export function downloadTextFile(filename: string, text: string): void {
  const url = URL.createObjectURL(new Blob([text], { type: 'application/json' }));
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  a.click();
  setTimeout(() => URL.revokeObjectURL(url), 10_000);
}

/** Opens a file picker; resolves null when cancelled or when the file is over 1 MiB. */
export function pickTextFile(): Promise<string | null> {
  return new Promise(resolve => {
    const input = document.createElement('input');
    input.type = 'file';
    input.accept = '.json,application/json';
    input.dataset.testid = 'preset-import-input';
    input.addEventListener('change', () => {
      const file = input.files?.[0];
      if (!file || file.size > 1024 * 1024) { resolve(null); return; }
      void file.text().then(resolve, () => resolve(null));
    });
    input.addEventListener('cancel', () => resolve(null));
    input.click();
  });
}
