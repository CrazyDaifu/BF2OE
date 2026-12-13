@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0"
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /Oy- fixture_joint.cpp /Fe:fixture_joint.exe /link /LARGEADDRESSAWARE /NXCOMPAT:NO
exit /b %errorlevel%
