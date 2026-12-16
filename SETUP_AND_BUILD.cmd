@echo off
setlocal DisableDelayedExpansion
cd /d "%~dp0" || exit /b 1
call build-tools\select_python.cmd
if errorlevel 1 goto failed
call VERIFY.cmd
if errorlevel 1 goto failed
if /i "%~1"=="--verify-only" exit /b 0
if not "%~1"=="" goto failed
call BUILD.cmd
exit /b %errorlevel%
:failed
echo Setup failed. See docs/BUILD.md.
if not "%BF2OE_NO_PAUSE%"=="1" pause
exit /b 1
