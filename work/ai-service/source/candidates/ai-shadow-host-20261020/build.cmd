@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
set "SERVICE=..\ai-spatial-service-20261020"
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /I"%SERVICE%" host.cpp "%SERVICE%\spatial_algorithm.cpp" "%SERVICE%\spatial_service.cpp" "%SERVICE%\shadow_consumer.cpp" /Fe:ai_shadow_host.exe
if errorlevel 1 exit /b 1
copy /y "%SERVICE%\spatial_worker.exe" spatial_worker.exe >nul
exit /b %errorlevel%
