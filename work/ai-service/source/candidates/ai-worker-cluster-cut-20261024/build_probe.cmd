@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0"
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /fp:strict cut_probe.cpp /Fe:cut_probe.exe /Fo:cut_probe.obj /link /LARGEADDRESSAWARE
exit /b %errorlevel%
