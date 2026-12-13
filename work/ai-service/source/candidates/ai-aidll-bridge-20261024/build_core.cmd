@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat"
if errorlevel 1 exit /b %errorlevel%
pushd "%~dp0"
cl /nologo /std:c++17 /O2 /W4 /WX /GS- /GR- /Oi /Zl /c bridge_core.cpp
if errorlevel 1 exit /b %errorlevel%
link /nologo /DLL /NOENTRY /NODEFAULTLIB /MACHINE:X86 /SAFESEH:NO /DYNAMICBASE /OUT:bridge_core.dll bridge_core.obj
set result=%errorlevel%
popd
exit /b %result%
