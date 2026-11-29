# Nightreign Spectacles configurator

One HTML page (`nightreign-spectacles-configurator.html`) to edit `effects.csv`
and `powers.csv` without a spreadsheet. It runs straight from disk (`file://`)
in Chrome; nothing is uploaded anywhere.

## Using it

1. Open `nightreign-spectacles-configurator.html` in Chrome.
2. Drop `effects.csv` (or `powers.csv`) **and** the `my-icons` folder on the
   page, both at once if you like. Dropping the whole `nightreign-spectacles`
   folder works too: it picks up both CSVs and `my-icons`. The buttons
   _Open CSV…_ / _Open icons folder…_ do the same.
3. Edit, then **Save** (Ctrl+S). A dropped file is written back in place
   (Chrome asks once for permission); otherwise a save dialog opens.
4. Restart the game. Only changes to the pictures in `my-icons` need
   `spectacles-builder.exe` again.

Per row you set the **icon** (picker with search, or `none`), **great**
(−3 three red X, −1 red X, 0 nothing, 1 star, 3 three stars) and **text
colour** (`#RRGGBB` or `none`). The last column previews the effect name with
its pictures and colour, like in the game.

Spreadsheet-style editing:

| Action           | How                                                                                                                                       |
| ---------------- | ----------------------------------------------------------------------------------------------------------------------------------------- |
| Select           | click a cell; Shift+click or drag for more; click the text id for the whole row; Ctrl+A for everything shown                              |
| Copy down (fill) | drag the small square at the selection's corner down (or up); several selected rows repeat as a pattern                                   |
| Fill down        | Ctrl+D copies the top row of the selection into the rest of it                                                                            |
| Copy / paste     | Ctrl+C / Ctrl+V (or the toolbar buttons); one copied value pastes into every selected cell; works with Excel / Sheets too (tab-separated) |
| Pick an icon     | double-click, Enter, the ▾ button, or start typing its name                                                                               |
| Great            | click a button, or type `3`, `1`, `0`, `-1`, `-3`                                                                                         |
| Clear            | Delete (icon none, great 0, colour none)                                                                                                  |
| Undo / redo      | Ctrl+Z / Ctrl+Y                                                                                                                           |

The filter row (search, icon, great, changed, missing picture) narrows the
list; fill and paste then only touch the rows shown. The filter is applied when
you change it, so rows don't disappear while you edit them (↻ re-applies it).

Saving keeps the file as it was: comments, header, names and line endings stay;
only changed rows are rewritten. Old files without a `text_color` column get one
only when a colour is set.

## Developing

Vite + React + TypeScript, built into one self-contained HTML file with
`vite-plugin-singlefile` (same setup as Nightreign Buildrocket). Needs Node 22
and pnpm.

```
pnpm install
pnpm dev          # dev server
pnpm build        # → dist/nightreign-spectacles-configurator.html
pnpm check        # lint, typecheck, unit tests, build, e2e (Chrome over file://)
```

- `src/core/`: pure logic, no DOM (CSV read/write matching `dll/src/core.cpp`
  `parse_effects`, fill/paste plans, clipboard cells, icon names). Unit tests
  next to the code, including a byte-for-byte round trip of `data/*.csv`.
- `src/storage/`: drag & drop / folder reading and saving (File System Access
  API, with fallbacks).
- `src/ui/`: React.
- The 28 built-in pictures (`icons/png`) are inlined, so they show without a
  folder; pictures from the dropped folder replace them, like the builder does.
  Icon meanings come from `icons/make_icons.py` (a test keeps them in sync) and
  `icons/extra_icons.txt`.
