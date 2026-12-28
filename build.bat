@echo off
setlocal EnableDelayedExpansion
cd /d "%~dp0"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "!VSWHERE!" (
    for /f "usebackq tokens=*" %%i in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
)
if defined VSINSTALL if exist "!VSINSTALL!\VC\Auxiliary\Build\vcvars64.bat" call "!VSINSTALL!\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
where cl >nul 2>&1 || (echo [ERROR] cl not found & exit /b 1)

set "WDKBASE=%ProgramFiles(x86)%\Windows Kits\10"
set "WDKVER="
for /d %%d in ("!WDKBASE!\Include\10.*") do if exist "%%d\km\ntifs.h" set "WDKVER=%%~nxd"

if not defined WDKVER (
    echo [ERROR] WDK km headers not found under !WDKBASE!\Include
    exit /b 1
)

set "INC=!WDKBASE!\Include\!WDKVER!\km"
set "LIB=!WDKBASE!\Lib\!WDKVER!\km\x64"
echo WDK: !WDKVER!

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
    /I src\cheat /I src\driver /Fe:RobRunCheat.exe ^
    user32.lib d2d1.lib dwrite.lib d3d11.lib dxgi.lib wintrust.lib mssip32.lib crypt32.lib advapi32.lib ntdll.lib psapi.lib ^
    /link /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup
if errorlevel 1 exit /b 1
if not exist RobRunCheat.exe exit /b 1
echo BUILD OK