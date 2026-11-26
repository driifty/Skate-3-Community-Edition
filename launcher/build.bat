@echo off
setlocal
cd /d "%~dp0"
set "PYTHON=python"
if defined SCE_PYTHON set "PYTHON=%SCE_PYTHON%"
if not defined SCE_PYTHON if exist ".venv\Scripts\python.exe" set "PYTHON=%CD%\.venv\Scripts\python.exe"
"%PYTHON%" --version >nul 2>nul || (echo Python is missing or the selected virtual environment is broken.& exit /b 1)
"%PYTHON%" -c "import PyQt5, filelock, packaging, prompt_toolkit, PyInstaller" || (echo Build dependencies are missing.& exit /b 1)
if exist "build" rmdir /s /q "build"
if exist "dist" rmdir /s /q "dist"
if exist "dist" (
    echo Existing dist is locked. Close Skate 3 Community Edition and run the build again.
    exit /b 1
)
call "%~dp0build_native.bat" || exit /b 1
call "%~dp0compile_ui.bat" || exit /b 1
"%PYTHON%" -m pytest -p no:cacheprovider --basetemp=.test-tmp || exit /b 1
rem build.bat onefile: the Community Edition game folder's launcher, one file (dist\launcher.exe, launcher_onefile.spec)
set "SPEC=launcher.spec"
set "BUILT=dist\Skate3CommunityEdition"
if /i "%~1"=="onefile" (
    set "SPEC=launcher_onefile.spec"
    set "BUILT=dist\launcher.exe"
)
"%PYTHON%" -m PyInstaller --noconfirm "%SPEC%" || exit /b 1
if exist "build" rmdir /s /q "build"
if exist ".native-build" rmdir /s /q ".native-build"
if exist ".pytest_cache" rmdir /s /q ".pytest_cache"
if exist ".test-tmp" rmdir /s /q ".test-tmp"
echo Build complete: %BUILT%

