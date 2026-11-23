@echo off
setlocal
cd /d "%~dp0"
set "PYTHON=python"
if defined SCE_PYTHON set "PYTHON=%SCE_PYTHON%"
if not defined SCE_PYTHON if exist ".venv\Scripts\python.exe" set "PYTHON=%CD%\.venv\Scripts\python.exe"
"%PYTHON%" -c "import PyQt5.uic" >nul 2>nul || (echo Python or PyQt5 is missing. Install requirements.txt first.& exit /b 1)
if not exist generated mkdir generated
echo """Generated UI modules. Do not edit.""" > generated\__init__.py
for %%F in (ui\*.ui) do (
  set "NAME=%%~nF"
  call :compile "%%F" "%%~nF"
  if errorlevel 1 exit /b 1
)
exit /b 0
:compile
set "OUT=%~2"
set "OUT=%OUT:_=%"
"%PYTHON%" -m PyQt5.uic.pyuic "%~1" -o "generated\%OUT%ui.py"
exit /b %errorlevel%

