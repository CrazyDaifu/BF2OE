@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /c spatial_algorithm.cpp spatial_service.cpp shadow_consumer.cpp consumer_tests.cpp
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT worker.cpp spatial_algorithm.obj spatial_service.obj /Fe:spatial_worker.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT demo.cpp spatial_algorithm.obj spatial_service.obj shadow_consumer.obj consumer_tests.obj /Fe:demo.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT orphan_test.cpp spatial_algorithm.obj spatial_service.obj /Fe:orphan_test.exe
if errorlevel 1 exit /b 1
demo.exe --self-test
if errorlevel 1 exit /b 1
demo.exe --consumer-test
exit /b %errorlevel%
