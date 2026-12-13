@echo off
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0"
cl /nologo /std:c++17 /utf-8 /O2 /W4 /WX /EHsc /MT /DBF2OE_AI_BINDING_HEADER=\"live_binding.generated.hpp\" local\observer_timed.cpp /Fe:local\observer_timed.exe /Fo:local\observer_timed.obj /link /LARGEADDRESSAWARE bcrypt.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /utf-8 /O2 /W4 /WX /EHsc /MT /DBF2OE_AI_BINDING_HEADER=\"live_binding.generated.hpp\" cluster\observer_timed.cpp /Fe:cluster\observer_timed.exe /Fo:cluster\observer_timed.obj /link /LARGEADDRESSAWARE bcrypt.lib
exit /b %errorlevel%
