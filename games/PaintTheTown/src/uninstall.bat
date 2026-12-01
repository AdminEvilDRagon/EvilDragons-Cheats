@echo off
rem EvilDragon's Cheats - Paint the Town: puts the game's own libgodotsteam back.
setlocal
cd /d "%~dp0"
set "T=libgodotsteam.windows.template_release.x86_64.dll"
set "O=libgodotsteam.windows.template_release.x86_64.original.dll"
if not exist "%O%" goto nothing
if exist "%T%" del /q "%T%" || goto busy
ren "%O%" "%T%" || goto busy
findstr /c:"EvilDragon's Cheats" override.cfg >nul 2>&1 && del /q override.cfg
echo  The mod is removed. You can delete EvilDragon.PaintTheTownCheats.dll, install.bat, uninstall.bat and the EvilDragon folder.
pause
exit /b 0
:nothing
echo  The mod is not installed.
pause
exit /b 0
:busy
echo  Close Paint the Town first, then run uninstall.bat again.
pause
exit /b 1
