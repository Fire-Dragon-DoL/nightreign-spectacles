@echo off
rem Checks that spectacles.dll works on this PC, without starting the game.
rem It fakes the game's effect text in memory and waits for the icons to appear.
cd /d "%~dp0"
extras\spectacles-selftest.exe "%~dp0."
echo.
echo (details are in spectacles.log)
pause
