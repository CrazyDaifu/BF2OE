@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2017\Community\VC\Auxiliary\Build\vcvars32.bat"
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /Febuild\windows_reset_probe.exe /Fobuild\ tests\windows_reset_probe.cpp /link /machine:x86 kernel32.lib user32.lib d3d9.lib
exit /b %errorlevel%
