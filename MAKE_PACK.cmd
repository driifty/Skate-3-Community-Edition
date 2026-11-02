@echo off
setlocal
pushd "%~dp0"
rem Team data pack (docs\TEAM_SETUP.md): exports private\sharing\skate3-build-inputs-<commit>.zip for the other devs.
rem Inputs on this machine: the recomp build's installation (University map, joystick PATs, stock anim / state),
rem the game's data folder (db.big, miscboot.big) and private\menu\tu3-mapped.bin. Commit first: the pack records HEAD.
set "INST="
for /d %%i in ("..\recomp build\data\installations\*") do set "INST=%%~fi"
set "GAME=..\skate 3 data\game\data"
if not defined INST (
  echo No recomp installation under "..\recomp build\data\installations".
  goto failed
)
if not exist "%GAME%\big\db.big" (
  echo No game data at "%GAME%" ^(needs big\db.big^).
  goto failed
)
for /f %%h in ('git rev-parse --short HEAD') do set "COMMIT=%%h"
set "ZIP=private\sharing\skate3-build-inputs-%COMMIT%.zip"
if exist "%ZIP%" (
  echo %ZIP% already exists for this commit.
  goto failed
)
git diff --quiet HEAD || echo Note: uncommitted changes; the pack still records commit %COMMIT%.
python -B tools\private_build_bundle.py export --zip "%ZIP%" --map "%INST%\maps\University.skate" --game-data "%GAME%" --joystick "%INST%\assets\private\stock\data\joystick" --exe-image private\menu\tu3-mapped.bin
if errorlevel 1 goto failed
echo.
echo Send %ZIP% to the other devs. They import it with:
echo   python -B tools\private_build_bundle.py import --zip skate3-build-inputs-%COMMIT%.zip --replace
popd
exit /b 0
:failed
pause
popd
exit /b 1
