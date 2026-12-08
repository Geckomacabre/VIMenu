@echo off
rem Builds and runs the offline check of vimenu.asi (no game): asi\test\harness.cpp. Needs build\vimenu.asi (asi\Build.cmd)
rem and a ScriptHookVI.dll: the first argument, or the VIMENU_SHVI environment variable.
rem Optional: larp's prepared game image (larp-image-b99f876b74d4a77f.dll, from larp's cache\images): the second argument,
rem or VIMENU_IMAGE. A copy is mapped (never run), so Snow and Set Cash To are checked against the real bytes.
setlocal
set SHVI=%~1
if "%SHVI%"=="" set SHVI=%VIMENU_SHVI%
set IMAGE=%~2
if "%IMAGE%"=="" set IMAGE=%VIMENU_IMAGE%
if "%SHVI%"=="" (
    echo Run.cmd: give the path of a ScriptHookVI.dll, or set VIMENU_SHVI
    exit /b 2
)
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
pushd "%~dp0..\.." || exit /b 1
if not exist build\test mkdir build\test
cl /nologo /W4 /O2 /EHsc /MT /std:c++17 /utf-8 /bigobj /DNOMINMAX /Fobuild\test\ asi\test\harness.cpp /link /out:build\test\harness.exe
if errorlevel 1 (popd & exit /b 1)
rem A copy of the plugin in a folder of its own: its ini and files land there, not beside the real one.
if exist build\test\run rmdir /s /q build\test\run
mkdir build\test\run
copy /y build\vimenu.asi build\test\run\vimenu.asi >nul
rem A small animation list, so the Emotes pages have something to show.
copy /y asi\test\anims_fixture.txt build\test\run\vimenu_anims.txt >nul
copy /y asi\test\emote_names_fixture.txt build\test\run\vimenu_emote_names.txt >nul
set IMAGE_ARG=
if not "%IMAGE%"=="" (
    copy /y "%IMAGE%" build\test\run\larp-image-b99f876b74d4a77f.dll >nul || (popd & exit /b 1)
    set IMAGE_ARG=build\test\run\larp-image-b99f876b74d4a77f.dll
)
rem First with no vimenu.ini: the defaults (only F5 opens it; the controller does not drive it).
set VIMENU_HARNESS_DEFAULTS=1
build\test\harness.exe "%SHVI%" build\test\run\vimenu.asi %IMAGE_ARG%
set code=%errorlevel%
set VIMENU_HARNESS_DEFAULTS=
rem Then opted in, so the pad can open and walk every page.
> build\test\run\vimenu.ini (
    echo [VIMenu]
    echo PadOpenButtons=0xA00
    echo ControllerDrivesMenu=1
)
build\test\harness.exe "%SHVI%" build\test\run\vimenu.asi %IMAGE_ARG%
if errorlevel 1 set code=1
cl /nologo /W4 /EHsc /MT /std:c++17 /DNOMINMAX /Fobuild\test\ asi\test\ini_test.cpp /link /out:build\test\ini_test.exe
if errorlevel 1 (popd & exit /b 1)
pushd build\test\run
..\ini_test.exe
if errorlevel 1 set code=1
popd
popd
exit /b %code%
