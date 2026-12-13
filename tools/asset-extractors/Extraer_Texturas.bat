@echo off
title Fatal Project - Extractor de Texturas Xbox
cd /d "%~dp0..\.."
echo ====================================================================
echo   Fatal Project - Extractor de Texturas para Reescalado HD/4K
echo ====================================================================
echo.
echo Extrayendo todas las texturas del juego en:
echo   build\pc\release\textures extracted\
echo.
python "%~dp0extract_textures.py"
echo.
pause
