import { describe, expect, it } from 'vitest';
import { cellsToText, cellValue, textToCells } from './clip.ts';

describe('clipboard', () => {
  it('round-trips TSV and drops the trailing newline spreadsheets add', () => {
    expect(textToCells('fire\t1\r\nheart\t-3\r\n')).toEqual([
      ['fire', '1'],
      ['heart', '-3'],
    ]);
    expect(
      cellsToText([
        ['a', 'b'],
        ['c', 'd'],
      ]),
    ).toBe('a\tb\nc\td');
  });

  it('validates per column', () => {
    expect(cellValue('icon', ' Fire ')).toBe('fire');
    expect(cellValue('icon', '')).toBe('none');
    expect(cellValue('icon', 'two words')).toBeUndefined();
    expect(cellValue('great', '+1')).toBe('1');
    expect(cellValue('great', '2')).toBeUndefined();
    expect(cellValue('great', 'fire')).toBeUndefined();
    expect(cellValue('textColor', 'ff8800')).toBe('#FF8800');
    expect(cellValue('textColor', '')).toBe('none');
    expect(cellValue('textColor', 'red')).toBeUndefined();
  });
});
