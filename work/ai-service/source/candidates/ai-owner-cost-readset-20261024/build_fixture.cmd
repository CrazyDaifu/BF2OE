@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b %errorlevel%
cd /d "%~dp0"
cl /nologo /O2 /W4 /WX /EHsc /GS- fixture_owner.cpp /Fe:fixture_owner.exe /link /MACHINE:X86 /LARGEADDRESSAWARE /NXCOMPAT:NO
exit /b %errorlevel%
