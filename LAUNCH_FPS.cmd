@echo off
rem Frame-rate test launch (scripts\Launch-Fps.ps1): the newest deck viewer build, uncapped, controller on, frame timing
rem logged to private\fps-logs and summarised when the game closes. Extra arguments go to the viewer, e.g.
rem   LAUNCH_FPS.cmd --vsync                     cap at the display refresh, to compare
rem   set SKATE3_PRESENT_MODE=immediate          then LAUNCH_FPS.cmd (or mailbox / fifo / fifo_relaxed)
setlocal
pushd "%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "scripts\Launch-Fps.ps1" %*
set "VIEWER_EXIT=%ERRORLEVEL%"
pause
popd
exit /b %VIEWER_EXIT%
