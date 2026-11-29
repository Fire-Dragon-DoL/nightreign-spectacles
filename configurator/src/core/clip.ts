/**
 * Clipboard text for the grid: tab-separated cells, one line per row (what
 * Excel / Google Sheets use), so copying between this page and a spreadsheet
 * works too.
 */
import {
  type Column,
  isColor,
  isGreat,
  normalizeColor,
  normalizeGreat,
  normalizeIcon,
} from './csv.ts';

export function cellsToText(cells: readonly (readonly string[])[]): string {
  return cells.map((r) => r.join('\t')).join('\n');
}

export function textToCells(text: string): string[][] {
  const lines = text.replace(/\r\n?/g, '\n').split('\n');
  if (lines.length > 1 && lines.at(-1) === '') lines.pop();
  return lines.map((l) => l.split('\t'));
}

/** The value to store for `raw` pasted into column `col`, or undefined if it does not fit. */
export function cellValue(col: Column, raw: string): string | undefined {
  switch (col) {
    case 'icon': {
      const v = normalizeIcon(raw);
      return /^[a-z0-9_]+$/.test(v) ? v : undefined;
    }
    case 'great': {
      const v = normalizeGreat(raw);
      return isGreat(v) ? v : undefined;
    }
    case 'textColor': {
      const v = normalizeColor(raw);
      return v === 'none' || isColor(v) ? v : undefined;
    }
  }
}
