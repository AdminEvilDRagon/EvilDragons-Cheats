@echo off
rem Builds the Godot structure probe. Usage: build_probe.bat <entry symbol> <dll name without .dll>
rem e.g. build_probe.bat godotsteam_init libgodotsteam.windows.template_release.x86_64
setlocal
if "%~2"=="" (echo usage: build_probe.bat entry_symbol dll_name & exit /b 1)
cd /d "%~dp0"
if defined VSCMD_VER goto havevs
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
:havevs
if not exist bin\probe mkdir bin\probe
cl /nologo /O2 /MT /EHsc /std:c++20 /LD /DPROBE_ENTRY=%1 /DPROBE_ENTRY_NAME=\"%1\" /DPROBE_ORIGINAL=L\"%2.original.dll\" /Fobin\probe\ /Febin\probe\%2.dll probe.cpp user32.lib kernel32.lib || exit /b 1
echo Built bin\probe\%2.dll
