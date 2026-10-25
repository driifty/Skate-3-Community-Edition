param(
    [ValidateSet('Map','Physics','Features')][string]$Mode='Map',
    [string]$Map,
    [string]$Corpus,
    [uint32]$Case=4169,
    [uint64]$Frames=0,
    [switch]$Validation
)
$ErrorActionPreference='Stop'
$projectRoot=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$buildRoot=Join-Path $projectRoot 'build-vulkan-debug'
$exe=if($Mode -eq 'Features'){Join-Path $buildRoot 'tools/feature_viewer/Release/skate3_feature_viewer.exe'}else{Join-Path $buildRoot 'viewer/Release/skate3_viewer.exe'}
if(-not (Test-Path -LiteralPath $exe -PathType Leaf)){throw 'Viewer not built. Run BUILD_VIEWER.cmd first.'}
if(-not $Map){
    $localMap=Join-Path $projectRoot 'private/University.skate'
    if(Test-Path -LiteralPath $localMap -PathType Leaf){$Map=$localMap}
    else{
        $installRoot=Join-Path $projectRoot '../recomp build/data/installations'
        $maps=@(if(Test-Path -LiteralPath $installRoot){
            Get-ChildItem -LiteralPath $installRoot -Directory | Sort-Object Name | ForEach-Object {
                $candidate=Join-Path $_.FullName 'maps/University.skate'
                if(Test-Path -LiteralPath $candidate -PathType Leaf){$candidate}
            }
        })
        if($maps.Count -gt 0){
            $Map=$maps[0]
            if($maps.Count -gt 1){Write-Warning "Multiple University packages found; using $Map. Pass -Map to choose."}
        }else{
            $Map=Join-Path $projectRoot 'private/University.s3collision'
            Write-Warning 'No visual package found; showing original collision geometry only.'
        }
    }
}
if(-not(Test-Path -LiteralPath $Map -PathType Leaf)){throw "Map file not found: $Map"}
$viewerArgs=@($Map)
if($Mode -eq 'Physics'){
    if(-not $Corpus){$Corpus=Join-Path $projectRoot 'private/wq-msvc-2026-10-25-uni-input.bin'}
    if(-not(Test-Path -LiteralPath $Corpus -PathType Leaf)){throw 'World-query corpus missing. Pass -Corpus with an existing SK3WQR01 input file.'}
    $viewerArgs+=@('--query-corpus',$Corpus,'--query-case',"$Case")
    Write-Output 'Read-only SYNTHETIC query replay. Not gameplay, a wheel model, or Xbox parity.'
    Write-Output 'PgUp/PgDn case | H focus | F3 overlay | F4 both/candidate/Rust | C collision | M map'
}
if($Frames -gt 0){$viewerArgs+=@('--frames',"$Frames")}
if($Validation){$viewerArgs+='--validation'}
Write-Output "Viewer: $exe"
Write-Output "Map: $Map"
Push-Location -LiteralPath $projectRoot
try{& $exe @viewerArgs;$viewerExit=$LASTEXITCODE}finally{Pop-Location}
exit $viewerExit
