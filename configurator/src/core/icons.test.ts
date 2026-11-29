import { readFileSync } from 'node:fs';
import { describe, expect, it } from 'vitest';
import { BUILTIN_ICONS, EXTRA_ICONS, iconChoices, iconNameFromFile } from './icons.ts';

describe('icons', () => {
  it('built-ins match icons/make_icons.py', () => {
    const py = readFileSync(new URL('../../../icons/make_icons.py', import.meta.url), 'utf8');
    const list = /^ICONS = \[([\s\S]*?)\]/m.exec(py)?.[1] ?? '';
    const names = [...list.matchAll(/"(\w+)"/g)].map((m) => m[1]);
    expect(BUILTIN_ICONS.map(([n]) => n)).toEqual(names);
    for (const [n, label] of BUILTIN_ICONS) expect(py).toContain(`"${n}": "${label}"`);
  });

  it('extra icons are read from icons/extra_icons.txt', () => {
    expect(EXTRA_ICONS.length).toBe(55);
    expect(EXTRA_ICONS[0]).toEqual(['affinity', 'All magic attacks']);
  });

  it('file names follow the builder rule', () => {
    expect(iconNameFromFile('Dragon.PNG')).toBe('dragon');
    expect(iconNameFromFile('my dragon.png')).toBeUndefined();
    expect(iconNameFromFile('README.txt')).toBeUndefined();
  });

  it('choices: built-ins, extras, own icons, unknown names; no duplicates', () => {
    const c = iconChoices(['zebra', 'fire'], ['mystery', 'zebra', 'none']);
    expect(c[0]).toBe('fire');
    expect(c.slice(-2)).toEqual(['zebra', 'mystery']);
    expect(new Set(c).size).toBe(c.length);
    expect(c).not.toContain('none');
  });
});
