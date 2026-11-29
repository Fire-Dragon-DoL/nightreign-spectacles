import {
  forwardRef,
  memo,
  useCallback,
  useEffect,
  useImperativeHandle,
  useRef,
  useState,
} from 'react';
import { cellsToText, cellValue, textToCells } from '../core/clip.ts';
import {
  COLUMNS,
  type Column,
  GREAT_VALUES,
  isColor,
  isGreat,
  type RowValues,
  sameValues,
} from '../core/csv.ts';
import { fillPlan, inRange, pastePlan, type Range, rangeHi, rangeLo } from '../core/fill.ts';
import { GREAT_ICON, ICON_LABELS } from '../core/icons.ts';
import { ColorPicker } from './ColorPicker.tsx';
import { IconPicker } from './IconPicker.tsx';
import type { Edit, OpenFile } from './state.ts';

export interface GridApi {
  copy(): void;
  paste(): void;
  clear(): void;
  hasSelection(): boolean;
}

interface Props {
  file: OpenFile;
  /** Row indices (into file.doc.rows) shown, in order. */
  view: number[];
  pictures: ReadonlyMap<string, string>;
  choices: string[];
  onEdit(edits: Edit[]): void;
  notify(msg: string): void;
  onSelectionChange?(count: number): void;
}

interface Sel {
  rows: Range;
  cols: Range;
}

type Drag =
  | { mode: 'select'; pos: number; col: number }
  | { mode: 'fill'; pos: number }
  | undefined;

type Popup = { kind: 'icon' | 'color'; pos: number; rect: DOMRect; initial?: string } | undefined;

function hit(x: number, y: number): { pos: number; col: number } | undefined {
  const el = document.elementFromPoint(x, y);
  const rowEl = el?.closest<HTMLElement>('[data-pos]');
  if (!rowEl) return undefined;
  const pos = Number(rowEl.dataset.pos);
  const colEl = el?.closest<HTMLElement>('[data-col]');
  const col = colEl ? Number(colEl.dataset.col) : -1;
  return { pos, col };
}

const COL_TITLE: Record<Column, string> = {
  icon: 'Icon',
  great: 'Great',
  textColor: 'Text colour',
};
const RESET: RowValues = { icon: 'none', great: '0', textColor: 'none' };

const GREAT_TEXT: Record<string, string> = {
  '-3': '✕✕✕',
  '-1': '✕',
  '0': '–',
  '1': '★',
  '3': '★★★',
};
const GREAT_TITLE: Record<string, string> = {
  '-3': '-3: three red X (very bad)',
  '-1': '-1: red X (bad)',
  '0': '0: nothing',
  '1': '1: gold star (great)',
  '3': '3: three gold stars (super great)',
};

export const Grid = forwardRef<GridApi, Props>(function Grid(
  { file, view, pictures, choices, onEdit, notify, onSelectionChange },
  ref,
) {
  const [sel, setSel] = useState<Sel | undefined>();
  const [drag, setDrag] = useState<Drag>();
  const [popup, setPopup] = useState<Popup>();
  const boxRef = useRef<HTMLDivElement>(null);
  const clipRef = useRef<{ text: string; cells: string[][] } | undefined>(undefined);
  const minusRef = useRef(false);
  const mouseY = useRef(0);
  const mouseX = useRef(0);

  // A new file or filter starts with nothing selected.
  // biome-ignore lint/correctness/useExhaustiveDependencies: reset on these changes only
  useEffect(() => {
    setSel(undefined);
    setPopup(undefined);
  }, [file.key, view]);

  useEffect(() => {
    onSelectionChange?.(sel ? rangeHi(sel.rows) - rangeLo(sel.rows) + 1 : 0);
  }, [sel, onSelectionChange]);

  const valueAt = useCallback(
    (pos: number, col: number): string => {
      const row = view[pos];
      const c = COLUMNS[col];
      if (row === undefined || c === undefined) return '';
      return file.values[row]?.[c] ?? '';
    },
    [file.values, view],
  );

  const edit = useCallback(
    (cells: { pos: number; col: number; value: string }[]) => {
      const edits: Edit[] = [];
      for (const { pos, col, value } of cells) {
        const row = view[pos];
        const c = COLUMNS[col];
        if (row !== undefined && c !== undefined) edits.push({ row, col: c, value });
      }
      if (edits.length > 0) onEdit(edits);
    },
    [onEdit, view],
  );

  /** Cells of the selection in column `col`, or just `pos` when it is outside the selection. */
  const targets = useCallback(
    (pos: number, col: number): number[] => {
      if (sel && inRange(sel.rows, pos) && inRange(sel.cols, col)) {
        const out: number[] = [];
        for (let p = rangeLo(sel.rows); p <= rangeHi(sel.rows); p++) out.push(p);
        return out;
      }
      return [pos];
    },
    [sel],
  );

  const setColumn = useCallback(
    (pos: number, col: number, value: string) => {
      edit(targets(pos, col).map((p) => ({ pos: p, col, value })));
    },
    [edit, targets],
  );

  const scrollToPos = useCallback((pos: number) => {
    const el = boxRef.current?.querySelector(`[data-pos="${pos}"]`);
    el?.scrollIntoView({ block: 'nearest' });
  }, []);

  // --------------------------------------------------------- clipboard -----

  const selectedCells = useCallback((): string[][] => {
    if (!sel) return [];
    const out: string[][] = [];
    for (let p = rangeLo(sel.rows); p <= rangeHi(sel.rows); p++) {
      const line: string[] = [];
      for (let c = rangeLo(sel.cols); c <= rangeHi(sel.cols); c++) line.push(valueAt(p, c));
      out.push(line);
    }
    return out;
  }, [sel, valueAt]);

  const doCopy = useCallback((): string | undefined => {
    const cells = selectedCells();
    if (cells.length === 0) return undefined;
    const text = cellsToText(cells);
    clipRef.current = { text, cells };
    const n = cells.length * (cells[0]?.length ?? 0);
    notify(n === 1 ? `Copied ${text || '(empty)'}` : `Copied ${n} cells`);
    return text;
  }, [selectedCells, notify]);

  const doPaste = useCallback(
    (cells: string[][]) => {
      if (!sel || cells.length === 0) return;
      const width = Math.max(...cells.map((r) => r.length));
      const rows = pastePlan(
        sel.rows,
        cells.map((_, i) => i),
        view.length,
      );
      const cols = pastePlan(sel.cols, [...Array(width).keys()], COLUMNS.length);
      const out: { pos: number; col: number; value: string }[] = [];
      const bad = new Set<string>();
      for (const r of rows) {
        for (const c of cols) {
          const raw = cells[r.value]?.[c.value];
          const colName = COLUMNS[c.pos];
          if (raw === undefined || colName === undefined) continue;
          const v = cellValue(colName, raw);
          if (v === undefined) bad.add(`"${raw}" in ${COL_TITLE[colName]}`);
          else out.push({ pos: r.pos, col: c.pos, value: v });
        }
      }
      edit(out);
      const last = rows.at(-1)?.pos;
      const lastCol = cols.at(-1)?.pos;
      if (last !== undefined && lastCol !== undefined) {
        setSel({
          rows: { anchor: rows[0]?.pos ?? last, focus: last },
          cols: { anchor: cols[0]?.pos ?? lastCol, focus: lastCol },
        });
      }
      if (bad.size > 0) notify(`Could not paste ${[...bad].slice(0, 3).join(', ')}`);
    },
    [sel, view.length, edit, notify],
  );

  const doClear = useCallback(() => {
    if (!sel) return;
    const out: { pos: number; col: number; value: string }[] = [];
    for (let p = rangeLo(sel.rows); p <= rangeHi(sel.rows); p++) {
      for (let c = rangeLo(sel.cols); c <= rangeHi(sel.cols); c++) {
        const name = COLUMNS[c];
        if (name) out.push({ pos: p, col: c, value: RESET[name] });
      }
    }
    edit(out);
  }, [sel, edit]);

  useImperativeHandle(
    ref,
    () => ({
      copy() {
        const text = doCopy();
        if (text !== undefined) navigator.clipboard?.writeText(text).catch(() => {});
      },
      paste() {
        if (!sel) return notify('Select where to paste first');
        if (clipRef.current) return doPaste(clipRef.current.cells);
        navigator.clipboard
          ?.readText()
          .then((t) => doPaste(textToCells(t)))
          .catch(() => notify('Nothing copied yet'));
      },
      clear: doClear,
      hasSelection: () => sel !== undefined,
    }),
    [doCopy, doPaste, doClear, sel, notify],
  );

  useEffect(() => {
    const active = () => document.activeElement === boxRef.current;
    const onCopy = (e: ClipboardEvent) => {
      if (!active()) return;
      const text = doCopy();
      if (text === undefined) return;
      e.clipboardData?.setData('text/plain', text);
      e.preventDefault();
    };
    const onCut = (e: ClipboardEvent) => {
      if (!active()) return;
      onCopy(e);
      doClear();
    };
    const onPaste = (e: ClipboardEvent) => {
      if (!active()) return;
      e.preventDefault();
      const text = e.clipboardData?.getData('text/plain') ?? '';
      const internal = clipRef.current;
      doPaste(internal && internal.text === text ? internal.cells : textToCells(text));
    };
    document.addEventListener('copy', onCopy);
    document.addEventListener('cut', onCut);
    document.addEventListener('paste', onPaste);
    return () => {
      document.removeEventListener('copy', onCopy);
      document.removeEventListener('cut', onCut);
      document.removeEventListener('paste', onPaste);
    };
  }, [doCopy, doPaste, doClear]);

  // --------------------------------------------------- mouse: select/fill --

  const dragging = drag !== undefined;
  useEffect(() => {
    if (!dragging) return;
    const box = boxRef.current;
    const track = () => {
      const r = box?.getBoundingClientRect();
      if (!r) return;
      // clamp into the list so dragging past the edge still picks the edge row
      const y = Math.min(Math.max(mouseY.current, r.top + 40), r.bottom - 4);
      const x = Math.min(Math.max(mouseX.current, r.left + 4), r.right - 20);
      const h = hit(x, y);
      if (!h) return;
      setDrag((d) => {
        if (!d) return d;
        if (d.mode === 'fill') return d.pos === h.pos ? d : { ...d, pos: h.pos };
        const col = h.col >= 0 ? h.col : d.col;
        if (d.pos === h.pos && d.col === col) return d;
        setSel((s) =>
          s ? { rows: { ...s.rows, focus: h.pos }, cols: { ...s.cols, focus: col } } : s,
        );
        return { ...d, pos: h.pos, col };
      });
    };
    const onMove = (e: MouseEvent) => {
      mouseX.current = e.clientX;
      mouseY.current = e.clientY;
      track();
    };
    // keep scrolling while the mouse is held above or below the list
    const timer = window.setInterval(() => {
      const r = box?.getBoundingClientRect();
      if (!box || !r) return;
      const top = r.top + 40;
      if (mouseY.current < top) box.scrollTop -= Math.min(40, top - mouseY.current);
      else if (mouseY.current > r.bottom) box.scrollTop += Math.min(40, mouseY.current - r.bottom);
      else return;
      track();
    }, 30);
    const onUp = () => setDrag(undefined);
    window.addEventListener('mousemove', onMove);
    window.addEventListener('mouseup', onUp);
    return () => {
      window.removeEventListener('mousemove', onMove);
      window.removeEventListener('mouseup', onUp);
      window.clearInterval(timer);
    };
  }, [dragging]);

  // Apply a fill when the fill drag ends (kept apart so it sees the final position).
  const fillRef = useRef<Drag>(undefined);
  fillRef.current = drag;
  useEffect(() => {
    if (drag?.mode !== 'fill') return;
    const onUp = () => {
      const d = fillRef.current;
      if (d?.mode !== 'fill' || !sel) return;
      const out: { pos: number; col: number; value: string }[] = [];
      for (let c = rangeLo(sel.cols); c <= rangeHi(sel.cols); c++) {
        const src: string[] = [];
        for (let p = rangeLo(sel.rows); p <= rangeHi(sel.rows); p++) src.push(valueAt(p, c));
        for (const step of fillPlan(sel.rows, src, d.pos))
          out.push({ pos: step.pos, col: c, value: step.value });
      }
      edit(out);
      if (out.length > 0) {
        const lo = Math.min(rangeLo(sel.rows), d.pos);
        const hi = Math.max(rangeHi(sel.rows), d.pos);
        setSel({
          rows: {
            anchor: d.pos < rangeLo(sel.rows) ? hi : lo,
            focus: d.pos < rangeLo(sel.rows) ? lo : hi,
          },
          cols: sel.cols,
        });
      }
    };
    window.addEventListener('mouseup', onUp, { capture: true, once: true });
    return () => window.removeEventListener('mouseup', onUp, { capture: true });
  }, [drag?.mode, sel, valueAt, edit]);

  const onMouseDown = (e: React.MouseEvent) => {
    if (e.button !== 0) return;
    const target = e.target as HTMLElement;
    mouseX.current = e.clientX;
    mouseY.current = e.clientY;
    if (target.closest('[data-fill]')) {
      e.preventDefault();
      boxRef.current?.focus();
      if (sel) setDrag({ mode: 'fill', pos: rangeHi(sel.rows) });
      return;
    }
    const h = hit(e.clientX, e.clientY);
    if (!h) return;
    const isControl = target.closest('[data-control]') !== null;
    e.preventDefault(); // no text selection while dragging; keep the keyboard focus on the grid
    boxRef.current?.focus({ preventScroll: true });
    if (h.col < 0) {
      // the id / name part of a row selects the whole row
      if (e.shiftKey && sel)
        setSel({ rows: { ...sel.rows, focus: h.pos }, cols: { anchor: 0, focus: 2 } });
      else setSel({ rows: { anchor: h.pos, focus: h.pos }, cols: { anchor: 0, focus: 2 } });
      setDrag({ mode: 'select', pos: h.pos, col: 2 });
      return;
    }
    // clicking a control inside the current selection keeps the selection, so it applies to all of it
    if (isControl && sel && inRange(sel.rows, h.pos) && inRange(sel.cols, h.col)) return;
    if (e.shiftKey && sel) {
      setSel({ rows: { ...sel.rows, focus: h.pos }, cols: { ...sel.cols, focus: h.col } });
    } else {
      setSel({ rows: { anchor: h.pos, focus: h.pos }, cols: { anchor: h.col, focus: h.col } });
    }
    if (!isControl) setDrag({ mode: 'select', pos: h.pos, col: h.col });
  };

  const openPopup = (kind: 'icon' | 'color', pos: number, initial?: string) => {
    const cell = boxRef.current?.querySelector(
      `[data-pos="${pos}"] [data-col="${kind === 'icon' ? 0 : 2}"]`,
    );
    if (!cell) return;
    const p: Popup = { kind, pos, rect: cell.getBoundingClientRect() };
    if (initial !== undefined) p.initial = initial;
    setPopup(p);
  };

  const onDoubleClick = (e: React.MouseEvent) => {
    const h = hit(e.clientX, e.clientY);
    if (!h) return;
    if (h.col === 0) openPopup('icon', h.pos);
    if (h.col === 2) openPopup('color', h.pos);
  };

  const onClick = (e: React.MouseEvent) => {
    const target = (e.target as HTMLElement).closest<HTMLElement>('[data-control]');
    if (!target) return;
    const h = hit(e.clientX, e.clientY);
    if (!h) return;
    const action = target.dataset.control;
    if (action === 'icon') openPopup('icon', h.pos);
    else if (action === 'color') openPopup('color', h.pos);
    else if (action?.startsWith('great:')) {
      setColumn(h.pos, 1, action.slice(6));
      if (!sel || !inRange(sel.rows, h.pos) || !inRange(sel.cols, 1)) {
        setSel({ rows: { anchor: h.pos, focus: h.pos }, cols: { anchor: 1, focus: 1 } });
      }
    }
  };

  // ----------------------------------------------------------- keyboard ----

  const onKeyDown = (e: React.KeyboardEvent) => {
    if (e.target !== boxRef.current) return;
    const mod = e.ctrlKey || e.metaKey;
    if (mod && e.key.toLowerCase() === 'a') {
      e.preventDefault();
      if (view.length > 0)
        setSel({ rows: { anchor: 0, focus: view.length - 1 }, cols: { anchor: 0, focus: 2 } });
      return;
    }
    if (!sel) {
      if (['ArrowDown', 'ArrowUp', 'ArrowLeft', 'ArrowRight'].includes(e.key) && view.length > 0) {
        e.preventDefault();
        setSel({ rows: { anchor: 0, focus: 0 }, cols: { anchor: 0, focus: 0 } });
      }
      return;
    }
    const lo = rangeLo(sel.rows);
    const top = sel.rows.anchor;
    const col = sel.cols.focus;
    if (mod && e.key.toLowerCase() === 'd') {
      // Excel's fill down: the top row of the selection to the rest of it
      e.preventDefault();
      const out: { pos: number; col: number; value: string }[] = [];
      for (let c = rangeLo(sel.cols); c <= rangeHi(sel.cols); c++) {
        const v = valueAt(lo, c);
        for (let p = lo + 1; p <= rangeHi(sel.rows); p++) out.push({ pos: p, col: c, value: v });
      }
      edit(out);
      return;
    }
    if (mod) return; // let copy / paste / undo through
    const page = Math.max(1, Math.floor((boxRef.current?.clientHeight ?? 400) / 36) - 1);
    const moves: Record<string, [number, number]> = {
      ArrowDown: [1, 0],
      ArrowUp: [-1, 0],
      ArrowLeft: [0, -1],
      ArrowRight: [0, 1],
      PageDown: [page, 0],
      PageUp: [-page, 0],
      Home: [-view.length, 0],
      End: [view.length, 0],
      Tab: [0, e.shiftKey ? -1 : 1],
    };
    const mv = moves[e.key];
    if (mv) {
      e.preventDefault();
      const shift = e.shiftKey && e.key !== 'Tab';
      const from = shift ? sel.rows.focus : top;
      const pos = Math.min(Math.max(from + mv[0], 0), view.length - 1);
      const c = Math.min(Math.max((shift ? sel.cols.focus : sel.cols.anchor) + mv[1], 0), 2);
      setSel(
        shift
          ? { rows: { ...sel.rows, focus: pos }, cols: { ...sel.cols, focus: c } }
          : { rows: { anchor: pos, focus: pos }, cols: { anchor: c, focus: c } },
      );
      scrollToPos(pos);
      return;
    }
    if (e.key === 'Delete' || e.key === 'Backspace') {
      e.preventDefault();
      doClear();
      return;
    }
    if (e.key === 'Escape') {
      setSel(undefined);
      return;
    }
    const c = sel.cols.anchor;
    if (e.key === 'Enter' || e.key === 'F2') {
      e.preventDefault();
      if (c === 0) openPopup('icon', top);
      if (c === 2) openPopup('color', top);
      return;
    }
    if (c === 1 || col === 1) {
      // great: type 3, 1, 0, -1, -3 (or + / - to step)
      if (e.key === '-') {
        minusRef.current = true;
        e.preventDefault();
        return;
      }
      if (['0', '1', '3'].includes(e.key)) {
        const v = minusRef.current && e.key !== '0' ? `-${e.key}` : e.key;
        minusRef.current = false;
        e.preventDefault();
        setColumn(top, 1, v);
        return;
      }
      minusRef.current = false;
    }
    if (c === 0 && /^[a-z0-9_]$/i.test(e.key)) {
      // typing a letter on an icon cell searches icons
      e.preventDefault();
      openPopup('icon', top, e.key.toLowerCase());
    }
  };

  // -------------------------------------------------------------- render ----

  const fillTo = drag?.mode === 'fill' ? drag.pos : undefined;
  const selLo = sel ? rangeLo(sel.rows) : -1;
  const selHi = sel ? rangeHi(sel.rows) : -1;
  const fillLo = fillTo === undefined ? -1 : Math.min(fillTo, selLo);
  const fillHi = fillTo === undefined ? -1 : Math.max(fillTo, selHi);
  const colLo = sel ? rangeLo(sel.cols) : -1;
  const colHi = sel ? rangeHi(sel.cols) : -1;

  const popupRow = popup ? view[popup.pos] : undefined;
  const popupValue = popupRow !== undefined ? file.values[popupRow] : undefined;
  const popupCount = popup ? targets(popup.pos, popup.kind === 'icon' ? 0 : 2).length : 0;

  return (
    <>
      {/* biome-ignore lint/a11y/noStaticElementInteractions: spreadsheet-style grid */}
      <div
        className={`grid${drag ? ' dragging' : ''}`}
        ref={boxRef}
        // biome-ignore lint/a11y/noNoninteractiveTabindex: the grid takes keyboard input
        tabIndex={0}
        onMouseDown={onMouseDown}
        onDoubleClick={onDoubleClick}
        onClick={onClick}
        onKeyDown={onKeyDown}
        data-testid="grid"
      >
        <div className="row head">
          <div className="cell id">Text id</div>
          <div className="cell icon">Icon</div>
          <div className="cell great">Great</div>
          <div className="cell color">Text colour</div>
          <div className="cell name">Effect (as shown in game)</div>
        </div>
        {view.map((rowIdx, pos) => {
          const row = file.doc.rows[rowIdx];
          const value = file.values[rowIdx];
          if (!row || !value) return null;
          const inSel = pos >= selLo && pos <= selHi;
          return (
            <Row
              key={rowIdx}
              pos={pos}
              id={row.id}
              name={row.name}
              value={value}
              original={row.original}
              pictures={pictures}
              selLo={inSel ? colLo : -1}
              selHi={inSel ? colHi : -1}
              top={inSel && pos === selLo}
              bottom={inSel && pos === selHi}
              handle={sel !== undefined && pos === selHi && !drag}
              fill={pos >= fillLo && pos <= fillHi && !inSel ? 1 : 0}
              fillCols={fillTo === undefined ? -1 : colLo * 4 + colHi}
            />
          );
        })}
        {view.length === 0 && <div className="empty">No rows match the filter.</div>}
      </div>
      {popup?.kind === 'icon' && popupValue && (
        <IconPicker
          rect={popup.rect}
          choices={choices}
          pictures={pictures}
          current={popupValue.icon}
          initial={popup.initial ?? ''}
          count={popupCount}
          onPick={(icon) => {
            setColumn(popup.pos, 0, icon);
            setPopup(undefined);
            boxRef.current?.focus();
          }}
          onClose={() => {
            setPopup(undefined);
            boxRef.current?.focus();
          }}
        />
      )}
      {popup?.kind === 'color' && popupValue && (
        <ColorPicker
          rect={popup.rect}
          current={popupValue.textColor}
          count={popupCount}
          onPick={(color) => {
            setColumn(popup.pos, 2, color);
            setPopup(undefined);
            boxRef.current?.focus();
          }}
          onClose={() => {
            setPopup(undefined);
            boxRef.current?.focus();
          }}
        />
      )}
    </>
  );
});

// ------------------------------------------------------------------ row -----

interface RowProps {
  pos: number;
  id: string;
  name: string;
  value: RowValues;
  original: RowValues;
  pictures: ReadonlyMap<string, string>;
  /** Selected columns on this row (-1 = none). */
  selLo: number;
  selHi: number;
  top: boolean;
  bottom: boolean;
  /** Show the fill handle (on the bottom row of the selection). */
  handle: boolean;
  /** Row is in the fill preview. */
  fill: 0 | 1;
  /** colLo * 4 + colHi of the fill preview, -1 when not filling. */
  fillCols: number;
}

export function Pic({
  name,
  pictures,
  size,
}: {
  name: string;
  pictures: ReadonlyMap<string, string>;
  size: number;
}) {
  if (name === 'none') return <span className="pic none" style={{ width: size, height: size }} />;
  const url = pictures.get(name);
  if (url)
    return (
      <img className="pic" src={url} alt={name} width={size} height={size} draggable={false} />
    );
  return (
    <span
      className="pic missing warn"
      style={{ width: size, height: size }}
      title={`No ${name}.png: drop the my-icons folder that has it, or pick another icon`}
    >
      ?
    </span>
  );
}

const Row = memo(function Row(p: RowProps) {
  const changed = !sameValues(p.value, p.original);
  const cellClass = (c: number) => {
    let s = '';
    if (c >= p.selLo && c <= p.selHi && p.selLo >= 0) {
      s += ' sel';
      if (p.top) s += ' t';
      if (p.bottom) s += ' b';
      if (c === p.selLo) s += ' l';
      if (c === p.selHi) s += ' r';
    }
    if (p.fill && p.fillCols >= 0 && c >= Math.floor(p.fillCols / 4) && c <= p.fillCols % 4)
      s += ' fillp';
    if (p.value[COLUMNS[c] as Column] !== p.original[COLUMNS[c] as Column]) s += ' changed';
    return s;
  };
  const icon = p.value.icon;
  const great = p.value.great;
  const color = p.value.textColor;
  const label = ICON_LABELS.get(icon);
  const marker = GREAT_ICON[great];
  return (
    <div className={`row${changed ? ' changed' : ''}`} data-pos={p.pos}>
      <div className="cell id" title={changed ? 'changed' : undefined}>
        {p.id}
      </div>
      <div
        className={`cell icon${cellClass(0)}`}
        data-col={0}
        title={label ? `${icon}: ${label}` : icon}
      >
        <Pic name={icon} pictures={p.pictures} size={26} />
        <span className="iname">{icon}</span>
        <button
          type="button"
          className="drop"
          data-control="icon"
          tabIndex={-1}
          aria-label="choose icon"
        >
          ▾
        </button>
        {p.handle && p.selHi === 0 && <span className="fill-handle" data-fill />}
      </div>
      <div className={`cell great${cellClass(1)}`} data-col={1}>
        <div
          className={`seg${isGreat(great) ? '' : ' invalid'}`}
          title={isGreat(great) ? undefined : `invalid: ${great}`}
        >
          {GREAT_VALUES.map((g) => {
            const pic = GREAT_ICON[g];
            const url = pic ? p.pictures.get(pic) : undefined;
            return (
              <button
                key={g}
                type="button"
                tabIndex={-1}
                data-control={`great:${g}`}
                className={`g${g === great ? ' on' : ''} g${g.replace('-', 'm')}`}
                title={GREAT_TITLE[g]}
                aria-pressed={g === great}
              >
                {url ? (
                  <img src={url} alt={g} width={18} height={18} draggable={false} />
                ) : (
                  GREAT_TEXT[g]
                )}
              </button>
            );
          })}
        </div>
        {p.handle && p.selHi === 1 && <span className="fill-handle" data-fill />}
      </div>
      <div className={`cell color${cellClass(2)}`} data-col={2}>
        <button
          type="button"
          className="swatch-btn"
          data-control="color"
          tabIndex={-1}
          aria-label="choose colour"
        >
          <span
            className={`swatch${isColor(color) ? '' : ' none'}`}
            style={isColor(color) ? { background: color } : undefined}
          />
        </button>
        <span className="cname">{color}</span>
        {p.handle && p.selHi === 2 && <span className="fill-handle" data-fill />}
      </div>
      <div className="cell name">
        {icon !== 'none' && !sameSign(icon, great) && (
          <Pic name={icon} pictures={p.pictures} size={20} />
        )}
        {marker && <Pic name={marker} pictures={p.pictures} size={20} />}
        <span className="nm" style={isColor(color) ? { color } : undefined}>
          {p.name}
        </span>
      </div>
    </div>
  );
});

/** The DLL skips the effect's own picture when it already is a marker of the rating's sign. */
function sameSign(icon: string, great: string): boolean {
  const g = Number(great);
  if (g > 0) return icon === 'great' || icon === 'supergreat';
  if (g < 0) return icon === 'bad' || icon === 'superbad';
  return false;
}
