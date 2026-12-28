@echo off
setlocal EnableDelayedExpansion
cd /d "%~dp0"

REM 1. cl on PATH? (CI: ilammy/msvc-dev-cmd; local: prior vcvars)
where cl >nul 2>&1
if errorlevel 1 (
    echo cl not on PATH, resolving vcvars64.bat ...
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if not exist "%VSWHERE%" (
        echo [ERROR] vswhere.exe not found
        exit /b 1
    )
    set "VCVARS="
    for /f "usebackq tokens=*" %%i in (`call "%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find "VC\Auxiliary\Build\vcvars64.bat"`) do set "VCVARS=%%i"
    if not defined VCVARS (
        echo [ERROR] vcvars64.bat not found via vswhere
        exit /b 1
    )
    if not exist "%VCVARS%" (
        echo [ERROR] vcvars64.bat missing: %VCVARS%
        exit /b 1
    )
    call "%VCVARS%"
    where cl >nul 2>&1 || (echo [ERROR] cl still not on PATH & exit /b 1)
) else (
    echo cl on PATH:
    where cl
)

REM 2. WDK — pushd first, iterate relative to avoid (x86) inside for-loop parens
set "WDKBASE=%ProgramFiles(x86)%\Windows Kits\10"
if not exist "%WDKBASE%\Include" exit /b 1

set "WDKVER="
pushd "%WDKBASE%\Include"
if errorlevel 1 exit /b 1
for /d %%d in (10.*) do if exist "%%d\km\fltKernel.h" set "WDKVER=%%~nxd"
popd

if not defined WDKVER (
    echo [ERROR] WDK km headers not found
    exit /b 1
)
echo WDK: !WDKVER!

set "INC=%WDKBASE%\Include\!WDKVER!\km"
set "LIB=%WDKBASE%\Lib\!WDKVER!\km\x64"

echo === DRIVER ===
cl /c /nologo /GS- /Gz /W4 /D_AMD64_ /D_WIN64 /I"!INC!" /I src\driver src\driver\EacBypassDrv.c
if errorlevel 1 exit /b 1
link /nologo /DRIVER /SUBSYSTEM:NATIVE /OUT:src\EacBypassDrv.sys EacBypassDrv.obj "!LIB!\ntoskrnl.lib" "!LIB!\hal.lib" "!LIB!\wdmsec.lib"
if errorlevel 1 exit /b 1
del EacBypassDrv.obj >nul 2>&1
if not exist "src\EacBypassDrv.sys" exit /b 1

echo === RESOURCE ===
pushd src
rc /nologo /fo resource.res resource.rc
if errorlevel 1 (popd & exit /b 1)
popd

echo === CHEAT ===
cl /nologo /std:c++17 /EHsc /W4 /O2 /DUNICODE /D_UNICODE ^
    src\cheat\main.cpp src\cheat\resolver.cpp src\resource.res ^
    /I src\cheat /I src\driver /I src\shared /Fe:RobRunCheat.exe ^
    user32.lib d2d1.lib dwrite.lib d3d11.lib dxgi.lib wintrust.lib mssip32.lib crypt32.lib advapi32.lib ntdll.lib psapi.lib ^
    /link /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup
if errorlevel 1 exit /b 1
if not exist RobRunCheat.exe exit /b 1
echo BUILD OK