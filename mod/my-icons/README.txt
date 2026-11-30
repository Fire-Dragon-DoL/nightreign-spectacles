This folder comes with all the built-in icons, so you can see their names
(fire.png, heart.png, great.png = the gold star, bad.png = the red X, ...).
Leaving them here changes nothing.

It also comes with extra icons (helmet.png, flamesword.png, weakdodge.png,
...). The builder adds them as new icons, so you can write their names
(helmet, flamesword, ...) in the icon column of effects.csv or powers.csv.
They are all shown in what-the-pictures-mean.png.

Put your own pictures here as PNG files, then run spectacles-builder.exe again.

* fire.png, heart.png, great.png, ... (same name as a built-in icon)
  replaces that icon. The names are listed in effects.csv's header and in
  what-the-pictures-mean.png.
* any other name, e.g. unicorn.png, adds a new icon called "unicorn".
  Use it by writing unicorn in the icon column of effects.csv.

File names: only letters, digits and _ (no spaces). Any size works; the
picture is shrunk to fit 128x128. Square pictures with a transparent
background look best.

After adding or changing pictures: run spectacles-builder.exe, then restart
the game. (Changing only effects.csv does not need the builder.)
