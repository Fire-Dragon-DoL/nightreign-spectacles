import extraIconsTxt from '../../../icons/extra_icons.txt?raw';

/**
 * Icon names and what they mean. The built-ins are the ICONS / MEANING lists of
 * icons/make_icons.py (a test keeps them in sync); the extra icons come from
 * icons/extra_icons.txt, written by icons/make_extra_icons.py.
 */
export const BUILTIN_ICONS: readonly [string, string][] = [
  ['fire', 'Fire'],
  ['lightning', 'Lightning'],
  ['frost', 'Ice / frost'],
  ['holy', 'Holy light'],
  ['magic', 'Magic crystal'],
  ['poison', 'Poison'],
  ['rot', 'Scarlet rot'],
  ['blood', 'Bleeding'],
  ['sleep', 'Sleep'],
  ['madness', 'Madness'],
  ['death', 'Death'],
  ['ghost', 'Ghost helpers'],
  ['heart', 'Health (HP)'],
  ['fp', 'Magic juice (FP)'],
  ['stamina', 'Run more (stamina)'],
  ['sparkle', 'Special power'],
  ['wand', 'Spells'],
  ['bow', 'Bows & throwing'],
  ['hide', 'Sneaky'],
  ['coin', 'Money & treasure'],
  ['shield', 'Defense'],
  ['muscle', 'Stronger stats'],
  ['sword', 'Hit harder'],
  ['gift', 'Free item at start'],
  ['bad', 'BAD! (a curse)'],
  ['great', 'GREAT pick!'],
  ['superbad', 'VERY BAD!'],
  ['supergreat', 'SUPER GREAT pick!'],
];

/** Picture shown for each `great` value (settings great_icon, ... in spectacles.ini). */
export const GREAT_ICON: Record<string, string> = {
  '3': 'supergreat',
  '1': 'great',
  '-1': 'bad',
  '-3': 'superbad',
};

export function parseIconList(text: string): [string, string][] {
  const out: [string, string][] = [];
  for (const line of text.split(/\r?\n/)) {
    if (line === '' || line.startsWith('#')) continue;
    const tab = line.indexOf('\t');
    if (tab < 0) out.push([line.trim(), '']);
    else out.push([line.slice(0, tab).trim(), line.slice(tab + 1).trim()]);
  }
  return out;
}

export const EXTRA_ICONS: readonly [string, string][] = parseIconList(extraIconsTxt);

/** Known meaning of an icon, '' if it is the user's own. */
export const ICON_LABELS: ReadonlyMap<string, string> = new Map([...BUILTIN_ICONS, ...EXTRA_ICONS]);

/**
 * The builder's rule for my-icons/*.png: the file name (without .png) is the
 * icon name; only letters, digits and _ . Returns undefined for other files.
 */
export function iconNameFromFile(fileName: string): string | undefined {
  const m = /^([A-Za-z0-9_]+)\.png$/i.exec(fileName);
  return m?.[1]?.toLowerCase();
}

/**
 * Icons to offer: every built-in and extra icon, then the user's own ones
 * from the folder, then names used in the CSV that exist nowhere (so they can
 * still be seen and copied).
 */
export function iconChoices(folderIcons: Iterable<string>, usedInCsv: Iterable<string>): string[] {
  const out: string[] = [];
  const seen = new Set<string>(['none']);
  const add = (n: string) => {
    if (!seen.has(n)) {
      seen.add(n);
      out.push(n);
    }
  };
  for (const [n] of BUILTIN_ICONS) add(n);
  for (const [n] of EXTRA_ICONS) add(n);
  for (const n of [...folderIcons].sort()) add(n);
  for (const n of [...usedInCsv].sort()) add(n);
  return out;
}
