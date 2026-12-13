@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2017\Community\VC\Auxiliary\Build\vcvars32.bat"
if errorlevel 1 exit /b 1
rem No import library output, input, deletion, or alternate import-library path.
link /nologo /dll /machine:x86 /out:build\hud_corrective.dll /NOIMPLIB /pdb:build\hud_corrective.pdb /def:src\exports.def build\diagnostic_dll.obj build\transaction.obj build\live_stubs.obj kernel32.lib bcrypt.lib
if errorlevel 1 exit /b 1
dumpbin /exports build\hud_corrective.dll > build\dll.exports.txt
if errorlevel 1 exit /b 1
dumpbin /imports build\hud_corrective.dll > build\dll.imports.txt
exit /b %errorlevel%
