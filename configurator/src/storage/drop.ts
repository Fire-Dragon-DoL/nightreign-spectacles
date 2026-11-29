/**
 * Turning whatever the user dropped or picked (CSV files, the my-icons folder,
 * or the whole mod folder) into CSV texts and icon pictures.
 *
 * Everything goes through the small `Node` interface so the sorting logic can
 * be tested without a browser; adapters below wrap File System Access handles,
 * old-style FileSystemEntry objects and <input type=file> lists.
 */
import { iconNameFromFile } from '../core/icons.ts';

export interface Node {
  name: string;
  kind: 'file' | 'directory';
  /** Files only. */
  file?: () => Promise<File>;
  /** Files only, when the browser gave a writable handle (drag & drop in Chrome). */
  handle?: FileSystemFileHandle;
  /** Directories only. */
  children?: () => Promise<Node[]>;
}

export interface LoadedCsv {
  name: string;
  text: string;
  handle?: FileSystemFileHandle;
}

export interface LoadedIcons {
  folder: string;
  /** icon name → picture */
  files: Map<string, File>;
}

export interface Loaded {
  csvs: LoadedCsv[];
  icons?: LoadedIcons;
  ignored: string[];
}

const isCsv = (n: Node) => n.kind === 'file' && /\.csv$/i.test(n.name);

async function readCsv(n: Node): Promise<LoadedCsv> {
  const f = await (n.file as () => Promise<File>)();
  const out: LoadedCsv = { name: n.name, text: await f.text() };
  if (n.handle) out.handle = n.handle;
  return out;
}

async function readIcons(dir: Node, kids: Node[]): Promise<LoadedIcons | undefined> {
  const files = new Map<string, File>();
  for (const k of kids) {
    if (k.kind !== 'file' || !k.file) continue;
    const name = iconNameFromFile(k.name);
    if (name) files.set(name, await k.file());
  }
  return files.size > 0 ? { folder: dir.name, files } : undefined;
}

/**
 * Sort dropped things:
 * - `*.csv` files → CSVs,
 * - a folder with PNGs in it → the icons folder,
 * - a folder without PNGs (the mod folder) → its `*.csv` files and its
 *   `my-icons` subfolder.
 */
export async function sortDropped(nodes: Node[]): Promise<Loaded> {
  const out: Loaded = { csvs: [], ignored: [] };
  for (const n of nodes) {
    if (isCsv(n)) {
      out.csvs.push(await readCsv(n));
      continue;
    }
    if (n.kind !== 'directory' || !n.children) {
      out.ignored.push(n.name);
      continue;
    }
    const kids = await n.children();
    const icons = await readIcons(n, kids);
    if (icons) {
      out.icons = icons;
      continue;
    }
    let used = false;
    for (const k of kids) {
      if (isCsv(k)) {
        out.csvs.push(await readCsv(k));
        used = true;
      } else if (k.kind === 'directory' && k.name.toLowerCase() === 'my-icons' && k.children) {
        const sub = await readIcons(k, await k.children());
        if (sub) {
          out.icons = sub;
          used = true;
        }
      }
    }
    if (!used) out.ignored.push(`${n.name}/`);
  }
  return out;
}

// ----------------------------------------------------------- adapters ------

export function fromHandle(h: FileSystemHandle): Node {
  if (h.kind === 'file') {
    const fh = h as FileSystemFileHandle;
    return { name: h.name, kind: 'file', file: () => fh.getFile(), handle: fh };
  }
  const dh = h as FileSystemDirectoryHandle;
  return {
    name: h.name,
    kind: 'directory',
    children: async () => {
      const out: Node[] = [];
      for await (const c of dh.values()) out.push(fromHandle(c));
      return out;
    },
  };
}

export function fromEntry(e: FileSystemEntry): Node {
  if (e.isFile) {
    const fe = e as FileSystemFileEntry;
    return {
      name: e.name,
      kind: 'file',
      file: () => new Promise<File>((res, rej) => fe.file(res, rej)),
    };
  }
  const de = e as FileSystemDirectoryEntry;
  return {
    name: e.name,
    kind: 'directory',
    children: async () => {
      const reader = de.createReader();
      const out: Node[] = [];
      // readEntries returns at most 100 entries per call
      for (;;) {
        const batch = await new Promise<FileSystemEntry[]>((res, rej) =>
          reader.readEntries(res, rej),
        );
        if (batch.length === 0) break;
        out.push(...batch.map(fromEntry));
      }
      return out;
    },
  };
}

/** Files from <input type=file> (with webkitdirectory: paths are `folder/sub/file`). */
export function fromFileList(files: Iterable<File>): Node[] {
  interface Dir {
    name: string;
    files: Node[];
    dirs: Map<string, Dir>;
  }
  const root: Dir = { name: '', files: [], dirs: new Map() };
  for (const f of files) {
    const parts = (f.webkitRelativePath || f.name).split('/');
    let d = root;
    for (const p of parts.slice(0, -1)) {
      let next = d.dirs.get(p);
      if (!next) {
        next = { name: p, files: [], dirs: new Map() };
        d.dirs.set(p, next);
      }
      d = next;
    }
    d.files.push({ name: f.name, kind: 'file', file: async () => f });
  }
  const toNodes = (d: Dir): Node[] => [
    ...d.files,
    ...[...d.dirs.values()].map(
      (s): Node => ({ name: s.name, kind: 'directory', children: async () => toNodes(s) }),
    ),
  ];
  return toNodes(root);
}

/**
 * Nodes for a drop event. Must be called synchronously inside the `drop`
 * handler: the DataTransfer items are gone afterwards.
 */
export function fromDataTransfer(dt: DataTransfer): Promise<Node[]> {
  const items = [...dt.items].filter((i) => i.kind === 'file');
  const pending = items.map((item) => {
    // Grab both synchronously; prefer the handle (it can be written back).
    const handle = item.getAsFileSystemHandle?.();
    const entry = item.webkitGetAsEntry();
    const file = item.getAsFile();
    return { handle, entry, file };
  });
  return Promise.all(
    pending.map(async ({ handle, entry, file }): Promise<Node | undefined> => {
      try {
        const h = await handle;
        if (h) return fromHandle(h);
      } catch {
        // fall through to the entry
      }
      if (entry) return fromEntry(entry);
      if (file) return { name: file.name, kind: 'file', file: async () => file };
      return undefined;
    }),
  ).then((ns) => ns.filter((n): n is Node => n !== undefined));
}
