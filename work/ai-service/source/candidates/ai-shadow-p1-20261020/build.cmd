@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 1
set "SERVICE=..\ai-spatial-service-20261020"
set "ALGORITHM=..\ai-spatial-candidates-20261020"
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /I"%SERVICE%" /I"%ALGORITHM%" worker.cpp candidate_service.cpp "%SERVICE%\spatial_algorithm.cpp" "%ALGORITHM%\spatial_candidates.cpp" /Fe:candidate_worker.exe
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /O2 /W4 /WX /EHsc /MT /I"%SERVICE%" /I"%ALGORITHM%" host.cpp candidate_service.cpp "%SERVICE%\spatial_algorithm.cpp" "%ALGORITHM%\spatial_candidates.cpp" /Fe:ai_shadow_host_p1.exe
exit /b %errorlevel%
