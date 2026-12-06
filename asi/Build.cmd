@echo off
rem Builds vimenu.asi (VI Menu as a Script Hook VI plugin for larp, x64) with MSVC 2022. Output: build\vimenu.asi
rem No ReShade and no ImGui: asi\compat stands in for what the menu's sources use of them.
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
pushd "%~dp0.." || exit /b 1
if not exist build\asi mkdir build\asi
cl /nologo /W4 /O2 /EHsc /LD /MT /std:c++17 /utf-8 /bigobj /DVX_ASI=1 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Iasi\compat /Fobuild\asi\ asi\vimenu_asi.cpp user32.lib /link /out:build\vimenu.asi
set code=%errorlevel%
popd
exit /b %code%
