/**
 * Writing the edited CSV back to disk. With a handle from drag & drop the file
 * is overwritten in place (Chrome asks once for permission); otherwise a save
 * dialog, or a plain download where the File System Access API is missing.
 */

const CSV_TYPE: FilePickerAcceptType = {
  description: 'CSV',
  accept: { 'text/csv': ['.csv'] },
};

export function isAbortError(err: unknown): boolean {
  return err instanceof DOMException && err.name === 'AbortError';
}

export async function writeTextFile(handle: FileSystemFileHandle, contents: string): Promise<void> {
  const writable = await handle.createWritable();
  try {
    await writable.write(contents);
  } finally {
    await writable.close();
  }
}

export async function ensureWritable(handle: FileSystemFileHandle): Promise<boolean> {
  const mode = { mode: 'readwrite' } as const;
  if ((await handle.queryPermission(mode)) === 'granted') return true;
  return (await handle.requestPermission(mode)) === 'granted';
}

/** Save as: returns the new handle, or undefined when a download was used. */
export async function saveCsvAs(
  contents: string,
  suggestedName: string,
): Promise<FileSystemFileHandle | undefined> {
  if (window.showSaveFilePicker) {
    const handle = await window.showSaveFilePicker({ suggestedName, types: [CSV_TYPE] });
    await writeTextFile(handle, contents);
    return handle;
  }
  const url = URL.createObjectURL(new Blob([contents], { type: 'text/csv' }));
  const a = document.createElement('a');
  a.href = url;
  a.download = suggestedName;
  a.click();
  setTimeout(() => URL.revokeObjectURL(url), 10_000);
  return undefined;
}
