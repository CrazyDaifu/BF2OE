@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0"
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT observer_timed.cpp /Fe:observer_timed.exe /Fo:observer_timed.obj /link /LARGEADDRESSAWARE
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /Oy- fixture_cluster.cpp /Fe:fixture_cluster.exe /Fo:fixture_cluster.obj /link /LARGEADDRESSAWARE
exit /b %errorlevel%
