@echo off
setlocal
pushd "%~dp0"
echo Skate 3 C++ collision test - not a playable game yet.
echo.
"build\Release\skate3_tests.exe"
if errorlevel 1 goto failed
echo.
"build\Release\skate3_lab.exe" --inspect-collision "private\University.s3collision"
if errorlevel 1 goto failed
echo.
echo All collision checks completed successfully.
pause
popd
exit /b 0
:failed
echo.
echo Test failed. Please share the output above.
pause
popd
exit /b 1
