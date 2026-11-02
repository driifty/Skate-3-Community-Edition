@echo off
setlocal
pushd "%~dp0"
set "STARTUP_EXE=build-vulkan-debug\viewer\Release\skate3_startup_viewer.exe"
set "STARTUP_PRIVATE=%USERPROFILE%\Documents\Codex\private"
if not exist "%STARTUP_PRIVATE%\startup-audio" set "STARTUP_PRIVATE=%~dp0private"
set "STARTUP_AUDIO=%STARTUP_PRIVATE%\startup-audio\sk8_menu"
set "STARTUP_CAREER=%STARTUP_PRIVATE%\startup-career-progress.s3host"
set "STARTUP_FFMPEG=C:\Program Files\Topaz Labs LLC\Topaz Video"
if exist "%STARTUP_FFMPEG%\ffmpeg.exe" set "PATH=%STARTUP_FFMPEG%;%PATH%"
if not exist "%STARTUP_EXE%" (
  echo Startup viewer is not built. Run BUILD_VIEWER.cmd first.
  pause
  popd
  exit /b 1
)
"%STARTUP_EXE%" --volume 0.02 --fe-audio "%STARTUP_AUDIO%" --profile-save "%STARTUP_PRIVATE%\startup-profile-data.chunk" --settings-save "%STARTUP_PRIVATE%\startup-profile-settings.chunk" --team-save "%STARTUP_PRIVATE%\startup-team-identity.chunk" --career-progress-save "%STARTUP_CAREER%" %*
set "STARTUP_EXIT=%ERRORLEVEL%"
if not "%STARTUP_EXIT%"=="0" pause
popd
exit /b %STARTUP_EXIT%
