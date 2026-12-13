@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "BF2OE_STARTUP_LOG=%~dp0build-logs\startup.log"
rem Overwrite a small per-run record, even when Python cannot start.
if not exist "%~dp0build-logs\" mkdir "%~dp0build-logs" 2>nul
> "%BF2OE_STARTUP_LOG%" echo BF2OE launcher started. Full build output: build-logs\build.log
if errorlevel 1 goto log_unavailable
call "%~dp0build-tools\select_python.cmd"
if errorlevel 1 exit /b 9009
"%BF2OE_PYTHON%" -X utf8 -u -B "%~dp0build-tools\build.py" %*
set "BF2OE_EXIT=%errorlevel%"
goto finished

:log_unavailable
set "BF2OE_EXIT=1"
echo ERROR: Cannot create the build-logs folder or startup.log. Extract to a writable folder.
goto failure_pause

:finished
>> "%BF2OE_STARTUP_LOG%" echo Launcher/build exit code: %BF2OE_EXIT%
if "%BF2OE_EXIT%"=="0" goto return
>> "%BF2OE_STARTUP_LOG%" echo If no current build.log exists, failure occurred before the build supervisor started.
echo.
type "%BF2OE_STARTUP_LOG%"
echo.
echo Startup log: "%BF2OE_STARTUP_LOG%"
echo BUILD FAILED. The original Python error, if any, is shown above.

:failure_pause
rem Automation: set BF2OE_NO_PAUSE=1 before invoking BUILD.cmd.
if "%BF2OE_NO_PAUSE%"=="1" goto return
pause

:return
endlocal & exit /b %BF2OE_EXIT%


