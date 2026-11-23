@echo off
rem Builds the game and its launcher and puts a testing folder together: .TESTING BUILDS\Skate 3 Community Edition
rem (skate 3.exe, config.ini, gamedata, launcher\, Launcher.bat). Run it again to refresh the folder in place: your
rem config.ini and the launcher's settings are kept. Options: tools\make_test_folder.py --help
setlocal
cd /d "%~dp0"
set "PY=python"
where py >nul 2>nul
if not errorlevel 1 set "PY=py -3"
%PY% -B tools\make_test_folder.py %*
set CODE=%ERRORLEVEL%
if not "%SKATE3_SETUP_NO_PAUSE%"=="1" pause
exit /b %CODE%
