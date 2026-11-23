@echo off
setlocal
cd /d "%~dp0"

rem Keep the XInput proxy as a stable loader. This script builds only the
rem independently loaded Community Edition patch-runtime DLL.
if not exist "assets\runtime\XInput1_4.dll" (
    echo Missing assets\runtime\XInput1_4.dll.
    echo Copy the approved Community Edition XInput proxy into assets\runtime first.
    exit /b 1
)

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (echo Visual Studio Build Tools 2022 are required.& exit /b 1)
for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%I"
if not defined VSINSTALL (echo Visual Studio Build Tools with the x64 C++ workload are required.& exit /b 1)
call "%VSINSTALL%\Common7\Tools\VsDevCmd.bat" -arch=x64 -host_arch=x64 >nul || exit /b 1

set "NATIVE_BUILD=%CD%\.native-build"
if exist "%NATIVE_BUILD%" rmdir /s /q "%NATIVE_BUILD%"
mkdir "%NATIVE_BUILD%" || exit /b 1
pushd "%NATIVE_BUILD%"
cl /nologo /std:c++17 /utf-8 /O2 /EHsc /W4 /WX /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DUNICODE /D_UNICODE /LD ^
    "%CD%\..\native\patch_runtime\src\dllmain.cpp" ^
    "%CD%\..\native\patch_runtime\src\logger.cpp" ^
    "%CD%\..\native\patch_runtime\src\patch_engine.cpp" ^
    "%CD%\..\native\patch_runtime\src\patch_parser.cpp" ^
    /Fe:SCEPatchRuntime.dll || (popd & exit /b 1)
cl /nologo /std:c++17 /utf-8 /O2 /EHsc /W4 /WX ^
    /I"%CD%\..\native\patch_runtime\src" ^
    "%CD%\..\native\patch_runtime\tests\patch_parser_tests.cpp" ^
    "%CD%\..\native\patch_runtime\src\patch_parser.cpp" ^
    /Fe:patch_parser_tests.exe || (popd & exit /b 1)
"%NATIVE_BUILD%\patch_parser_tests.exe" || (popd & exit /b 1)
copy /y "SCEPatchRuntime.dll" "%CD%\..\assets\runtime\SCEPatchRuntime.dll" >nul || (popd & exit /b 1)
popd
if not exist "assets\runtime\SCEPatchRuntime.dll" (
    echo Native build completed without producing SCEPatchRuntime.dll.
    exit /b 1
)
echo Native patch runtime built: assets\runtime\SCEPatchRuntime.dll
