@echo off
rem Builds DiVIne.asi. Needs Visual Studio with "Desktop development with C++".
setlocal
cd /d "%~dp0"
if not defined VSCMD_VER (
  for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -prerelease -products * -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat" >nul
)
if not exist build mkdir build
set FLAGS=/nologo /std:c++20 /O2 /MT /EHsc /utf-8 /W3 /MP /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Fobuild\
if "%1"=="test" goto test
rc /nologo /fo build\divine.res src\divine.rc || exit /b 1
cl %FLAGS% src\*.cpp build\divine.res /LD /Fe:build\DiVIne.asi /link user32.lib gdi32.lib d2d1.lib dwrite.lib ole32.lib windowscodecs.lib hid.lib cfgmgr32.lib shlwapi.lib /OPT:REF /OPT:ICF /IMPLIB:build\DiVIne.lib || exit /b 1
echo built build\DiVIne.asi
exit /b 0
:test
cl %FLAGS% tests\engine_test.cpp src\game.cpp src\systems.cpp src\parts.cpp src\missions.cpp src\util.cpp /Fe:build\engine_test.exe || exit /b 1
