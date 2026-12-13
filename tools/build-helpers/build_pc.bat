@echo off
setlocal
set "ROOT=%~dp0..\.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"

call "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\VsDevCmd.bat" -arch=amd64 -host_arch=amd64 >nul
set "PATH=%ROOT%\extern\toolchains\llvm\bin;C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"

cd /d "%ROOT%"
cmake --preset release
if errorlevel 1 exit /b 1
cmake --build --preset release --target FatalProject FatalProject_code -j 4
if errorlevel 1 exit /b 1

echo.
echo Compilacion PC completada: %ROOT%\build\pc\release\FatalProject.exe (+ FatalProject.dll)
