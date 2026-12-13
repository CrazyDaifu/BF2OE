@echo off
if "%~1"=="" (
  echo Drag an AudioRedux-EAX-Events log onto this file.
  pause
  exit /b 1
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Read-EAX-Events.ps1" -Path "%~1"
pause
