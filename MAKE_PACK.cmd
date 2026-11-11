@echo off
setlocal
pushd "%~dp0"
rem Team data pack (docs\TEAM_SETUP.md): exports private\sharing\skate3-build-inputs-<commit>.zip for the other devs.
rem Inputs on this machine: the recomp build's installation (joystick PATs, stock anim / state / camera), the game's
rem data folder (the retail .bigs the game reads: worlds, Edit Skater, menus; copied unchanged), the Xenia DLC packs
rem and private\menu\tu3-mapped.bin. Commit first: the pack records HEAD. About 4.5 GB (the retail .bigs).
set "INST="
for /d %%i in ("..\recomp build\data\installations\*") do set "INST=%%~fi"
set "GAME=..\skate 3 data\game\data"
set "DLC=..\..\xbox modding\Skate_3_DLC_(Xenia)\0000000000000000\454108E6\00000002"
set "DLC_ARG="
if exist "%DLC%\" (set DLC_ARG=--dlc "%DLC%") else echo Note: no DLC packs at "%DLC%"; the pack leaves the DLC out.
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
python -B tools\private_build_bundle.py export --zip "%ZIP%" --game-data "%GAME%" --joystick "%INST%\assets\private\stock\data\joystick" --exe-image private\menu\tu3-mapped.bin %DLC_ARG%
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
