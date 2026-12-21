@echo off
setlocal
set "ROOT=%~dp0..\.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"

set "PC_BUILD=%ROOT%\build\pc\release"
set "REL_ROOT=%ROOT%\build\release"
set "WIN_PKG=%REL_ROOT%\FatalProject-Windows-x64"
set "STAGE_ROOT=%REL_ROOT%\_stage"
set "STAGE_PKG=%STAGE_ROOT%\FatalProject-Windows-x64"
set "WIN_ZIP=%REL_ROOT%\FatalProject-Windows-x64.zip"
set "SDK=%ROOT%\extern\xbox-xbe-recomp"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
for /d %%v in ("%VSDIR%\VC\Redist\MSVC\1*") do for /d %%c in ("%%v\x64\Microsoft.VC*.CRT") do set "VCRUNTIME=%%c"
if not exist "%VCRUNTIME%\vcruntime140.dll" (
    echo ERROR: Visual C++ CRT redistributable not found.
    exit /b 1
)

if not exist "%PC_BUILD%\FatalProject.exe" (
    call "%~dp0build_pc.bat" || exit /b 1
)
if not exist "%PC_BUILD%\FatalProject.dll" (
    call "%~dp0build_pc.bat" || exit /b 1
)

echo Packaging clean standalone Windows ZIP via staging folder...
if exist "%STAGE_ROOT%" rd /s /q "%STAGE_ROOT%"
if exist "%WIN_ZIP%" del /q "%WIN_ZIP%"
mkdir "%STAGE_PKG%\config" "%STAGE_PKG%\saves" "%STAGE_PKG%\textures" "%STAGE_PKG%\textures extracted" "%STAGE_PKG%\mods"

rem Precompiled standalone runtime (no compiler needed: user picks ROM and plays immediately)
copy /y "%PC_BUILD%\FatalProject.exe" "%STAGE_PKG%\" >nul
copy /y "%PC_BUILD%\FatalProject.dll" "%STAGE_PKG%\" >nul
copy /y "%PC_BUILD%\dxcompiler.dll" "%STAGE_PKG%\" >nul
copy /y "%PC_BUILD%\dxil.dll" "%STAGE_PKG%\" >nul
for %%f in (msvcp140 vcruntime140 vcruntime140_1) do copy /y "%VCRUNTIME%\%%f.dll" "%STAGE_PKG%\" >nul

rem Licenses & quickstart README
if exist "%ROOT%\LICENSE" copy /y "%ROOT%\LICENSE" "%STAGE_PKG%\LICENSE" >nul
if exist "%ROOT%\THIRD_PARTY.txt" copy /y "%ROOT%\THIRD_PARTY.txt" "%STAGE_PKG%\THIRD_PARTY.txt" >nul
if exist "%SDK%\THIRD_PARTY.txt" copy /y "%SDK%\THIRD_PARTY.txt" "%STAGE_PKG%\THIRD_PARTY_SDK.txt" >nul
copy /y "%ROOT%\README.md" "%STAGE_PKG%\README.md" >nul

rem Refresh unpacked folder in-place without deleting user ROM / config / saves if present
if not exist "%WIN_PKG%\config" mkdir "%WIN_PKG%\config"
if not exist "%WIN_PKG%\saves" mkdir "%WIN_PKG%\saves"
if not exist "%WIN_PKG%\textures" mkdir "%WIN_PKG%\textures"
if not exist "%WIN_PKG%\textures extracted" mkdir "%WIN_PKG%\textures extracted"
if not exist "%WIN_PKG%\mods" mkdir "%WIN_PKG%\mods"
copy /y "%STAGE_PKG%\*.*" "%WIN_PKG%\" >nul 2>&1

rem Copy signed Android 10+ 64-bit APK beside the Windows zip
if exist "%ROOT%\build\android\FatalProject-Android-arm64.apk" (
    copy /y "%ROOT%\build\android\FatalProject-Android-arm64.apk" "%REL_ROOT%\FatalProject-Android-arm64.apk" >nul
)

rem Create clean GitHub Release ZIP from staging folder (guaranteed zero ROM/saves/logs)
tar.exe -a -c -f "%WIN_ZIP%" -C "%STAGE_ROOT%" "FatalProject-Windows-x64"
if errorlevel 1 exit /b 1
rd /s /q "%STAGE_ROOT%"

echo.
echo ====================================================================
echo   GitHub Release artifacts ready in: %REL_ROOT%
echo     - FatalProject-Windows-x64.zip
echo     - FatalProject-Android-arm64.apk
echo ====================================================================
