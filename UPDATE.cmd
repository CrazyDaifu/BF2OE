@echo off
setlocal EnableExtensions DisableDelayedExpansion
if not exist "%~dp0.git" (
    echo UPDATE.cmd requires a Git checkout. For ZIP edits, see GITHUB.md.
    echo Download a fresh kit from https://github.com/CrazyDaifu/BF2OE/releases/latest
    exit /b 2
)
call "%~dp0build-tools\select_python.cmd"
if errorlevel 1 exit /b 9009
"%BF2OE_PYTHON%" -X utf8 -B "%~dp0build-tools\git_update.py" %*
exit /b %errorlevel%
