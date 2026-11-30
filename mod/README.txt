NIGHTREIGN SPECTACLES
=====================
Big, simple pictures in front of weapon effects (and relic effects), so kids
who can't read yet can spot the good ones. A gold star = a great effect,
a red X = a bad one (a curse). See what-the-pictures-mean.png (print it!).


INSTALL (once)
--------------
1. Unzip this folder anywhere, e.g. Documents\nightreign-spectacles.
   (Not inside the game folder; it does not need to be.)

2. Double-click spectacles-builder.exe.
   It finds your Nightreign install, reads the game's menu picture files and
   writes copies with the icons added into the "files" folder here.
   Your game folder is NOT changed. Takes a few seconds.
   If it can't find the game, drag your game's "Game" folder (the one with
   nightreign.exe in it) onto spectacles-builder.exe.

3. Double-click spectacles.me3 to start the game with ME3.

Run spectacles-builder.exe again after a game update.


IF SOMETHING LOOKS WRONG
------------------------
* Effect names show weird text like <img src=...>  or no pictures appear:
  open spectacles.ini and set   mode = text   (stars / X as text), restart.
  For help, set   log = 1   in spectacles.ini, play, and send
  spectacles.log and spectacles-builder.log.
* Pictures are too big / too small / not lined up: change image_size and
  image_vspace in spectacles.ini.
* Want a different picture or a gold star on some effect? Easiest: open
  nightreign-spectacles-configurator.html in Chrome, drop effects.csv (or
  powers.csv) and the my-icons folder on it, pick pictures / stars / colours,
  press Save, restart the game. Or edit effects.csv by hand
  (any text editor or Excel): change the "icon" column, or set "great" to
  3 (three gold stars), 1 (gold star), 0 (nothing), -1 (red X: a bad one)
  or -3 (three red X: a very bad one).
* Want a different colour for one effect's name? Put #RRGGBB in its
  "text_color" column (none = the colour from spectacles.ini). For a whole
  kind of effect, use color.<icon> in spectacles.ini (none = game's colour).
  Names keep the game's colour unless you set one.
* Dormant Powers (the rewards in the globe a boss drops) have their own list,
  powers.csv, same columns as effects.csv.
* Your own pictures: put PNG files in the my-icons folder (see the
  README.txt there) and run spectacles-builder.exe again.
* selftest.bat checks the mod works on your PC without starting the game.

UNINSTALL / UNDO
----------------
The mod never changes your game folder. spectacles-builder.exe only READS the
game's archives and writes its own copies into the "files" folder here; ME3
uses them only when you start the game through spectacles.me3.
* Play without the mod: start the game from Steam as usual.
* Remove the icon files: run uninstall.bat (or delete files\menu).
* Remove everything: delete this folder.
Running the builder twice is safe: it always starts from the game's original
archives, never from its own output, and refuses to write inside the game
folder.
