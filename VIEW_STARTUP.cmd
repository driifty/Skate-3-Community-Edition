@echo off
setlocal
pushd "%~dp0"
set "STARTUP_EXE=build-vulkan-debug\viewer\Release\skate3_startup_viewer.exe"
if not exist "%STARTUP_EXE%" (
  echo Startup viewer is not built. Run BUILD_VIEWER.cmd first.
  pause
  popd
  exit /b 1
)
"%STARTUP_EXE%" %*
set "STARTUP_EXIT=%ERRORLEVEL%"
if not "%STARTUP_EXIT%"=="0" pause
popd
exit /b %STARTUP_EXIT%
