@echo off
setlocal
echo 6Reels for VODKA
echo Choose your VODKA mods folder to install 6Reels and ViceHook 0.28.1.
echo A different ViceHook.dll will be backed up inside mods\6Reels.
echo Close the game and 6Reels setup before continuing.
pwsh.exe -NoProfile -File "%~dp0Install.ps1" -UpdateViceHook
if errorlevel 1 echo Installation failed. Check the message above.
pause
