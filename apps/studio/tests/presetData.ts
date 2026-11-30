// SPDX-License-Identifier: GPL-3.0-only
// Node-side reader of the generated public/presets tree (A154), for tests that need the data.
// @ts-expect-error Node is provided by Playwright; Studio's app tsconfig is browser-only.
import { readFileSync } from 'node:fs';
// @ts-expect-error Node is provided by Playwright; Studio's app tsconfig is browser-only.
import { resolve } from 'node:path';
import { parsePresets, type ModulePreset } from '../src/app/modulePresets';

const read = (name: string) => JSON.parse(readFileSync(resolve('public/presets', name), 'utf8'));

/** Module ID to its presets, exactly as Studio loads them. */
export function loadPresetFiles(): Record<string, ModulePreset[]> {
  const out: Record<string, ModulePreset[]> = {};
  for (const id of read('index.json') as string[]) out[id] = parsePresets(read(id + '.json'));
  return out;
}
