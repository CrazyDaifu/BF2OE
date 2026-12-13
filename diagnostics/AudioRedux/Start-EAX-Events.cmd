@echo off
setlocal
if not exist "%~dp0BF2.exe" (
  echo Copy only this launcher beside BF2.exe. Install audio components through BF2OE.
  pause
  exit /b 1
)
set "BF2AUDIO_EAX_LOG=%~dp0AudioRedux-EAX-Events-%RANDOM%-%RANDOM%.log"
echo EAX event log: "%BF2AUDIO_EAX_LOG%"
pushd "%~dp0"
"%~dp0BF2.exe" %*
set "EAX_GAME_EXIT=%ERRORLEVEL%"
popd
if not exist "%BF2AUDIO_EAX_LOG%" echo No event log was created. Check the loaded frontend and directory write access.
endlocal & exit /b %EAX_GAME_EXIT%
