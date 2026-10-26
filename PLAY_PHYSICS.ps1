param(
    [string]$MapPath,
    [string]$SkaterModel
)

$repoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$exeCandidates = @(
    (Join-Path $repoRoot 'build-viewer\viewer\Release\skate3_physics_debug_demo.exe'),
    (Join-Path $repoRoot 'build-viewer\Release\skate3_physics_debug_demo.exe')
)
$exeCandidates += Get-ChildItem -Path $repoRoot -Directory -Filter 'build-*' -ErrorAction SilentlyContinue |
    ForEach-Object {
        Join-Path $_.FullName 'viewer\Release\skate3_physics_debug_demo.exe'
    }
$exePath = $exeCandidates |
    Where-Object { Test-Path -LiteralPath $_ } |
    Select-Object -First 1
if (-not $exePath) {
    throw "Playtest executable not found under $repoRoot. Build target skate3_physics_debug_demo first."
}

if (-not $MapPath) {
    $privateMap = Join-Path $repoRoot 'private\University.skate'
    if (Test-Path -LiteralPath $privateMap) {
        $MapPath = $privateMap
    } else {
        $installRoot = 'F:\downloads\skate3rust-windows-x64\data\installations'
        $map = Get-ChildItem -Path $installRoot -Directory -ErrorAction SilentlyContinue |
            ForEach-Object { Join-Path $_.FullName 'maps\University.skate' } |
            Where-Object { Test-Path -LiteralPath $_ } |
            Select-Object -First 1
        if (-not $map) {
            throw 'University.skate not found. Put it in private\University.skate or pass a .skate/.s3collision path.'
        }
        $MapPath = $map
    }
}

$playArgs = @($MapPath)
if ($SkaterModel) { $playArgs += @('--skater', $SkaterModel) }
& $exePath @playArgs
exit $LASTEXITCODE

