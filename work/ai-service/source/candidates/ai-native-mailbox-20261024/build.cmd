@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b %errorlevel%
pushd "%~dp0"
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /LD native_mailbox.cpp /link /OUT:native_mailbox.dll
set result=%errorlevel%
popd
exit /b %result%
