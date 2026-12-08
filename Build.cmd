@echo off
rem Builds vx-overlay.addon64 (ReShade 6.8 add-on, x64) with MSVC 2022. Output: build\vx-overlay.addon64
setlocal
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
pushd "%~dp0" || exit /b 1
if not exist build mkdir build
cl /nologo /W4 /O2 /EHsc /bigobj /LD /MT /std:c++17 /utf-8 /Ithird_party\reshade\include /Ithird_party\imgui /Fobuild\ vx_overlay.cpp user32.lib /link /out:build\vx-overlay.addon64
set code=%errorlevel%
popd
exit /b %code%
