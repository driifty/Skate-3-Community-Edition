param(
    [Parameter(Mandatory=$true)][string]$GameData,
    [Parameter(Mandatory=$true)][string]$RustRoot,
    [Parameter(Mandatory=$true)][string]$InstalledPrivate,
    [string]$Python='python',
    [string]$Translator,
    [string]$ShaderBundle,
    [switch]$Build
)
$ErrorActionPreference='Stop'
$projectRoot=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$GameData=(Resolve-Path -LiteralPath $GameData).Path
$RustRoot=(Resolve-Path -LiteralPath $RustRoot).Path
$InstalledPrivate=(Resolve-Path -LiteralPath $InstalledPrivate).Path
function Run([string]$Exe,[string[]]$Arguments){
    & $Exe @Arguments
    if($LASTEXITCODE -ne 0){throw "$Exe failed with exit code $LASTEXITCODE"}
}
if(-not(Test-Path -LiteralPath (Join-Path $GameData 'big/shaders_final.big'))){throw '-GameData must contain big/shaders_final.big'}
Run $Python @('-B','-c','import PIL; print("Python/Pillow ready")')
if($env:VULKAN_SDK){$env:PATH=(Join-Path $env:VULKAN_SDK 'Bin')+';'+$env:PATH}
foreach($tool in @('spirv-cross','spirv-dis','spirv-val')){
    if(-not(Get-Command $tool -ErrorAction SilentlyContinue)){throw "$tool is missing; install the Vulkan SDK shader tools and add them to PATH"}
}
$cmake=Get-Command cmake -ErrorAction SilentlyContinue
if($cmake){$cmakeExe=$cmake.Source}else{
    $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    if(-not(Test-Path -LiteralPath $vswhere)){throw 'Install CMake / Visual Studio CMake tools'}
    $cmakeExe=& $vswhere -latest -products * -find 'Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe' | Select-Object -First 1
}
if(-not $cmakeExe){throw 'CMake not found'}
Push-Location -LiteralPath $projectRoot
try{
    $stage=Join-Path $projectRoot ('private/shader-setup/'+[guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path (Join-Path $stage 'src/generated') -Force | Out-Null
    if(-not $ShaderBundle){
        if(-not $Translator){
            $bootstrap=Join-Path $projectRoot 'build-shader-tools'
            # Match the newest installed Visual Studio (2022 = 17, 2026 = 18), or the existing bootstrap cache.
            $generator='Visual Studio 17 2022'
            $cache=Join-Path $bootstrap 'CMakeCache.txt'
            $cached=if(Test-Path -LiteralPath $cache){Select-String -LiteralPath $cache -Pattern '^CMAKE_GENERATOR:INTERNAL=(.+)$' | Select-Object -First 1}
            if($cached){$generator=$cached.Matches[0].Groups[1].Value.Trim()}
            else{
                $vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
                $vsVersion=if(Test-Path -LiteralPath $vswhere){& $vswhere -latest -products * -property installationVersion | Select-Object -First 1}
                if($vsVersion -match '^18\.'){$generator='Visual Studio 18 2026'}
            }
            Run $cmakeExe @('-S',$projectRoot,'-B',$bootstrap,'-G',$generator,'-A','x64',
                '-DSKATE3_BUILD_VIEWER=ON','-DSKATE3_BUILD_DECK_VIEWER=OFF','-DSKATE3_BUILD_FEATURE_VIEWER=OFF')
            Run $cmakeExe @('--build',$bootstrap,'--config','Release','--target','skate3_xenos_translate','--parallel','4')
            $Translator=Join-Path $bootstrap 'viewer/renderer/Release/skate3_xenos_translate.exe'
        }
        # shader_math requires external output: never writes raw game listings to tracked source.
        $ShaderBundle=Join-Path ([IO.Path]::GetTempPath()) ('skate3-shaders-'+[guid]::NewGuid().ToString('N'))
        Run $Python @('-B','tools/shader_math.py',$GameData,'--all','--out',$ShaderBundle,'--translator',$Translator)
    }
    $inputs=Join-Path $stage 'character-native-inputs.json'
    Run $Python @('-B','tools/export_character_inputs.py',$RustRoot,$InstalledPrivate,$inputs)
    $generated=Join-Path $stage 'src/generated'
    Run $Python @('-B','tools/generate_character_shader.py',$ShaderBundle,$inputs,(Join-Path $generated 'character_native.glsl'),(Join-Path $stage 'character-native.s3matx'))
    Run $Python @('-B','tools/generate_world_shader.py',$ShaderBundle,(Join-Path $generated 'world_native.glsl'))
    Run $Python @('-B','tools/generate_shadow_shader.py',$ShaderBundle,(Join-Path $generated 'shadow_native.glsl'))
    # Install the paired source/sidecar only after every generator passed. Prior outputs
    # remain in this private setup history when regenerating; no source/reference edits.
    New-Item -ItemType Directory -Force 'src/generated' | Out-Null
    foreach($name in @('character_native.glsl','world_native.glsl','world_native.json','shadow_native.glsl','shadow_native.json')){
        $destination=Join-Path $projectRoot ('src/generated/'+$name)
        if(Test-Path -LiteralPath $destination){Copy-Item -LiteralPath $destination -Destination (Join-Path $stage ('previous-'+$name))}
        Copy-Item -LiteralPath (Join-Path $generated $name) -Destination $destination
    }
    foreach($name in @('character-native-inputs.json','character-native.s3matx','character-native.json')){
        $destination=Join-Path $projectRoot ('private/'+$name)
        if(Test-Path -LiteralPath $destination){Copy-Item -LiteralPath $destination -Destination (Join-Path $stage ('previous-'+$name))}
        Copy-Item -LiteralPath (Join-Path $stage $name) -Destination $destination
    }
    Write-Output "Native shaders ready; provenance/history: $stage"
    Write-Output "Shader translation bundle: $ShaderBundle"
    if($Build){& (Join-Path $PSScriptRoot 'Build-Viewer.ps1');if($LASTEXITCODE -ne 0){throw 'Viewer build/tests failed'}}
}finally{Pop-Location}
