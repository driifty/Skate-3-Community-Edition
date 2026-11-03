# Summarises a deck viewer log taken with SKATE3_GPU_TIMING=1 (LAUNCH_FPS.cmd writes them to private/fps-logs): the FRAME_TIMING
# windows (120 frames each) and the GPU_TIMING frame times from the first gameplay arrival on (the loading screen is left out).
# Pass two logs to compare a change: Summarize-FrameTiming.ps1 -Log before.log, after.log
param([Parameter(Mandatory=$true)][string[]]$Log)
foreach($path in $Log){
    $lines=@(Get-Content -LiteralPath $path)
    $arrival=@(0..($lines.Count-1) | Where-Object { $lines[$_] -match '^LOADING arrival max_gap_ms' } | Select-Object -First 1)
    if($arrival){$lines=$lines[($arrival[0]+1)..($lines.Count-1)]}
    $frames=foreach($l in $lines){
        if($l -match '^FRAME_TIMING interval_ms ([\d.e+-]+) \(([\d.e+-]+) fps\) draw_ms ([\d.e+-]+) fence_ms ([\d.e+-]+) acquire_ms ([\d.e+-]+) queue_present_ms ([\d.e+-]+) host_ms ([\d.e+-]+) mode (\w+)'){
            [pscustomobject]@{interval=[double]$matches[1];fps=[double]$matches[2];fence=[double]$matches[4];acquire=[double]$matches[5]
                present=[double]$matches[6];host=[double]$matches[7];mode=$matches[8]}
        }
    }
    $gpu=foreach($l in $lines){if($l -match '^GPU_TIMING frame_ms ([\d.e+-]+) .* present \w+ (\d+x\d+) -> (\d+x\d+)'){[pscustomobject]@{ms=[double]$matches[1];size="$($matches[2]) -> $($matches[3])"}}}
    $play=@($frames | Select-Object -Skip $(if(@($frames).Count -gt 2){1}else{0})) # the first window holds the arrival warm-up
    Write-Output ''
    Write-Output "== $path"
    if(-not $play){Write-Output 'no FRAME_TIMING windows (was SKATE3_GPU_TIMING=1 set, and is the exe built after 2026-11-03?)';continue}
    $avg={param($rows,$f) ($rows | Measure-Object -Property $f -Average).Average}
    $sorted=@($play | Sort-Object fps)
    $fpsAll=1000.0/(& $avg $play 'interval')
    Write-Output ("fps {0:N0} average (lowest window {1:N0}, median {2:N0}, highest {3:N0}) over {4} windows of 120 frames; mode {5}" -f
        $fpsAll,$sorted[0].fps,$sorted[[int]($sorted.Count/2)].fps,$sorted[-1].fps,$play.Count,(($play.mode | Sort-Object -Unique) -join '/'))
    Write-Output ("per frame (ms): host work {0:N2} | waiting: frame fence {1:N2}, acquire {2:N3}, present call {3:N2}" -f
        (& $avg $play 'host'),(& $avg $play 'fence'),(& $avg $play 'acquire'),(& $avg $play 'present'))
    $gpuPlay=@($gpu | Select-Object -Last $play.Count)
    # The timestamps span the command buffer, so under vsync they include waiting for the swapchain image.
    if($gpuPlay){Write-Output ("GPU frame {0:N2} ms average ({1}); ~{2:N0}% of the frame interval" -f
        (& $avg $gpuPlay 'ms'),(($gpuPlay.size | Sort-Object -Unique) -join ', '),(100*(& $avg $gpuPlay 'ms')/(& $avg $play 'interval')))}
    $gpuShare=if($gpuPlay){(& $avg $gpuPlay 'ms')/(& $avg $play 'interval')}else{0}
    $limit=if($play.mode -match '^fifo'){'vsync (fifo): the display refresh'}
        elseif($gpuShare -ge 0.85){'GPU timeline (rendering, or stalled waiting for a free swapchain image: compare Task Manager GPU %)'}
        elseif((& $avg $play 'present')+(& $avg $play 'fence') -gt (& $avg $play 'host')){'presentation (the frame waits more than it works)'}
        else{'CPU host work (main thread)'}
    Write-Output "limited by: $limit"
}
