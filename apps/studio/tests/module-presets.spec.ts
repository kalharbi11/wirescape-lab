// SPDX-License-Identifier: GPL-3.0-only
import { expect, test } from '@playwright/test';
import catalogue from '../public/wirescape_modules.json' with { type: 'json' };
import type { ModuleDescriptor } from '../src/modules/types';
import { matchingPreset, parsePresets, resolvePreset } from '../src/app/modulePresets';
import { loadPresetFiles } from './presetData';

const MODULE_PRESETS = loadPresetFiles();

const descriptor = catalogue.modules.find(m => m.id === 'essentials.chaos_lite') as ModuleDescriptor | undefined;
if (!descriptor) throw new Error('CHAOS descriptor is missing from generated catalogue');
const presets = MODULE_PRESETS['essentials.chaos_lite']!;
if (!presets) throw new Error('CHAOS presets are missing');

test.describe('module preset data validation (#539)', () => {
  test('unknown parameter names are refused, not silently saved', () => {
    expect(() => resolvePreset(descriptor, { name: 'Future', params: { future_knob: 0.5 } }))
      .toThrow('Unknown preset parameter: essentials.chaos_lite:future_knob');
  });

  test('out-of-range and off-step values are refused', () => {
    expect(() => resolvePreset(descriptor, { name: 'Too loud', params: { feedback: 1.5 } }))
      .toThrow('Invalid preset value: essentials.chaos_lite:feedback');
    expect(() => resolvePreset(descriptor, { name: 'Half route', params: { route: 1.5 } }))
      .toThrow('Invalid preset value: essentials.chaos_lite:route');
    expect(() => resolvePreset(descriptor, { name: 'Not finite', params: { level: Number.NaN } }))
      .toThrow('Invalid preset value: essentials.chaos_lite:level');
  });

  test('unspecified parameters receive descriptor defaults exactly', () => {
    const values = resolvePreset(descriptor, { name: 'Partial', params: { route: 2 } });
    expect(Object.keys(values)).toEqual(descriptor.parameters.map(p => p.id));
    for (const param of descriptor.parameters) {
      expect(values[param.id], param.id).toBe(param.id === 'route' ? 2 : param.default);
    }
  });

  test('changing any single parameter of a named preset produces Custom', () => {
    for (const preset of presets) {
      const values = resolvePreset(descriptor, preset);
      expect(matchingPreset(descriptor, values, presets), preset.name).toBe(preset.name);
      for (const param of descriptor.parameters) {
        if (param.minimum === param.maximum) continue;
        const changed = param.minimum === values[param.id] ? param.maximum : param.minimum;
        expect(matchingPreset(descriptor, { ...values, [param.id]: changed }, presets),
          preset.name + '/' + param.id).toBeNull();
      }
    }
  });
});

test.describe('presets.json data (A154)', () => {
  test('every loaded presets file names known parameters with in-range values', () => {
    const ids = Object.keys(MODULE_PRESETS);
    expect(ids.sort()).toEqual(['essentials.acid_voice', 'essentials.chaos_lite', 'essentials.drum_machine', 'essentials.ember', 'essentials.ensemble', 'essentials.fm_voice', 'essentials.glue', 'essentials.lush_reverb', 'essentials.mix_filter', 'essentials.multi_filter', 'essentials.pattern_generator', 'essentials.sound_field', 'essentials.tape', 'essentials.wavefolder', 'fx.spectral_blur', 'guttr']);
    for (const id of ids) {
      const d = catalogue.modules.find(m => m.id === id) as ModuleDescriptor | undefined;
      expect(d, id).toBeTruthy();
      expect(MODULE_PRESETS[id]!.length, id).toBeGreaterThan(0);
      for (const preset of MODULE_PRESETS[id]!) expect(() => resolvePreset(d!, preset), id + ':' + preset.name).not.toThrow();
    }
  });

  test('an unknown id or an out-of-range value in a presets file fails', () => {
    const guttr = catalogue.modules.find(m => m.id === 'guttr') as ModuleDescriptor;
    const first = MODULE_PRESETS['guttr']![0]!;
    expect(() => resolvePreset(guttr, { ...first, params: { ...first.params, nope: 1 } }))
      .toThrow('Unknown preset parameter: guttr:nope');
    expect(() => resolvePreset(guttr, { ...first, params: { ...first.params, pressure: 5 } }))
      .toThrow('Invalid preset value: guttr:pressure');
  });

  test('Mix Filter ships Sub feed and Rumble cut (eq-presets)', () => {
    expect(MODULE_PRESETS['essentials.mix_filter']).toEqual([
      { name: 'Sub feed', params: { hp_freq: 25, lp_freq: 90, slope: 1 } },
      { name: 'Rumble cut', params: { hp_freq: 35, lp_freq: 20000, slope: 1 } },
    ]);
  });

  test('GUTTR ships 11 presets and the file ignores description and tags', () => {
    expect(MODULE_PRESETS['guttr']).toHaveLength(11);
    expect(parsePresets({ format: 1, presets: [{ name: 'A', params: { x: 1 }, description: 'd', tags: ['t'] }] }))
      .toEqual([{ name: 'A', params: { x: 1 } }]);
    expect(() => parsePresets({ format: 2, presets: [] })).toThrow();
  });
});
