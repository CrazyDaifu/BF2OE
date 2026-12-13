@echo off
setlocal EnableExtensions DisableDelayedExpansion
call "%~dp0build-tools\select_python.cmd"
if errorlevel 1 exit /b 9009
"%BF2OE_PYTHON%" -X utf8 -B "%~dp0build-tools\git_update.py" %*
exit /b %errorlevel%
