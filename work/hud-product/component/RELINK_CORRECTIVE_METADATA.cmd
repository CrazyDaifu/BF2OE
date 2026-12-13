@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2017\Community\VC\Auxiliary\Build\vcvars32.bat"
if errorlevel 1 exit /b 1
link /nologo /dll /machine:x86 /out:build\hud_corrective.dll /implib:build\hud_corrective.lib /pdb:build\hud_corrective.pdb /def:src\exports.def build\diagnostic_dll.obj build\transaction.obj build\live_stubs.obj kernel32.lib bcrypt.lib
if errorlevel 1 exit /b 1
dumpbin /exports build\hud_corrective.dll > build\dll.exports.txt
exit /b %errorlevel%
