/**
 * Reading and writing effects.csv / powers.csv the way spectacles.dll reads
 * them (dll/src/core.cpp, parse_effects):
 *
 * - lines starting with `#` and empty lines are ignored,
 * - a line whose first field is `text_id` is the header and sets the column
 *   order; without a header the old order `text_id,icon,great,name` is used,
 * - a line is split into as many fields as there are columns; the LAST field
 *   (normally `name`) keeps any commas,
 * - a field may be wrapped in double quotes (`""` inside = one quote).
 *
 * Saving keeps the file as it was: comments, the header, unknown columns,
 * names, line endings. Only rows whose icon / great / text_color changed are
 * rewritten.
 */

export const GREAT_VALUES = ['-3', '-1', '0', '1', '3'] as const;
export type Great = (typeof GREAT_VALUES)[number];

/** The three things the configurator edits on each row. */
export interface RowValues {
  /** Icon name, lower case. `none` = no picture. */
  icon: string;
  /** One of GREAT_VALUES, or whatever invalid text the file had. */
  great: string;
  /** `#RRGGBB`, `none`, or whatever else the file had. */
  textColor: string;
}

export type Column = keyof RowValues;
export const COLUMNS: readonly Column[] = ['icon', 'great', 'textColor'];

export interface CsvRow {
  /** Index into CsvDoc.lines. */
  line: number;
  id: string;
  name: string;
  /** Raw (trimmed, still quoted) fields in CsvDoc.columns order. */
  fields: string[];
  /** Values as read from the file. */
  original: RowValues;
}

export interface CsvDoc {
  lines: string[];
  eol: '\n' | '\r\n';
  /** Whether the file ended with a line break. */
  finalEol: boolean;
  /** Index of the header line, -1 if the file has none. */
  headerLine: number;
  /** Lower-case column names. */
  columns: string[];
  rows: CsvRow[];
  warnings: string[];
}

const DEFAULT_COLUMNS = ['text_id', 'icon', 'great', 'name'];
const CSV_NAME: Record<Column, string> = { icon: 'icon', great: 'great', textColor: 'text_color' };

export function unquote(v: string): string {
  if (v.length >= 2 && v.startsWith('"') && v.endsWith('"')) {
    return v.slice(1, -1).replaceAll('""', '"');
  }
  return v;
}

/** Same as the DLL: `+1` → `1`, empty → `0`; invalid text is kept so the user sees it. */
export function normalizeGreat(v: string): string {
  const t = v.trim();
  if (t === '' || t === '+0' || t === '-0') return '0';
  if (t === '+1') return '1';
  if (t === '+3') return '3';
  return t;
}

export function isGreat(v: string): v is Great {
  return (GREAT_VALUES as readonly string[]).includes(v);
}

/** `RRGGBB` / `#rrggbb` → `#RRGGBB`; empty / `none` → `none`; other text kept. */
export function normalizeColor(v: string): string {
  const t = v.trim();
  if (t === '' || t.toLowerCase() === 'none') return 'none';
  const hex = t.startsWith('#') ? t.slice(1) : t;
  if (/^[0-9a-fA-F]{6}$/.test(hex)) return `#${hex.toUpperCase()}`;
  return t;
}

export function isColor(v: string): boolean {
  return /^#[0-9A-F]{6}$/.test(v);
}

export function normalizeIcon(v: string): string {
  const t = v.trim().toLowerCase();
  return t === '' ? 'none' : t;
}

/** The DLL skips such rows entirely (the effect's text is left alone). */
export function isInert(v: RowValues): boolean {
  return v.icon === 'none' && normalizeGreat(v.great) === '0' && v.textColor === 'none';
}

export function sameValues(a: RowValues, b: RowValues): boolean {
  return a.icon === b.icon && a.great === b.great && a.textColor === b.textColor;
}

function splitFields(t: string, count: number): string[] {
  const f: string[] = [];
  let pos = 0;
  while (f.length + 1 < count) {
    const c = t.indexOf(',', pos);
    if (c < 0) break;
    f.push(t.slice(pos, c).trim());
    pos = c + 1;
  }
  f.push(t.slice(pos).trim());
  return f;
}

export function parseCsv(text: string): CsvDoc {
  const body = text.startsWith('﻿') ? text.slice(1) : text;
  const eol = body.includes('\r\n') ? '\r\n' : '\n';
  const finalEol = body.endsWith('\n');
  const lines = body.split('\n').map((l) => (l.endsWith('\r') ? l.slice(0, -1) : l));
  if (finalEol) lines.pop();

  let columns = DEFAULT_COLUMNS;
  let headerLine = -1;
  const rows: CsvRow[] = [];
  const warnings: string[] = [];
  const seen = new Map<string, number>();

  lines.forEach((line, i) => {
    const t = line.trim();
    if (t === '' || t.startsWith('#')) return;
    const f = splitFields(t, columns.length);
    if ((f[0] ?? '').toLowerCase() === 'text_id') {
      columns = t.split(',').map((h) => h.trim().toLowerCase());
      headerLine = i;
      if (columns.at(-1) !== 'name') warnings.push(`line ${i + 1}: name should be the last column`);
      return;
    }
    if (f.length < 2) return;
    const field = (name: string) => {
      const k = columns.indexOf(name);
      return k >= 0 && k < f.length ? unquote(f[k] ?? '') : '';
    };
    const id = field('text_id');
    if (!/^[+-]?\d+$/.test(id)) {
      warnings.push(`line ${i + 1}: bad id "${id}", row ignored`);
      return;
    }
    const prev = seen.get(id);
    if (prev !== undefined) {
      warnings.push(
        `line ${i + 1}: id ${id} already on line ${prev + 1} (the game uses the last one)`,
      );
    }
    seen.set(id, i);
    const great = normalizeGreat(field('great'));
    if (!isGreat(great)) warnings.push(`line ${i + 1}: great "${great}" must be -3, -1, 0, 1 or 3`);
    rows.push({
      line: i,
      id,
      name: field('name'),
      fields: f,
      original: {
        icon: normalizeIcon(field('icon')),
        great,
        textColor: normalizeColor(field('text_color')),
      },
    });
  });

  return { lines, eol, finalEol, headerLine, columns, rows, warnings };
}

function quoteIfNeeded(v: string): string {
  return /[",]/.test(v) ? `"${v.replaceAll('"', '""')}"` : v;
}

/** Columns needed to save `values`: adds text_color (before name) when it is missing and used. */
function columnsFor(doc: CsvDoc, values: readonly RowValues[]): string[] {
  const cols = [...doc.columns];
  for (const c of COLUMNS) {
    const name = CSV_NAME[c];
    if (cols.includes(name)) continue;
    const used = values.some((v, i) => {
      const row = doc.rows[i];
      return row !== undefined && v[c] !== row.original[c];
    });
    if (!used) continue;
    const at = cols.indexOf('name');
    cols.splice(at < 0 ? cols.length : at, 0, name);
  }
  return cols;
}

function csvValue(c: Column, v: RowValues): string {
  return quoteIfNeeded(v[c]);
}

/**
 * The file text with `values` (one per doc.rows entry) applied. Rows whose
 * values did not change are written exactly as they were.
 */
export function serializeCsv(doc: CsvDoc, values: readonly RowValues[]): string {
  const cols = columnsFor(doc, values);
  const reshaped = cols.length !== doc.columns.length;
  const out = [...doc.lines];

  doc.rows.forEach((row, i) => {
    const v = values[i] ?? row.original;
    if (!reshaped && sameValues(v, row.original)) return;
    const fields = cols.map((name) => {
      const k = doc.columns.indexOf(name);
      const raw = k >= 0 ? (row.fields[k] ?? '') : '';
      const c = COLUMNS.find((col) => CSV_NAME[col] === name);
      if (c === undefined) return raw;
      if (k < 0) return csvValue(c, v); // new column: always written
      return sameValues(v, row.original) || v[c] === row.original[c] ? raw : csvValue(c, v);
    });
    out[row.line] = fields.join(',');
  });

  if (reshaped) {
    const header = cols.join(',');
    if (doc.headerLine >= 0) out[doc.headerLine] = header;
    else out.splice(doc.rows[0]?.line ?? out.length, 0, header);
  }
  return out.join(doc.eol) + (doc.finalEol ? doc.eol : '');
}

export function changedCount(doc: CsvDoc, values: readonly RowValues[]): number {
  let n = 0;
  doc.rows.forEach((row, i) => {
    const v = values[i];
    if (v && !sameValues(v, row.original)) n++;
  });
  return n;
}
