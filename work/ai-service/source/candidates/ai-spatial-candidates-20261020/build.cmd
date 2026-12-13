@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /c spatial_candidates.cpp
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /c ..\ai-spatial-service-20261020\spatial_algorithm.cpp
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT tests.cpp spatial_candidates.obj spatial_algorithm.obj /Fe:candidate_tests.exe
if errorlevel 1 exit /b 1
candidate_tests.exe
exit /b %errorlevel%
