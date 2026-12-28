@echo off
setlocal EnableDelayedExpansion
cd /d "%~dp0"

echo === RobRunCheat build ===
echo.

REM ---------- 1. VS Developer Environment ----------
set "VSFOUND="
if defined VCINSTALLDIR set "VSFOUND=1"

if not defined VSFOUND (
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if not exist "!VSWHERE!" (
        echo [HIBA] vswhere.exe nem talalhato: !VSWHERE!
        echo        Telepitsd a Visual Studio 2019/2022-t "Desktop development with C++" workloadkal.
        exit /b 1
    )
    for /f "usebackq tokens=*" %%i in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
    if not defined VSINSTALL (
        echo [HIBA] Visual Studio C++ workload nem talalhato.
        echo        Telepitsd a "Desktop development with C++" workloadot.
        exit /b 1
    )
    if not exist "!VSINSTALL!\VC\Auxiliary\Build\vcvars64.bat" (
        echo [HIBA] vcvars64.bat nem talalhato: !VSINSTALL!\VC\Auxiliary\Build\
        exit /b 1
    )
    echo [env] VS: !VSINSTALL!
    call "!VSINSTALL!\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
    if errorlevel 1 (
        echo [HIBA] vcvars64.bat futtatasa nem sikerult.
        exit /b 1
    )
)

REM ---------- 2. WDK ----------
set "WDKBASE=%ProgramFiles(x86)%\Windows Kits\10"
if not exist "%WDKBASE%" (
    echo [HIBA] WDK nem talalhato: %WDKBASE%
    echo        Telepitsd a Windows Driver Kit-et (WDK 10).
    exit /b 1
)

set "WDKVER="
for /d %%d in ("%WDKBASE%\Include\10.*") do (
    if exist "%%d\km\ntifs.h" set "WDKVER=%%~nxd"
)
if not defined WDKVER (
    echo [HIBA] WDK include nem talalhato: %WDKBASE%\Include\10.*\km\ntifs.h
    echo        Telepitsd a WDK-t, vagy ellenorizd hogy van-e ntifs.h.
    exit /b 1
)
set "INC=%WDKBASE%\Include\%WDKVER%\km"
set "LIB=%WDKBASE%\Lib\%WDKVER%\km\x64"
echo [env] WDK: %WDKVER%

REM ---------- 3. fajlok ----------
if not exist "src\driver\EacBypassDrv.c"    (echo [HIBA] src\driver\EacBypassDrv.c hianyzik && exit /b 1)
if not exist "src\driver\EacBypassDrv.h"    (echo [HIBA] src\driver\EacBypassDrv.h hianyzik && exit /b 1)
if not exist "src\cheat\main.cpp"           (echo [HIBA] src\cheat\main.cpp hianyzik && exit /b 1)
if not exist "src\cheat\resolver.cpp"       (echo [HIBA] src\cheat\resolver.cpp hianyzik && exit /b 1)
if not exist "src\cheat\resolver.hpp"       (echo [HIBA] src\cheat\resolver.hpp hianyzik && exit /b 1)
if not exist "src\cheat\mem.hpp"            (echo [HIBA] src\cheat\mem.hpp hianyzik && exit /b 1)
if not exist "src\cheat\signer.hpp"         (echo [HIBA] src\cheat\signer.hpp hianyzik && exit /b 1)
if not exist "src\cheat\overlay.hpp"        (echo [HIBA] src\cheat\overlay.hpp hianyzik && exit /b 1)
if not exist "src\resource.rc"              (echo [HIBA] src\resource.rc hianyzik && exit /b 1)

echo.
echo [1/4] driver
cl /c /nologo /GS- /Gz /W4 /WX /std:c++17 /I"%INC%" /I src\driver ^
   src\driver\EacBypassDrv.c || goto :fail
if not exist "EacBypassDrv.obj" (echo [HIBA] EacBypassDrv.obj nem jott letre && goto :fail)
link /nologo /DRIVER /SUBSYSTEM:NATIVE /OUT:src\EacBypassDrv.sys ^
   EacBypassDrv.obj "%LIB%\ntoskrnl.lib" "%LIB%\hal.lib" "%LIB%\wdmsec.lib" || goto :fail
del EacBypassDrv.obj >nul 2>&1

echo [2/4] resources
pushd src & rc /nologo /fo resource.res resource.rc || (popd & goto :fail) & popd || goto :fail

echo [3/4] cheat
cl /nologo /std:c++17 /EHsc /W4 /O2 /DUNICODE /D_UNICODE ^
   src\cheat\main.cpp src\cheat\resolver.cpp src\resource.res ^
   /I src\cheat /I src\driver ^
   /Fe:RobRunCheat.exe ^
   user32.lib d2d1.lib dwrite.lib d3d11.lib dxgi.lib wintrust.lib crypt32.lib advapi32.lib psapi.lib || goto :fail

if not exist "RobRunCheat.exe" (echo [HIBA] RobRunCheat.exe nem jott letre && goto :fail)

echo [4/4] done.
echo.
echo   RobRunCheat.exe ??? futtasd admin-kent.
echo.
dir /b RobRunCheat.exe src\EacBypassDrv.sys
echo.
exit /b 0

:fail
echo.
echo === BUILD HIBA ===
echo A fenti hibauzenet az ok. Ha 'cl' vagy 'link' hianyzik,
echo a vcvars64.bat nem futott le ??? nezd az [env] sorokat.
exit /b 1