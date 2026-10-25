param(
    [string]$MapPath,
    [string]$SkaterModel
)

$repoRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$exePath = Join-Path $repoRoot 'build-viewer\Release\skate3_physics_debug_demo.exe'
if (-not (Test-Path -LiteralPath $exePath)) {
    throw "Playtest executable not found at $exePath. Build target skate3_physics_debug_demo first."
}

if (-not $SkaterModel) {
    $privateSkater = Join-Path $repoRoot 'private\default-cas.s3skater'
    if (-not (Test-Path -LiteralPath $privateSkater)) {
        $glb = 'F:\downloads\skater project.glb'
        $converter = Join-Path $repoRoot 'tools\glb_to_skater.py'
        $python = 'C:\Users\frdri\.cache\codex-runtimes\codex-primary-runtime\dependencies\python\python.exe'
        if (-not (Test-Path -LiteralPath $python)) {
            $pythonCommand = Get-Command python -ErrorAction SilentlyContinue
            if ($pythonCommand) { $python = $pythonCommand.Source }
        }
        if ((Test-Path -LiteralPath $glb) -and (Test-Path -LiteralPath $python)) {
            & $python $converter $glb $privateSkater
            if ($LASTEXITCODE -ne 0) { throw "Skater asset conversion failed with exit code $LASTEXITCODE." }
        }
    }
    if (Test-Path -LiteralPath $privateSkater) { $SkaterModel = $privateSkater }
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
