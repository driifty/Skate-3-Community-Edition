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
# Reuse the generator an existing build directory was configured with; otherwise
# match the newest installed Visual Studio (2022 = 17, 2026 = 18).
$generator='Visual Studio 17 2022'
$cache=Join-Path $projectRoot 'build-vulkan-debug/CMakeCache.txt'
$cached=if(Test-Path -LiteralPath $cache){Select-String -LiteralPath $cache -Pattern '^CMAKE_GENERATOR:INTERNAL=(.+)$' | Select-Object -First 1}
if($cached){$generator=$cached.Matches[0].Groups[1].Value.Trim()}
else{
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $vsVersion=if(Test-Path -LiteralPath $vswhere){& $vswhere -latest -products * -property installationVersion | Select-Object -First 1}
    if($vsVersion -match '^18\.'){$generator='Visual Studio 18 2026'}
}
$configure=@('-S',$projectRoot,'-B',(Join-Path $projectRoot 'build-vulkan-debug'),'-G',$generator,'-A','x64',
    '-DSKATE3_BUILD_VIEWER=ON','-DSKATE3_BUILD_FEATURE_VIEWER=ON','-DSKATE3_BUILD_DECK_VIEWER=ON')
$localJoystick=Join-Path $projectRoot 'private/joystick'
if(Test-Path -LiteralPath (Join-Path $localJoystick 'skater.pat')){$configure+="-DSKATE3_JOYSTICK_DIR=$localJoystick"}
# The team pack's inputs (docs/TEAM_SETUP.md): the missions runtime needs the local Lua 5.1.5 source (the deck viewer is
# built with missions, like the source machine), and the stock / scoring tests read the imported stock data and db.big.
if(Test-Path -LiteralPath (Join-Path $projectRoot 'private/third-party/lua-5.1.5/src/lua.h')){$configure+='-DSKATE3_BUILD_MISSIONS=ON'}
if(Test-Path -LiteralPath (Join-Path $projectRoot 'private/stock/data/anim/OnBoard.abin')){$configure+="-DSKATE3_STOCK_ASSET_ROOT=$projectRoot"}
$localDb=Join-Path $projectRoot 'private/game-data/big/db.big'
if(Test-Path -LiteralPath $localDb){$configure+="-DSKATE3_SCORING_DB=$localDb"}
if($env:VULKAN_SDK){$configure+="-DVulkan_ROOT=$env:VULKAN_SDK"}
& $cmakeExe @configure
if($LASTEXITCODE -ne 0){exit $LASTEXITCODE}
& $cmakeExe --build (Join-Path $projectRoot 'build-vulkan-debug') --config Release --parallel 4
if($LASTEXITCODE -ne 0){exit $LASTEXITCODE}
$ctestExe=Join-Path (Split-Path $cmakeExe) 'ctest.exe'
& $ctestExe --test-dir (Join-Path $projectRoot 'build-vulkan-debug') -C Release --output-on-failure
exit $LASTEXITCODE
