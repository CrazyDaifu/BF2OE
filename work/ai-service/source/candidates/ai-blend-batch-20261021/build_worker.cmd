@echo off
setlocal
cd /d "%~dp0"
if not defined BF2OE_PYTHON set "BF2OE_PYTHON=python.exe"
"%BF2OE_PYTHON%" -B generate_kernels.py
if errorlevel 1 exit /b 1
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /Oy- blend_worker.cpp /Fe:blend_worker.exe /link /MANIFEST:EMBED /MANIFESTUAC:"level='asInvoker' uiAccess='false'"
exit /b %errorlevel%
