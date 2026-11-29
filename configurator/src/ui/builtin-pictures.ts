/**
 * The 28 built-in pictures (icons/png, drawn by icons/make_icons.py), inlined
 * into the page. They are in the game whatever is in my-icons, so they are
 * shown even before a folder is dropped; pictures from the folder replace them
 * (same as the builder does).
 */
const files = import.meta.glob<string>('../../../icons/png/*.png', {
  eager: true,
  query: '?inline',
  import: 'default',
});

export const BUILTIN_PICTURES: ReadonlyMap<string, string> = new Map(
  Object.entries(files).map(([path, url]) => [path.slice(path.lastIndexOf('/') + 1, -4), url]),
);
