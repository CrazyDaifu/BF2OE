@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2017\Community\VC\Auxiliary\Build\vcvars32.bat"
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /Febuild\windows_schema5_probe.exe /Fobuild\ tests\windows_schema5_probe.cpp
if errorlevel 1 exit /b 1
dumpbin /exports build\hud_corrective.dll > build\dll.exports.txt
exit /b %errorlevel%
