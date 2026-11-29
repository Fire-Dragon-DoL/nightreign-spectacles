/**
 * Excel-style helpers: selections are ranges of positions in the list of rows
 * that are currently shown (a filter may hide some rows).
 */

export interface Range {
  /** Where the selection started (stays put while extending). */
  anchor: number;
  /** Where it ends (moves with shift+click / shift+arrows / dragging). */
  focus: number;
}

export function rangeLo(r: Range): number {
  return Math.min(r.anchor, r.focus);
}

export function rangeHi(r: Range): number {
  return Math.max(r.anchor, r.focus);
}

export function inRange(r: Range | undefined, pos: number): boolean {
  return r !== undefined && pos >= rangeLo(r) && pos <= rangeHi(r);
}

export function rangePositions(r: Range): number[] {
  const out: number[] = [];
  for (let p = rangeLo(r); p <= rangeHi(r); p++) out.push(p);
  return out;
}

/**
 * Dragging the fill handle of `source` to `to`: the positions that get new
 * values, and the value each one gets. The source values repeat in order
 * (one value = copied everywhere; a, b = a, b, a, b, ...). Dragging up
 * repeats them backwards from the top of the source, like Excel.
 */
export function fillPlan<T>(
  source: Range,
  sourceValues: readonly T[],
  to: number,
): { pos: number; value: T }[] {
  const lo = rangeLo(source);
  const hi = rangeHi(source);
  const n = sourceValues.length;
  if (n === 0) return [];
  const out: { pos: number; value: T }[] = [];
  if (to > hi) {
    for (let p = hi + 1, k = 0; p <= to; p++, k++) {
      out.push({ pos: p, value: sourceValues[k % n] as T });
    }
  } else if (to < lo) {
    for (let p = lo - 1, k = 0; p >= to; p--, k++) {
      out.push({ pos: p, value: sourceValues[n - 1 - (k % n)] as T });
    }
  }
  return out;
}

/**
 * Pasting `clip` onto `target`: a single copied value fills the whole
 * selection; several copied values are pasted from the top of the selection
 * (and repeat if the selection is a multiple of them, like Excel).
 */
export function pastePlan<T>(
  target: Range,
  clip: readonly T[],
  count: number,
): { pos: number; value: T }[] {
  const n = clip.length;
  if (n === 0) return [];
  const lo = rangeLo(target);
  const size = rangeHi(target) - lo + 1;
  const len = n === 1 || size % n === 0 ? Math.max(size, n) : n;
  const out: { pos: number; value: T }[] = [];
  for (let k = 0; k < len && lo + k < count; k++) {
    out.push({ pos: lo + k, value: clip[k % n] as T });
  }
  return out;
}
