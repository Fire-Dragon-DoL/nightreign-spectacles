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
  open spectacles.ini and set   mode = text   (colours only), restart.
  Then please look at spectacles.log and spectacles-builder.log.
* Pictures are too big / too small / not lined up: change image_size and
  image_vspace in spectacles.ini.
* Want a different picture or a gold star on some effect? Edit effects.csv
  (any text editor or Excel): change the "icon" column, or set "great" to 1.
* selftest.bat checks the mod works on your PC without starting the game.

The mod only changes text and menu pictures, only on your PC, and ME3 keeps
the game offline. Uninstall: just stop using spectacles.me3.
