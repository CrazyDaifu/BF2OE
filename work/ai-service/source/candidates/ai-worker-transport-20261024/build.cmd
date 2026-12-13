@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
cd /d "%~dp0"
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /fp:strict local_worker.cpp /Fe:local_worker.exe /Fo:local_worker.obj /link /LARGEADDRESSAWARE
if errorlevel 1 exit /b %errorlevel%
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /fp:strict cluster_worker.cpp /Fe:cluster_worker.exe /Fo:cluster_worker.obj /link /LARGEADDRESSAWARE
exit /b %errorlevel%
