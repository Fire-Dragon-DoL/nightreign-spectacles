import { useCallback, useEffect, useMemo, useReducer, useRef, useState } from 'react';
import { changedCount, GREAT_VALUES, isGreat, serializeCsv } from '../core/csv.ts';
import { GREAT_ICON, iconChoices } from '../core/icons.ts';
import {
  fromDataTransfer,
  fromFileList,
  fromHandle,
  type Loaded,
  type Node,
  sortDropped,
} from '../storage/drop.ts';
import { ensureWritable, isAbortError, saveCsvAs, writeTextFile } from '../storage/files.ts';
import { BUILTIN_PICTURES } from './builtin-pictures.ts';
import { Grid, type GridApi } from './Grid.tsx';
import { type Edit, initialState, isDirty, type OpenFile, reducer } from './state.ts';

interface Pictures {
  folder: string;
  urls: Map<string, string>;
}

interface Filters {
  q: string;
  icon: string;
  great: string;
  changed: boolean;
  missing: boolean;
}

const NO_FILTER: Filters = { q: '', icon: '', great: '', changed: false, missing: false };

interface Toast {
  id: number;
  text: string;
}

let toastId = 0;

export function App() {
  const [state, dispatch] = useReducer(reducer, initialState);
  const [pictures, setPictures] = useState<Pictures | undefined>();
  const [filters, setFilters] = useState<Filters>(NO_FILTER);
  const [refresh, setRefresh] = useState(0);
  const [dragOver, setDragOver] = useState(false);
  const [toasts, setToasts] = useState<Toast[]>([]);
  const [selCount, setSelCount] = useState(0);
  const gridRef = useRef<GridApi>(null);
  const csvInput = useRef<HTMLInputElement>(null);
  const dirInput = useRef<HTMLInputElement>(null);

  const file = state.files.find((f) => f.key === state.active);
  const urls = useMemo(
    () => (pictures ? new Map([...BUILTIN_PICTURES, ...pictures.urls]) : BUILTIN_PICTURES),
    [pictures],
  );

  const notify = useCallback((text: string) => {
    const id = ++toastId;
    setToasts((t) => [...t.slice(-3), { id, text }]);
    window.setTimeout(() => setToasts((t) => t.filter((x) => x.id !== id)), 3500);
  }, []);

  // ------------------------------------------------------------ loading ----

  const accept = useCallback(
    (loaded: Loaded) => {
      const msgs: string[] = [];
      for (const csv of loaded.csvs) {
        const open = state.files.find((f) => f.name.toLowerCase() === csv.name.toLowerCase());
        if (
          open &&
          isDirty(open) &&
          !window.confirm(`${open.name} has unsaved changes. Replace it with the dropped file?`)
        ) {
          continue;
        }
        const a: Parameters<typeof dispatch>[0] = { type: 'open', name: csv.name, text: csv.text };
        if (csv.handle) a.handle = csv.handle;
        dispatch(a);
        msgs.push(csv.name);
      }
      if (loaded.icons) {
        const next = new Map<string, string>();
        for (const [name, f] of loaded.icons.files) next.set(name, URL.createObjectURL(f));
        setPictures((old) => {
          for (const u of old?.urls.values() ?? []) URL.revokeObjectURL(u);
          return { folder: loaded.icons?.folder ?? '', urls: next };
        });
        msgs.push(`${loaded.icons.files.size} pictures from ${loaded.icons.folder}`);
      }
      if (msgs.length > 0) notify(`Loaded ${msgs.join(' and ')}`);
      if (loaded.ignored.length > 0) notify(`Not used: ${loaded.ignored.join(', ')}`);
      if (msgs.length === 0 && loaded.ignored.length === 0) notify('Nothing to load');
    },
    [state.files, notify],
  );

  const load = useCallback(
    (nodes: Promise<Node[]> | Node[]) => {
      Promise.resolve(nodes)
        .then(sortDropped)
        .then(accept)
        .catch((e: unknown) => notify(`Could not read: ${String(e)}`));
    },
    [accept, notify],
  );

  useEffect(() => {
    const hasFiles = (e: DragEvent) => e.dataTransfer?.types.includes('Files') ?? false;
    let depth = 0;
    const onEnter = (e: DragEvent) => {
      if (!hasFiles(e)) return;
      depth++;
      setDragOver(true);
    };
    const onLeave = () => {
      depth = Math.max(0, depth - 1);
      if (depth === 0) setDragOver(false);
    };
    const onOver = (e: DragEvent) => {
      if (!hasFiles(e)) return;
      e.preventDefault();
      if (e.dataTransfer) e.dataTransfer.dropEffect = 'copy';
    };
    const onDrop = (e: DragEvent) => {
      if (!e.dataTransfer || !hasFiles(e)) return;
      e.preventDefault();
      depth = 0;
      setDragOver(false);
      load(fromDataTransfer(e.dataTransfer)); // must read the items right now
    };
    window.addEventListener('dragenter', onEnter);
    window.addEventListener('dragleave', onLeave);
    window.addEventListener('dragover', onOver);
    window.addEventListener('drop', onDrop);
    return () => {
      window.removeEventListener('dragenter', onEnter);
      window.removeEventListener('dragleave', onLeave);
      window.removeEventListener('dragover', onOver);
      window.removeEventListener('drop', onDrop);
    };
  }, [load]);

  const openCsv = async () => {
    if (window.showOpenFilePicker) {
      try {
        const hs = await window.showOpenFilePicker({
          multiple: true,
          types: [{ description: 'CSV', accept: { 'text/csv': ['.csv'] } }],
        });
        load(hs.map(fromHandle));
      } catch (e) {
        if (!isAbortError(e)) notify(String(e));
      }
      return;
    }
    csvInput.current?.click();
  };

  const openIcons = async () => {
    const w = window as Window & { showDirectoryPicker?: () => Promise<FileSystemDirectoryHandle> };
    if (w.showDirectoryPicker) {
      try {
        load([fromHandle(await w.showDirectoryPicker())]);
      } catch (e) {
        if (!isAbortError(e)) notify(String(e));
      }
      return;
    }
    dirInput.current?.click();
  };

  // ------------------------------------------------------------- saving ----

  const save = useCallback(
    async (f: OpenFile, as: boolean) => {
      const text = serializeCsv(f.doc, f.values);
      const n = changedCount(f.doc, f.values);
      try {
        if (!as && f.handle && (await ensureWritable(f.handle))) {
          await writeTextFile(f.handle, text);
          dispatch({ type: 'saved', key: f.key, name: f.name, text });
        } else {
          const h = await saveCsvAs(text, f.name);
          const a: Parameters<typeof dispatch>[0] = {
            type: 'saved',
            key: f.key,
            name: h?.name ?? f.name,
            text,
          };
          if (h) a.handle = h;
          dispatch(a);
        }
        notify(`Saved ${f.name}${n ? ` (${n} rows changed)` : ''}. Restart the game to see it.`);
      } catch (e) {
        if (!isAbortError(e)) notify(`Could not save: ${String(e)}`);
      }
    },
    [notify],
  );

  // ----------------------------------------------------------- keyboard ----

  useEffect(() => {
    const onKey = (e: KeyboardEvent) => {
      const mod = e.ctrlKey || e.metaKey;
      if (!mod) return;
      const k = e.key.toLowerCase();
      const t = e.target as HTMLElement;
      const inField = t.tagName === 'INPUT' || t.tagName === 'TEXTAREA' || t.tagName === 'SELECT';
      if (k === 's') {
        e.preventDefault();
        if (file) void save(file, e.shiftKey);
      } else if (!inField && k === 'z') {
        e.preventDefault();
        dispatch({ type: e.shiftKey ? 'redo' : 'undo' });
      } else if (!inField && k === 'y') {
        e.preventDefault();
        dispatch({ type: 'redo' });
      }
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [file, save]);

  const anyDirty = state.files.some(isDirty);
  useEffect(() => {
    if (!anyDirty) return;
    const onBefore = (e: BeforeUnloadEvent) => e.preventDefault();
    window.addEventListener('beforeunload', onBefore);
    return () => window.removeEventListener('beforeunload', onBefore);
  }, [anyDirty]);

  // ------------------------------------------------------------ the view ---

  const valuesRef = useRef(file?.values);
  valuesRef.current = file?.values;

  // The filter is applied when it changes, not on every edit, so rows don't
  // vanish while you are editing them (like a spreadsheet's filter).
  // biome-ignore lint/correctness/useExhaustiveDependencies: refresh re-applies on demand
  const view = useMemo(() => {
    if (!file) return [];
    const values = valuesRef.current ?? file.values;
    const q = filters.q.trim().toLowerCase();
    const out: number[] = [];
    file.doc.rows.forEach((row, i) => {
      const v = values[i];
      if (!v) return;
      if (q && !row.name.toLowerCase().includes(q) && !row.id.includes(q) && v.icon !== q) return;
      if (filters.icon && v.icon !== filters.icon) return;
      if (
        filters.great &&
        (filters.great === 'invalid' ? isGreat(v.great) : v.great !== filters.great)
      )
        return;
      if (filters.changed && v === row.original) return;
      if (filters.missing && (v.icon === 'none' || urls.has(v.icon))) return;
      out.push(i);
    });
    return out;
  }, [file?.key, file?.doc, filters, refresh, urls]);

  const usedIcons = useMemo(() => new Set(file?.values.map((v) => v.icon) ?? []), [file?.values]);
  const choices = useMemo(() => iconChoices(urls.keys(), usedIcons), [urls, usedIcons]);
  const missing = useMemo(
    () => [...usedIcons].filter((n) => n !== 'none' && !urls.has(n)),
    [usedIcons, urls],
  );

  const onEdit = useCallback(
    (edits: Edit[]) => {
      if (file) dispatch({ type: 'edit', key: file.key, edits });
    },
    [file],
  );

  const changed = file ? changedCount(file.doc, file.values) : 0;
  const filtered = JSON.stringify(filters) !== JSON.stringify(NO_FILTER);

  return (
    <div className="app">
      <header className={`top${file ? ' compact' : ''}`}>
        <div className="brand">
          <h1>
            Nightreign Spectacles <span>configurator</span>
          </h1>
          <span className="ver">v{__APP_VERSION__}</span>
        </div>
        <div className={`dropzone${dragOver ? ' over' : ''}`} data-testid="dropzone">
          <div className="drop-text">
            <strong>Drop effects.csv or powers.csv here, together with the my-icons folder.</strong>
            <span>
              Both at once is fine, or drop the whole nightreign-spectacles folder. Files you drop
              are saved back in place.
            </span>
          </div>
          <div className="drop-buttons">
            <button type="button" onClick={openCsv}>
              Open CSV…
            </button>
            <button type="button" onClick={openIcons}>
              Open icons folder…
            </button>
          </div>
          <div className="loaded">
            {pictures ? (
              <span className="chip ok">
                🖼 {pictures.folder}: {pictures.urls.size} pictures
              </span>
            ) : (
              <span className="chip">built-in pictures only: drop my-icons for the rest</span>
            )}
          </div>
        </div>
        <input
          ref={csvInput}
          type="file"
          accept=".csv,text/csv"
          multiple
          hidden
          data-testid="csv-input"
          onChange={(e) => {
            if (e.target.files) load(fromFileList([...e.target.files]));
            e.target.value = '';
          }}
        />
        <input
          ref={dirInput}
          type="file"
          multiple
          hidden
          data-testid="dir-input"
          webkitdirectory=""
          onChange={(e) => {
            if (e.target.files) load(fromFileList([...e.target.files]));
            e.target.value = '';
          }}
        />
      </header>

      {state.files.length > 0 && (
        <nav className="tabs">
          {state.files.map((f) => (
            <div key={f.key} className={`tab${f.key === state.active ? ' on' : ''}`}>
              <button type="button" onClick={() => dispatch({ type: 'activate', key: f.key })}>
                {f.name}
                {isDirty(f) ? ' •' : ''}
              </button>
              <button
                type="button"
                className="x"
                aria-label={`close ${f.name}`}
                onClick={() => {
                  if (!isDirty(f) || window.confirm(`Close ${f.name} without saving?`)) {
                    dispatch({ type: 'close', key: f.key });
                  }
                }}
              >
                ×
              </button>
            </div>
          ))}
        </nav>
      )}

      {file ? (
        <>
          <div className="toolbar">
            <button
              type="button"
              className="primary"
              onClick={() => save(file, false)}
              title="Ctrl+S"
            >
              {file.handle ? `Save ${file.name}` : 'Save…'}
            </button>
            <button type="button" onClick={() => save(file, true)} title="Ctrl+Shift+S">
              Save as…
            </button>
            <span className="sep" />
            <button
              type="button"
              onClick={() => dispatch({ type: 'undo' })}
              disabled={state.undo.length === 0}
              title="Ctrl+Z"
            >
              ↶ Undo
            </button>
            <button
              type="button"
              onClick={() => dispatch({ type: 'redo' })}
              disabled={state.redo.length === 0}
              title="Ctrl+Y"
            >
              ↷ Redo
            </button>
            <span className="sep" />
            <button
              type="button"
              onClick={() => gridRef.current?.copy()}
              disabled={selCount === 0}
              title="Ctrl+C"
            >
              Copy
            </button>
            <button
              type="button"
              onClick={() => gridRef.current?.paste()}
              disabled={selCount === 0}
              title="Ctrl+V"
            >
              Paste
            </button>
            <button
              type="button"
              onClick={() => gridRef.current?.clear()}
              disabled={selCount === 0}
              title="Delete"
            >
              Clear
            </button>
            <span className="grow" />
            <span className="stats">
              {file.doc.rows.length} rows · <b>{changed}</b> changed
              {selCount > 1 ? ` · ${selCount} selected` : ''}
            </span>
          </div>

          <div className="filters">
            <input
              type="search"
              placeholder="Search name, id or icon…"
              value={filters.q}
              onChange={(e) => setFilters({ ...filters, q: e.target.value })}
            />
            <select
              value={filters.icon}
              onChange={(e) => setFilters({ ...filters, icon: e.target.value })}
              aria-label="icon filter"
            >
              <option value="">any icon</option>
              <option value="none">none</option>
              {[...usedIcons]
                .filter((n) => n !== 'none')
                .sort()
                .map((n) => (
                  <option key={n} value={n}>
                    {n}
                  </option>
                ))}
            </select>
            <select
              value={filters.great}
              onChange={(e) => setFilters({ ...filters, great: e.target.value })}
              aria-label="great filter"
            >
              <option value="">any great</option>
              {GREAT_VALUES.map((g) => (
                <option key={g} value={g}>
                  {g} {GREAT_ICON[g] ? `(${GREAT_ICON[g]})` : '(nothing)'}
                </option>
              ))}
              <option value="invalid">invalid</option>
            </select>
            <label>
              <input
                type="checkbox"
                checked={filters.changed}
                onChange={(e) => setFilters({ ...filters, changed: e.target.checked })}
              />
              changed
            </label>
            {(missing.length > 0 || filters.missing) && (
              <label title="Icons used in the CSV with no picture in the folder">
                <input
                  type="checkbox"
                  checked={filters.missing}
                  onChange={(e) => setFilters({ ...filters, missing: e.target.checked })}
                />
                missing picture{missing.length ? ` (${missing.length})` : ''}
              </label>
            )}
            {filtered && (
              <>
                <button
                  type="button"
                  onClick={() => setRefresh((r) => r + 1)}
                  title="Apply the filter again after edits"
                >
                  ↻
                </button>
                <button type="button" onClick={() => setFilters(NO_FILTER)}>
                  Show all
                </button>
                <span className="muted">
                  {view.length} of {file.doc.rows.length}
                </span>
              </>
            )}
          </div>

          {(file.doc.warnings.length > 0 || missing.length > 0) && (
            <details className="warnings">
              <summary>
                {file.doc.warnings.length > 0 &&
                  `${file.doc.warnings.length} problem(s) in ${file.name}`}
                {file.doc.warnings.length > 0 && missing.length > 0 && ' · '}
                {missing.length > 0 && `No picture for: ${missing.join(', ')}`}
              </summary>
              <ul>
                {file.doc.warnings.map((w) => (
                  <li key={w}>{w}</li>
                ))}
              </ul>
            </details>
          )}

          <Grid
            ref={gridRef}
            file={file}
            view={view}
            pictures={urls}
            choices={choices}
            onEdit={onEdit}
            notify={notify}
            onSelectionChange={setSelCount}
          />

          <footer className="help">
            <b>Click</b> a cell, <b>Shift+click</b> or drag to select more · drag the{' '}
            <span className="fh" /> corner down to copy (like Excel) · <b>Ctrl+C / Ctrl+V</b> copy
            and paste · <b>Ctrl+D</b> fill down · <b>Enter</b> or double-click picks an icon /
            colour · type a letter to search icons · on Great type <b>3 1 0 -1 -3</b> ·{' '}
            <b>Delete</b> clears · <b>Ctrl+Z</b> undo · click the text id to select the whole row
          </footer>
        </>
      ) : (
        <div className="welcome">
          <p>
            Edit which picture, star or red X each weapon passive, relic effect or Dormant Power
            gets, then save and restart the game. Only changing the <code>my-icons</code> pictures
            needs the builder again.
          </p>
        </div>
      )}

      <div className="toasts" aria-live="polite">
        {toasts.map((t) => (
          <div key={t.id} className="toast">
            {t.text}
          </div>
        ))}
      </div>
      {dragOver && <div className="drop-overlay">Drop to load</div>}
    </div>
  );
}
