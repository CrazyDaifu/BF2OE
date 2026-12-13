@echo off
setlocal DisableDelayedExpansion
cd /d "%~dp0" || exit /b 1
call build-tools\select_python.cmd
if errorlevel 1 goto failed
"%BF2OE_PYTHON%" -X utf8 -B build-tools\setup_build.py %*
if errorlevel 1 goto failed
if /i "%~1"=="--setup-only" exit /b 0
if /i "%~1"=="--help" exit /b 0
set "BF2OE_PYTHON=%CD%\.venv\Scripts\python.exe"
call VERIFY.cmd
if errorlevel 1 goto failed
call BUILD.cmd
exit /b %errorlevel%
:failed
echo Setup failed. See HOTFIX.md.
if not "%BF2OE_NO_PAUSE%"=="1" pause
exit /b 1
