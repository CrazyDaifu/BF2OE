@echo off
rem Caller owns setlocal. Explicit selection wins, including failures.
if defined BF2OE_PYTHON exit /b 0
if defined VIRTUAL_ENV set "BF2OE_PYTHON=%VIRTUAL_ENV%\Scripts\python.exe"
if defined BF2OE_PYTHON exit /b 0
if exist "%~dp0..\.venv\Scripts\python.exe" set "BF2OE_PYTHON=%~dp0..\.venv\Scripts\python.exe"
if defined BF2OE_PYTHON exit /b 0
for %%D in ("%LocalAppData%" "%USERPROFILE%\AppData\Local") do (
    if exist "%%~D\Python\pythoncore-3.14-64\python.exe" set "BF2OE_PYTHON=%%~D\Python\pythoncore-3.14-64\python.exe"
    if exist "%%~D\Programs\Python\Python314\python.exe" set "BF2OE_PYTHON=%%~D\Programs\Python\Python314\python.exe"
    if defined BF2OE_PYTHON exit /b 0
)
for %%P in (python.exe py.exe) do if not "%%~$PATH:P"=="" (
    set "BF2OE_PYTHON=%%~$PATH:P"
    exit /b 0
)
echo Python 3.14.3 x64 required. Set BF2OE_PYTHON to python.exe. 1>&2
exit /b 9009
