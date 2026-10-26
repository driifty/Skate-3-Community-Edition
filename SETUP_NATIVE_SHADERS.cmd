@echo off
setlocal
pushd "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "scripts\Setup-NativeShaders.ps1" %*
set "SETUP_EXIT=%ERRORLEVEL%"
popd
exit /b %SETUP_EXIT%
