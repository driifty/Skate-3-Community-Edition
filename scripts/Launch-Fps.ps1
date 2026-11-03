# Frame-rate test launch (LAUNCH_FPS.cmd). Runs the newest deck viewer build (build-fps or build-vulkan-debug) uncapped with the
# controller on and SKATE3_GPU_TIMING=1, writes its output to private/fps-logs/<date>.log and prints Summarize-FrameTiming.ps1
# when the game closes. Arguments pass through to the viewer (--vsync to compare); SKATE3_PRESENT_MODE forces a present mode.
# Each launch plays on a fresh copy of private/profile and the career sidecar under private/fps-test, so a test never writes
# the real save.
$ErrorActionPreference='Stop'
$projectRoot=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$builds=@('build-fps','build-vulkan-debug') | ForEach-Object { Join-Path $projectRoot "$_/tools/deck_viewer/Release/skate3_deck_viewer.exe" } |
    Where-Object { Test-Path -LiteralPath $_ -PathType Leaf }
if(-not $builds){throw 'Deck viewer not built. Run BUILD_VIEWER.cmd first.'}
$exe=$builds | Sort-Object { (Get-Item -LiteralPath $_).LastWriteTime } -Descending | Select-Object -First 1

$map=Join-Path $projectRoot 'private/University.skate'
if(-not(Test-Path -LiteralPath $map -PathType Leaf)){
    $installRoot=Join-Path $projectRoot '../recomp build/data/installations'
    $map=@(if(Test-Path -LiteralPath $installRoot){
        Get-ChildItem -LiteralPath $installRoot -Directory | Sort-Object Name | ForEach-Object { Join-Path $_.FullName 'maps/University.skate' } |
            Where-Object { Test-Path -LiteralPath $_ -PathType Leaf }
    }) | Select-Object -First 1
    if(-not $map){throw 'No University.skate found (private/ or the recomp install).'}
}

$work=Join-Path $projectRoot 'private/fps-test'
$profileDir=Join-Path $work 'profile'
New-Item -ItemType Directory -Force -Path $profileDir | Out-Null
$save=Join-Path $projectRoot 'private/profile/SKATER.P'
if(Test-Path -LiteralPath $save){Copy-Item -LiteralPath $save -Destination (Join-Path $profileDir 'SKATER.P') -Force}
$career=Join-Path $work 'career-progress.s3host'
$realCareer=Join-Path $projectRoot 'private/career-progress.s3host'
if(Test-Path -LiteralPath $realCareer){Copy-Item -LiteralPath $realCareer -Destination $career -Force}

$logDir=Join-Path $projectRoot 'private/fps-logs'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$log=Join-Path $logDir ((Get-Date -Format 'yyyy-MM-dd_HH-mm-ss')+'.log')
if(Get-Process skate3_deck_viewer -ErrorAction SilentlyContinue){Write-Warning 'Another skate3_deck_viewer is running: it will skew these numbers.'}

$quote={param($s) if($s -match '[\s"]'){'"'+($s -replace '"','\"')+'"'}else{$s}}
$viewerArgs=@('private/board-v4.s3deck',$map,'--physical-skater','--print-fps','--profile-dir',$profileDir,'--career-progress-save',$career)+$args
$env:SKATE3_GPU_TIMING='1'
Write-Output "Viewer: $exe (built $((Get-Item -LiteralPath $exe).LastWriteTime))"
Write-Output "Map: $map"
Write-Output "Present mode override: $(if($env:SKATE3_PRESENT_MODE){$env:SKATE3_PRESENT_MODE}else{'none'}); extra args: $($args -join ' ')"
Write-Output "Log: $log"
Write-Output 'Playing... close the game window to see the summary.'
$p=Start-Process -FilePath $exe -ArgumentList (($viewerArgs | ForEach-Object { & $quote $_ }) -join ' ') -WorkingDirectory $projectRoot `
    -NoNewWindow -PassThru -Wait -RedirectStandardOutput $log -RedirectStandardError "$log.err"
& (Join-Path $PSScriptRoot 'Summarize-FrameTiming.ps1') -Log $log
exit $p.ExitCode
