@echo off
setlocal
cd /d "%~dp0..\.."
start "" "%CD%\build\pc\release\FatalProject.exe"
