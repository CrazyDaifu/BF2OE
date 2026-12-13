@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b %errorlevel%
pushd "%~dp0"
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /fp:strict /LD native_plan.cpp /link /OUT:native_plan.dll
set result=%errorlevel%
popd
exit /b %result%
