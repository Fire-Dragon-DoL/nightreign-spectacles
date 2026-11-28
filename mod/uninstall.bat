@echo off
rem Removes the icon files made by spectacles-builder.exe from this mod.
rem (Your game folder is never changed by this mod, so there is nothing to
rem restore there: to play without the mod, just start the game from Steam.)
cd /d "%~dp0"
if exist "files\menu" (
  rmdir /s /q "files\menu"
  echo Removed the mod's icon files.
) else (
  echo Nothing to remove: the icon files were not built yet.
)
if exist spectacles.log del spectacles.log
if exist spectacles-builder.log del spectacles-builder.log
echo.
echo To remove the mod completely, delete this whole folder.
pause
