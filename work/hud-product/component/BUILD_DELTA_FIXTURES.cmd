@echo off
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2017\Community\VC\Auxiliary\Build\vcvars32.bat"
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /Itests\fake_d3d9 /Febuild\corrective_apply_test.exe /Fobuild\ tests\corrective_apply_test.cpp
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /Febuild\whole_batch_policy_test.exe /Fobuild\ tests\whole_batch_policy_test.cpp
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /MT /O2 /W4 /EHsc /Febuild\windows_corrective_parser.exe /Fobuild\ build\windows_corrective_parser.cpp
exit /b %errorlevel%
