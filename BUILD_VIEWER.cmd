@echo off
setlocal
pushd "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "scripts\Build-Viewer.ps1"
set "VIEWER_EXIT=%ERRORLEVEL%"
if not "%VIEWER_EXIT%"=="0" pause
popd
exit /b %VIEWER_EXIT%
