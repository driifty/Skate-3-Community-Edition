$ErrorActionPreference='Stop'
$projectRoot=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$cmakeCommand=Get-Command cmake -ErrorAction SilentlyContinue
if($cmakeCommand){$cmakeExe=$cmakeCommand.Source}
else{
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if(-not(Test-Path -LiteralPath $vswhere)){throw 'CMake not on PATH and Visual Studio locator is unavailable.'}
    $cmakeExe=& $vswhere -latest -products * -find 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe' | Select-Object -First 1
}
if(-not $cmakeExe){throw 'Install CMake or Visual Studio CMake tools.'}
$configure=@('-S',$projectRoot,'-B',(Join-Path $projectRoot 'build-vulkan-debug'),'-G','Visual Studio 17 2022','-A','x64',
    '-DSKATE3_BUILD_VIEWER=ON','-DSKATE3_BUILD_FEATURE_VIEWER=ON','-DSKATE3_BUILD_DECK_VIEWER=ON')
$localJoystick=Join-Path $projectRoot 'private/joystick'
if(Test-Path -LiteralPath (Join-Path $localJoystick 'skater.pat')){$configure+="-DSKATE3_JOYSTICK_DIR=$localJoystick"}
if($env:VULKAN_SDK){$configure+="-DVulkan_ROOT=$env:VULKAN_SDK"}
& $cmakeExe @configure
if($LASTEXITCODE -ne 0){exit $LASTEXITCODE}
& $cmakeExe --build (Join-Path $projectRoot 'build-vulkan-debug') --config Release --parallel 4
if($LASTEXITCODE -ne 0){exit $LASTEXITCODE}
$ctestExe=Join-Path (Split-Path $cmakeExe) 'ctest.exe'
& $ctestExe --test-dir (Join-Path $projectRoot 'build-vulkan-debug') -C Release --output-on-failure
exit $LASTEXITCODE
