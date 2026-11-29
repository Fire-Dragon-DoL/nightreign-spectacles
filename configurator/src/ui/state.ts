import { type Column, type CsvDoc, parseCsv, type RowValues } from '../core/csv.ts';

export interface OpenFile {
  /** Stable id for tabs and undo entries. */
  key: string;
  name: string;
  doc: CsvDoc;
  /** Current values, one per doc.rows entry. Unchanged rows keep their object. */
  values: RowValues[];
  /** Values when the file was loaded or last saved. */
  saved: RowValues[];
  handle?: FileSystemFileHandle;
}

export interface Edit {
  row: number;
  col: Column;
  value: string;
}

interface Snapshot {
  key: string;
  values: RowValues[];
}

export interface State {
  files: OpenFile[];
  active: string | undefined;
  undo: Snapshot[];
  redo: Snapshot[];
}

export type Action =
  | { type: 'open'; name: string; text: string; handle?: FileSystemFileHandle }
  | { type: 'close'; key: string }
  | { type: 'activate'; key: string }
  | { type: 'edit'; key: string; edits: Edit[] }
  | { type: 'undo' }
  | { type: 'redo' }
  | { type: 'saved'; key: string; name: string; text: string; handle?: FileSystemFileHandle };

export const initialState: State = { files: [], active: undefined, undo: [], redo: [] };

const UNDO_LIMIT = 200;
let nextKey = 1;

function loadFile(
  name: string,
  text: string,
  handle?: FileSystemFileHandle,
): Omit<OpenFile, 'key'> {
  const doc = parseCsv(text);
  const values = doc.rows.map((r) => r.original);
  const f: Omit<OpenFile, 'key'> = { name, doc, values, saved: values };
  if (handle) f.handle = handle;
  return f;
}

function replaceFile(s: State, key: string, f: OpenFile): OpenFile[] {
  return s.files.map((x) => (x.key === key ? f : x));
}

export function isDirty(f: OpenFile): boolean {
  return f.values.some((v, i) => v !== f.saved[i]);
}

export function reducer(s: State, a: Action): State {
  switch (a.type) {
    case 'open': {
      // Opening a file with the same name replaces it (the caller asks first if it has changes).
      const same = s.files.find((f) => f.name.toLowerCase() === a.name.toLowerCase());
      const key = same?.key ?? `f${nextKey++}`;
      const f: OpenFile = { key, ...loadFile(a.name, a.text, a.handle) };
      const files = same ? replaceFile(s, key, f) : [...s.files, f];
      return {
        files,
        active: key,
        undo: s.undo.filter((u) => u.key !== key),
        redo: s.redo.filter((u) => u.key !== key),
      };
    }
    case 'close': {
      const files = s.files.filter((f) => f.key !== a.key);
      const active = s.active === a.key ? files[0]?.key : s.active;
      return {
        files,
        active,
        undo: s.undo.filter((u) => u.key !== a.key),
        redo: s.redo.filter((u) => u.key !== a.key),
      };
    }
    case 'activate':
      return { ...s, active: a.key };
    case 'edit': {
      const f = s.files.find((x) => x.key === a.key);
      if (!f) return s;
      const values = [...f.values];
      let changed = false;
      for (const e of a.edits) {
        const old = values[e.row];
        if (!old || old[e.col] === e.value) continue;
        const next = { ...old, [e.col]: e.value };
        // Going back to the saved value restores the saved object, so "dirty" clears.
        const saved = f.saved[e.row];
        values[e.row] =
          saved &&
          saved.icon === next.icon &&
          saved.great === next.great &&
          saved.textColor === next.textColor
            ? saved
            : next;
        changed = true;
      }
      if (!changed) return s;
      return {
        ...s,
        files: replaceFile(s, f.key, { ...f, values }),
        undo: [...s.undo, { key: f.key, values: f.values }].slice(-UNDO_LIMIT),
        redo: [],
      };
    }
    case 'undo':
    case 'redo': {
      const from = a.type === 'undo' ? s.undo : s.redo;
      const snap = from.at(-1);
      if (!snap) return s;
      const f = s.files.find((x) => x.key === snap.key);
      if (!f) return s;
      const back = { key: f.key, values: f.values };
      const rest = from.slice(0, -1);
      return {
        files: replaceFile(s, f.key, { ...f, values: snap.values }),
        active: f.key,
        undo: a.type === 'undo' ? rest : [...s.undo, back],
        redo: a.type === 'undo' ? [...s.redo, back] : rest,
      };
    }
    case 'saved': {
      const f = s.files.find((x) => x.key === a.key);
      if (!f) return s;
      // Re-read what was written: "changed" marks are now relative to the file on disk.
      // Row order and count stay the same, so undo history still applies.
      const doc = parseCsv(a.text);
      const values = doc.rows.map((r, i) => {
        const cur = f.values[i];
        return cur && sameRow(cur, r.original) ? cur : r.original;
      });
      const next: OpenFile = { ...f, name: a.name, doc, values, saved: values };
      if (a.handle) next.handle = a.handle;
      return { ...s, files: replaceFile(s, f.key, next) };
    }
  }
}

function sameRow(a: RowValues, b: RowValues): boolean {
  return a.icon === b.icon && a.great === b.great && a.textColor === b.textColor;
}
