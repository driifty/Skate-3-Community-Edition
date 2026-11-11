param(
    [ValidateSet('Map','Features','Deck')][string]$Mode='Map',
    [string]$Map,
    [Alias('Profile')][string]$BoardProfile,
    [uint64]$Frames=0,
    [string]$MissionInspect,
    [string]$MissionBundle,
    [switch]$Validation,
    [switch]$PhysicalSkater,
    [ValidateSet(0,1,2,4,8)][int]$Msaa=0
)
$ErrorActionPreference='Stop'
$projectRoot=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$buildRoot=Join-Path $projectRoot 'build-vulkan-debug'
$exe=switch($Mode){
    'Features'{Join-Path $buildRoot 'tools/feature_viewer/Release/skate3_feature_viewer.exe'}
    'Deck'{Join-Path $buildRoot 'tools/deck_viewer/Release/skate3_deck_viewer.exe'}
    default{Join-Path $buildRoot 'viewer/Release/skate3_viewer.exe'}
}
if(-not (Test-Path -LiteralPath $exe -PathType Leaf)){throw 'Viewer not built. Run BUILD_VIEWER.cmd first.'}
$virtualMap=$false
if(-not $Map){
    $localMap=Join-Path $projectRoot 'private/University.skate'
    $retailWorld=Join-Path $projectRoot 'private/game-data/content/worldDIST_University.big'
    if(Test-Path -LiteralPath $localMap -PathType Leaf){$Map=$localMap}
    elseif(Test-Path -LiteralPath $retailWorld -PathType Leaf){
        # The team pack (docs/TEAM_SETUP.md): University streams from the retail world .big; the viewer uses only the map's name.
        $Map=$localMap;$virtualMap=$true
    }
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
if(-not $virtualMap -and -not(Test-Path -LiteralPath $Map -PathType Leaf)){throw "Map file not found: $Map"}
$viewerArgs=@($Map)
if($Mode -eq 'Deck'){
    $jumpProfile=Join-Path $projectRoot 'private/board-v4.s3deck'
    if(-not(Test-Path -LiteralPath $jumpProfile -PathType Leaf)){$jumpProfile=Join-Path $projectRoot 'private/board-jump.s3deck'}
    $deckProfile=if($BoardProfile){$BoardProfile}elseif(Test-Path -LiteralPath $jumpProfile -PathType Leaf){$jumpProfile}else{Join-Path $projectRoot 'private/board.s3deck'}
    if(-not(Test-Path -LiteralPath $deckProfile -PathType Leaf)){throw 'Board profile missing. Generate private/board.s3deck with skate3_board_profile, or pass -Profile for a deliberate free-deck test.'}
    $viewerArgs=@($deckProfile,$Map)
    if($PhysicalSkater){$viewerArgs+='--physical-skater'}
    # The team pack's retail .bigs (docs/TEAM_SETUP.md), passed as the playtest does: the park dropper / templates, the
    # Replay Editor's camera shakes and the CAS set read them through --game-data (else the viewer looks in ../data).
    $gameBig=Join-Path $projectRoot 'private/game-data/big'
    if(Test-Path -LiteralPath (Join-Path $gameBig 'db.big') -PathType Leaf){$viewerArgs+=@('--game-data',$gameBig)}
    if($Msaa -gt 0){$viewerArgs+=@('--msaa',"$Msaa")}
}
elseif($PhysicalSkater){throw '-PhysicalSkater requires -Mode Deck'}
if($MissionInspect){
    if($Mode -ne 'Deck'){throw '-MissionInspect requires -Mode Deck'}
    if(-not $MissionBundle){$MissionBundle=Join-Path $projectRoot 'private/missions/University.s3mission'}
    if(-not(Test-Path -LiteralPath $MissionBundle -PathType Leaf)){throw 'Mission bundle missing. See missions/README.md.'}
    $viewerArgs+=@('--mission-inspect',$MissionInspect,'--mission-bundle',$MissionBundle)
}

# Uncapped render rate in every mode; the deck physics stays fixed-step.
$viewerArgs+='--no-vsync'
if($Frames -gt 0){$viewerArgs+=@('--frames',"$Frames")}
if($Validation){$viewerArgs+='--validation'}
Write-Output "Viewer: $exe"
Write-Output "Map: $Map"
Push-Location -LiteralPath $projectRoot
try{& $exe @viewerArgs;$viewerExit=$LASTEXITCODE}finally{Pop-Location}
exit $viewerExit
