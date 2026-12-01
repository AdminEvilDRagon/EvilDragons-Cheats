@echo off
rem EvilDragon's Cheats - Paint the Town installer (unofficial mod).
rem Keeps the game's real libgodotsteam as libgodotsteam.windows.template_release.x86_64.original.dll and puts the mod in its place.
setlocal
cd /d "%~dp0"
if not exist PaintTheTown.exe goto wrongdir
if not exist EvilDragon.PaintTheTownCheats.dll goto nomod
set "T=libgodotsteam.windows.template_release.x86_64.dll"
set "O=libgodotsteam.windows.template_release.x86_64.original.dll"
if not exist "%T%" goto copy
findstr /m /c:"EvilDragonCheatsProxy" "%T%" >nul 2>&1
if not errorlevel 1 goto copy
rem the current libgodotsteam is the game's own one (fresh install or after a game update)
if exist "%O%" del /q "%O%"
ren "%T%" "%O%" || goto busy
:copy
if not exist "%O%" goto noorig
copy /y EvilDragon.PaintTheTownCheats.dll "%T%" >nul || goto busy
rem the menu draws with DirectX 12 - Godot picks its renderer from override.cfg next to the exe
if exist override.cfg goto cfgthere
> override.cfg echo ; EvilDragon's Cheats - the cheat menu needs DirectX 12. uninstall.bat removes this file.
>> override.cfg echo [rendering]
>> override.cfg echo rendering_device/driver.windows="d3d12"
goto cfgdone
:cfgthere
findstr /c:"driver.windows" override.cfg >nul || (echo.& echo [rendering]& echo rendering_device/driver.windows="d3d12") >> override.cfg
:cfgdone
echo.
echo  Done! Start Paint the Town, load a save and press F1.
echo.
pause
exit /b 0
:wrongdir
echo  Put the files from the zip next to PaintTheTown.exe and run install.bat again.
pause
exit /b 1
:nomod
echo  EvilDragon.PaintTheTownCheats.dll is missing - extract the whole zip.
pause
exit /b 1
:noorig
echo  The game's libgodotsteam.windows.template_release.x86_64.dll is missing. Verify the game files in Steam, then run install.bat again.
pause
exit /b 1
:busy
echo  Close Paint the Town first, then run install.bat again.
pause
exit /b 1
