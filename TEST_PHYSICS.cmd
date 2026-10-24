@echo off
setlocal
pushd "%~dp0"
echo Skate 3 C++ native-body probes - not a playable game yet.
echo These are synthetic regression checks, not Xbox captures.
echo.
"build\Release\skate3_physics_tests.exe"
if errorlevel 1 goto failed
"build\Release\skate3_rotation_tests.exe"
if errorlevel 1 goto failed
"build\Release\skate3_body_tests.exe"
if errorlevel 1 goto failed
"build\Release\skate3_contact_tests.exe"
if errorlevel 1 goto failed
"build\Release\skate3_contact_build_tests.exe"
if errorlevel 1 goto failed
echo.
echo All physics probe checks completed successfully.
pause
popd
exit /b 0
:failed
echo.
echo Test failed. Please share the output above.
pause
popd
exit /b 1
