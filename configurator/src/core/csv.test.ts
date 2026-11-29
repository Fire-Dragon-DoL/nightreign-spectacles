import { readFileSync } from 'node:fs';
import { describe, expect, it } from 'vitest';
import {
  changedCount,
  isInert,
  normalizeColor,
  parseCsv,
  type RowValues,
  serializeCsv,
} from './csv.ts';

const real = (name: string) =>
  readFileSync(new URL(`../../../data/${name}`, import.meta.url), 'utf8');

const values = (doc: ReturnType<typeof parseCsv>): RowValues[] =>
  doc.rows.map((r) => ({ ...r.original }));

describe('parseCsv', () => {
  it('reads the shipped effects.csv and powers.csv', () => {
    for (const name of ['effects.csv', 'powers.csv']) {
      const doc = parseCsv(real(name));
      expect(doc.warnings).toEqual([]);
      expect(doc.columns).toEqual(['text_id', 'icon', 'great', 'text_color', 'name']);
      expect(doc.rows.length).toBeGreaterThan(50);
      for (const r of doc.rows) {
        expect(r.id).toMatch(/^\d+$/);
        expect(['-3', '-1', '0', '1', '3']).toContain(r.original.great);
      }
    }
  });

  it('keeps commas in the last column and unquotes it', () => {
    const doc = parseCsv('text_id,icon,great,text_color,name\n1,heart,0,none,"HP, etc. ""big"""\n');
    expect(doc.rows[0]?.name).toBe('HP, etc. "big"');
  });

  it('uses the old column order without a header', () => {
    const doc = parseCsv('# comment\n5,fire,+1,Fire, hot\n');
    expect(doc.headerLine).toBe(-1);
    expect(doc.rows[0]).toMatchObject({ id: '5', name: 'Fire, hot' });
    expect(doc.rows[0]?.original).toEqual({ icon: 'fire', great: '1', textColor: 'none' });
  });

  it('normalizes like the DLL and flags bad values', () => {
    const doc = parseCsv(
      'text_id,icon,great,text_color,name\n1,FIRE,2,ff00aa,x\n2,,,,y\nzz,fire,0,none,z\n',
    );
    expect(doc.rows.map((r) => r.original)).toEqual([
      { icon: 'fire', great: '2', textColor: '#FF00AA' },
      { icon: 'none', great: '0', textColor: 'none' },
    ]);
    expect(doc.warnings).toHaveLength(2);
    expect(isInert(doc.rows[1]?.original as RowValues)).toBe(true);
  });

  it('warns about duplicate ids', () => {
    const doc = parseCsv('text_id,icon,great,text_color,name\n1,fire,0,none,a\n1,fire,0,none,b\n');
    expect(doc.warnings[0]).toMatch(/already on line 2/);
  });

  it('normalizeColor', () => {
    expect(normalizeColor(' ')).toBe('none');
    expect(normalizeColor('NONE')).toBe('none');
    expect(normalizeColor('#abcdef')).toBe('#ABCDEF');
    expect(normalizeColor('red')).toBe('red');
  });
});

describe('serializeCsv', () => {
  it('round-trips the real files byte for byte', () => {
    for (const name of ['effects.csv', 'powers.csv']) {
      const text = real(name);
      const doc = parseCsv(text);
      expect(serializeCsv(doc, values(doc))).toBe(text);
    }
  });

  it('keeps CRLF, comments and untouched rows', () => {
    const text =
      '# hi\r\ntext_id,icon,great,text_color,name\r\n1, fire ,0,none,"a, b"\r\n2,heart,1,none,c\r\n';
    const doc = parseCsv(text);
    const v = values(doc);
    v[1] = { icon: 'great', great: '-3', textColor: '#00FF00' };
    expect(serializeCsv(doc, v)).toBe(
      '# hi\r\ntext_id,icon,great,text_color,name\r\n1, fire ,0,none,"a, b"\r\n2,great,-3,#00FF00,c\r\n',
    );
    expect(changedCount(doc, v)).toBe(1);
  });

  it('rewrites only the changed field of a changed row', () => {
    const doc = parseCsv(
      'text_id,icon,great,text_color,extra,name\n1,fire,+1,ff0000,keep me,"x, y"\n',
    );
    const v = values(doc);
    v[0] = { ...(v[0] as RowValues), icon: 'frost' };
    expect(serializeCsv(doc, v)).toBe(
      'text_id,icon,great,text_color,extra,name\n1,frost,+1,ff0000,keep me,"x, y"\n',
    );
  });

  it('adds a text_color column to old files only when one is set', () => {
    const text = 'text_id,icon,great,name\n1,fire,0,a\n2,heart,1,b, c';
    const doc = parseCsv(text);
    const v = values(doc);
    v[0] = { ...(v[0] as RowValues), great: '3' };
    expect(serializeCsv(doc, v)).toBe('text_id,icon,great,name\n1,fire,3,a\n2,heart,1,b, c');
    v[1] = { ...(v[1] as RowValues), textColor: '#112233' };
    expect(serializeCsv(doc, v)).toBe(
      'text_id,icon,great,text_color,name\n1,fire,3,none,a\n2,heart,1,#112233,b, c',
    );
  });

  it('adds a header to header-less files when a column is added', () => {
    const doc = parseCsv('# x\n1,fire,0,a\n');
    const v = values(doc);
    v[0] = { ...(v[0] as RowValues), textColor: '#112233' };
    expect(serializeCsv(doc, v)).toBe(
      '# x\ntext_id,icon,great,text_color,name\n1,fire,0,#112233,a\n',
    );
  });

  it('what it writes reads back the same', () => {
    const doc = parseCsv(real('effects.csv'));
    const v = values(doc).map((x, i) =>
      i % 7 === 0 ? { icon: 'helmet', great: '-1', textColor: '#ABCDEF' } : x,
    );
    const again = parseCsv(serializeCsv(doc, v));
    expect(again.rows.map((r) => r.original)).toEqual(v);
    expect(again.rows.map((r) => r.name)).toEqual(doc.rows.map((r) => r.name));
  });
});
