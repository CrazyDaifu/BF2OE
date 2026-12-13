@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
cd /d "%~dp0"
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /fp:strict worker.cpp /Fe:worker.exe /Fo:worker.obj
exit /b %errorlevel%
