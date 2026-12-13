@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
cd /d "%~dp0"
cl /nologo /EHsc /W4 /O2 crash_capture.cpp /Fe:crash_capture.exe /link dbghelp.lib
if errorlevel 1 exit /b %errorlevel%
cl /nologo /EHsc /W4 /O2 fixture_crash.cpp /Fe:fixture_crash.exe
exit /b %errorlevel%

