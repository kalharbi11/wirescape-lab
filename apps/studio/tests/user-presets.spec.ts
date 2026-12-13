// SPDX-License-Identifier: GPL-3.0-only
// User module presets (workshop eq-presets): saved per user in localStorage, listed after the shipped ones.
import { expect, test } from '@playwright/test';
import catalogue from '../public/wirescape_modules.json' with { type: 'json' };
import type { ModuleDescriptor } from '../src/modules/types';
import {
  MODULE_PRESETS, USER_PRESETS_KEY, deleteUserPreset, isUserPreset, matchingPreset, presetsFor, resolvePreset,
  saveUserPreset, setUserPresetStorage, userPresets,
} from '../src/app/modulePresets';
import { loadPresetFiles } from './presetData';

const ID = 'essentials.mix_filter';
const d = catalogue.modules.find(m => m.id === ID) as ModuleDescriptor;
const shipped = loadPresetFiles()[ID]!;

class MemoryStorage {
  data = new Map<string, string>();
  failWrites = false;
  getItem(k: string) { return this.data.get(k) ?? null; }
  setItem(k: string, v: string) { if (this.failWrites) throw new Error('quota'); this.data.set(k, v); }
}

let mem: MemoryStorage;
test.beforeEach(() => {
  // The shipped store is filled by loadModulePresets in the app; fill it the same way here.
  (MODULE_PRESETS as Record<string, unknown>)[ID] = shipped;
  mem = new MemoryStorage();
  setUserPresetStorage(mem);
});
test.afterEach(() => {
  delete (MODULE_PRESETS as Record<string, unknown>)[ID];
  setUserPresetStorage(undefined);
});

test.describe('user module presets', () => {
  test('save stores every parameter in format 1 and lists after the shipped presets', () => {
    const saved = saveUserPreset(d, '  Sub 70  ', { hp_freq: 30, lp_freq: 70, slope: 1, unrelated: 5 });
    expect(saved).toEqual({ name: 'Sub 70', params: { hp_freq: 30, lp_freq: 70, slope: 1 } });
    expect(JSON.parse(mem.getItem(USER_PRESETS_KEY)!)).toEqual({ format: 1, modules: { [ID]: [saved] } });
    expect(presetsFor(ID).map(p => p.name)).toEqual(['Sub feed', 'Rumble cut', 'Sub 70']);
    expect(isUserPreset(ID, 'Sub 70')).toBe(true);
    expect(isUserPreset(ID, 'Sub feed')).toBe(false);
  });

  test('missing parameters are saved as their defaults', () => {
    expect(saveUserPreset(d, 'Only HP', { hp_freq: 50 }).params).toEqual({ hp_freq: 50, lp_freq: 20000, slope: 0 });
  });

  test('matchingPreset recognises a user preset and still prefers a shipped one', () => {
    saveUserPreset(d, 'Sub 70', { hp_freq: 30, lp_freq: 70, slope: 1 });
    expect(matchingPreset(d, { hp_freq: 30, lp_freq: 70, slope: 1 })).toBe('Sub 70');
    expect(matchingPreset(d, { hp_freq: 30, lp_freq: 71, slope: 1 })).toBeNull();
    saveUserPreset(d, 'Same as sub feed', resolvePreset(d, shipped[0]!));
    expect(matchingPreset(d, resolvePreset(d, shipped[0]!))).toBe('Sub feed');
  });

  test('saving an existing name replaces it in place', () => {
    saveUserPreset(d, 'A', { lp_freq: 100 });
    saveUserPreset(d, 'B', { lp_freq: 200 });
    saveUserPreset(d, 'A', { lp_freq: 300 });
    expect(userPresets(ID).map(p => [p.name, p.params.lp_freq])).toEqual([['A', 300], ['B', 200]]);
  });

  test('empty names, shipped names and invalid values are refused without writing', () => {
    expect(() => saveUserPreset(d, '   ', {})).toThrow('A preset needs a name.');
    expect(() => saveUserPreset(d, 'Sub feed', {})).toThrow('built-in preset name');
    expect(() => saveUserPreset(d, 'Bad', { lp_freq: 10 })).toThrow('Invalid preset value: essentials.mix_filter:lp_freq');
    expect(mem.data.size).toBe(0);
  });

  test('delete removes only the named user preset', () => {
    saveUserPreset(d, 'A', { lp_freq: 100 });
    saveUserPreset(d, 'B', { lp_freq: 200 });
    expect(deleteUserPreset(ID, 'A')).toBe(true);
    expect(deleteUserPreset(ID, 'A')).toBe(false);
    expect(deleteUserPreset(ID, 'Sub feed')).toBe(false);
    expect(userPresets(ID).map(p => p.name)).toEqual(['B']);
    deleteUserPreset(ID, 'B');
    expect(JSON.parse(mem.getItem(USER_PRESETS_KEY)!)).toEqual({ format: 1, modules: {} });
  });

  test('presets survive a reload from storage; corrupt storage reads as none', () => {
    saveUserPreset(d, 'Keep', { lp_freq: 120 });
    setUserPresetStorage(mem); // drops the cache, as a new session would
    expect(userPresets(ID).map(p => p.name)).toEqual(['Keep']);
    mem.data.set(USER_PRESETS_KEY, '{not json');
    setUserPresetStorage(mem);
    expect(userPresets(ID)).toEqual([]);
    mem.data.set(USER_PRESETS_KEY, JSON.stringify({ format: 1, modules: { [ID]: [{ name: 1 }], other: [{ name: 'X', params: { a: 1 } }] } }));
    setUserPresetStorage(mem);
    expect(userPresets(ID)).toEqual([]);
    expect(userPresets('other')).toEqual([{ name: 'X', params: { a: 1 } }]);
  });

  test('a failed write reports an error and keeps the previous list', () => {
    saveUserPreset(d, 'A', { lp_freq: 100 });
    mem.failWrites = true;
    expect(() => saveUserPreset(d, 'B', { lp_freq: 200 })).toThrow('storage is full or blocked');
    expect(() => deleteUserPreset(ID, 'A')).toThrow('storage is full or blocked');
    expect(userPresets(ID).map(p => p.name)).toEqual(['A']);
    setUserPresetStorage(null);
    expect(() => saveUserPreset(d, 'C', {})).toThrow('storage is unavailable');
  });
});
