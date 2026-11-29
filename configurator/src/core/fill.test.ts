import { describe, expect, it } from 'vitest';
import { fillPlan, pastePlan } from './fill.ts';

describe('fillPlan', () => {
  it('copies one value down', () => {
    expect(fillPlan({ anchor: 2, focus: 2 }, ['a'], 5)).toEqual([
      { pos: 3, value: 'a' },
      { pos: 4, value: 'a' },
      { pos: 5, value: 'a' },
    ]);
  });
  it('repeats a pattern down and up', () => {
    expect(fillPlan({ anchor: 3, focus: 2 }, ['a', 'b'], 7).map((x) => x.value)).toEqual([
      'a',
      'b',
      'a',
      'b',
    ]);
    expect(fillPlan({ anchor: 2, focus: 3 }, ['a', 'b'], 0)).toEqual([
      { pos: 1, value: 'b' },
      { pos: 0, value: 'a' },
    ]);
  });
  it('does nothing inside the source', () => {
    expect(fillPlan({ anchor: 2, focus: 4 }, ['a', 'b', 'c'], 3)).toEqual([]);
  });
});

describe('pastePlan', () => {
  it('fills a selection with one value', () => {
    expect(pastePlan({ anchor: 3, focus: 1 }, ['x'], 10).map((p) => p.pos)).toEqual([1, 2, 3]);
  });
  it('pastes several values from the top, clipped to the list', () => {
    expect(pastePlan({ anchor: 8, focus: 8 }, ['a', 'b', 'c'], 10)).toEqual([
      { pos: 8, value: 'a' },
      { pos: 9, value: 'b' },
    ]);
  });
  it('repeats when the selection is a multiple', () => {
    expect(pastePlan({ anchor: 0, focus: 3 }, ['a', 'b'], 10).map((p) => p.value)).toEqual([
      'a',
      'b',
      'a',
      'b',
    ]);
  });
});
