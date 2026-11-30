# Nightreign Spectacles

An Elden Ring Nightreign mod that puts **big, simple pictures in front of weapon
effects** (and relic effects), so a kid who can't read yet can tell them apart and
spot the good ones:

* every kind of effect gets its own picture: fire, lightning, ice, a heart for
  health, a shield for defense, a sword for "hit harder", a present for "free item
  at the start", ...
* a **gold star** marks great effects,
* a **red X** marks bad ones (curses / downsides),
* the effect name can also be coloured (off by default: set colours per icon in
  `spectacles.ini` or per effect in the CSVs).

![what the pictures mean](icons/legend.png)

## Install

You need [ME3](https://me3.help) (Mod Engine 3).

1. Unzip `nightreign-spectacles-<version>.zip` anywhere (not in the game folder).
2. Run **`spectacles-builder.exe`** once. It finds the game, reads its menu picture
   files and writes copies with the icons added into the mod's `files` folder.
   The game folder is never modified. Run it again after a game update.
3. Double-click **`spectacles.me3`** to start the game with the mod.

`README.txt` inside the zip has the same steps plus troubleshooting.

**Undo:** nothing to restore. The builder only reads the game archives and writes
into the mod's own `files` folder (it refuses to write anywhere inside the game
folder); start the game from Steam to play unmodded, or run `uninstall.bat` to
delete the generated files. Re-running the builder always starts from the
original archives, so it can't build on top of its own output.

## How it works

Two pieces, because the text and the pictures live in different game files:

**`spectacles.dll` (the text)** is an ME3 native. Weapon passives and relic effects
share one text table in the game (`AttachEffectName`, plus `AttachEffectName_dlc01`).
The game keeps these tables in memory in the same layout as on disk (FMG: id groups,
a table of string offsets, UTF-16 strings). A background thread finds them, and for
every effect id listed in `effects.csv` it writes a new string, e.g.

```
<img src='img://SB_Spectacles_fire' .../><img src='img://SB_Spectacles_great' .../> Improved Fire Attack Power
```

and atomically points that id's offset slot at it. It never patches game code, so it
does not depend on the game's version. Tables are recognised by their ids; the
names table is told apart from the descriptions table (same ids) by comparing them.
It also works in other languages (the icon choice is by id, not by text).
Everything it does is written to `spectacles.log`.

**`spectacles-builder.exe` (the pictures)** reads `menu/01_common_h.sblytbnd.dcx` +
`menu/01_common_h.tpf.dcx` (and the `_l` low-resolution pair) straight out of the
game's archives (RSA-wrapped BHD5 index, AES where needed, Oodle via the game's own
`oo2core_9_win64.dll`), adds one sprite sheet `SB_Spectacles` (a layout listing the
`SB_Spectacles_<icon>` sprites, copying the conventions of the game's own layouts,
plus the 1024×512 texture), re-packs them and writes them into `files/menu/`, where
ME3 loads them instead of the originals. The game's text renderer resolves
`img://` names against these sprite sheets.

### Customising

* `effects.csv` - one row per effect text id: `text_id,icon,great,text_color,name`.
  Change the `icon` (fire lightning frost holy magic poison rot blood sleep madness
  death ghost heart fp stamina sparkle wand bow hide coin shield muscle sword gift bad
  none, or any icon in `my-icons/`), set `great` to `3` for three gold stars, `1` for a
  gold star, `0` for nothing, `-1` for the red X (a bad one) or `-3` for three red X, and put `#RRGGBB` in `text_color` to colour
  that one name (`none` = the `color.<icon>` from `spectacles.ini`). Columns are read
  from the header line, so the older `text_id,icon,great,name` files still work
  (`name` must stay last). Regenerate from game data with `tools/gen_effects.py`
  (see the script's help for the inputs).
* `spectacles.ini` - `color.<icon> = #RRGGBB` per kind of effect, or `none` to keep
  the game's own colour for it (the default: no colours are set). `log = 1` writes
  `spectacles.log` (off by default).
* `powers.csv` - same format, for Dormant Powers (the boss-globe rewards such as
  "Improved Physical Damage Negation"). They are items, so their names live in the
  item-name table; the DLL recognises that table because it holds this whole list,
  and only these ids are touched. Regenerate with `tools/gen_powers.py`.
* `my-icons/` (next to the builder) - your own PNGs. `fire.png` replaces the fire
  icon, any other name (`unicorn.png`) adds a new icon usable in `effects.csv`.
  Re-run the builder afterwards; pictures are fitted to 128×128.
* `spectacles.ini` - `mode = image | text | both`, icon size and vertical offset,
  the exact `<img>` markup, colours.

## Building

```
make          # -> dist/nightreign-spectacles-<version>.zip
make test     # unit tests (C++ core with ASan/UBSan, Go builder)
make icons    # redraw the icons (python3 + Pillow); outputs are committed
```

Needs `x86_64-w64-mingw32-g++` (mingw-w64), Go ≥ 1.24 and `zip`. On Ubuntu:
`apt install g++-mingw-w64-x86-64-posix golang zip`. GitHub Actions builds the
zip on every push (see the workflow's artifacts), so no local toolchain is needed.

Layout:

| path | what |
| --- | --- |
| `dll/src/core.*` | FMG parsing, table recognition, markup (portable, unit tested) |
| `dll/src/main_win.cpp` | memory scanning and safe patching on Windows |
| `dll/tests/` | unit tests + `host_win.cpp`, a fake "game" used by `selftest.bat` |
| `builder/` | Go tool: archives, DCX, BND4, TPF, sprite layouts |
| `icons/` | `make_icons.py` draws the icons; `legend.png` is a printable poster |
| `data/effects.csv` | icon per effect |
| `mod/` | files that go in the zip as they are |

## Status / known limits

* Confirmed working in game (Nightreign 1.03.3 with The Forsaken Hollows, together
  with Seamless Co-op and 6 Player Fixes). The game keeps its loaded text tables
  with the string-list field (and string slots) turned into absolute addresses;
  the DLL handles both that and the on-disk layout.
  `spectacles.log` and `spectacles-builder.log` say exactly what was found.
* If pictures don't show (or raw `<img ...>` text shows), set `mode = text` in
  `spectacles.ini`: the gold `*` / red `X` (and any colours you set) still work without the pictures.
* "Great" is a starting opinion (attack-power ups, healing on hit, max HP, skill
  cooldown, ...). Edit `effects.csv` to taste.

## Credits

* Effect ids/names and param layouts: [Paramdex](https://github.com/soulsmods/Paramdex),
  game-data exports by ip1259.
* Archive keys and format knowledge: [Smithbox](https://github.com/vawser/Smithbox) /
  SoulsFormats, and fromsoft-formats.
* Icons: drawn by `icons/make_icons.py` for this mod.
