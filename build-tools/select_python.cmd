@echo off
if defined BF2OE_PYTHON exit /b 0
set "BF2OE_TOOLS=%~dp0"
set "BF2OE_PYTHON=%~dp0..\temp\build-python\python.exe"
set "PYTHONNOUSERSITE=1"
set "PYTHONPATH="
set "PYTHONHOME="
rem prepare_python.ps1 verifies the cache against the current runtime and wheels.
powershell.exe -NoProfile -NonInteractive -Command "& (Join-Path $env:BF2OE_TOOLS 'prepare_python.ps1')"
if errorlevel 1 exit /b 1
if not exist "%BF2OE_PYTHON%" exit /b 1
exit /b 0
