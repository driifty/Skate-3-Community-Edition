param(
    [Parameter(Mandatory = $true)]
    [string] $SnapshotDirectory
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$snapshot = (Resolve-Path -LiteralPath $SnapshotDirectory).Path
$manifestPath = Join-Path $snapshot 'snapshot.json'
if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
    throw "Verified snapshot manifest not found: $manifestPath"
}
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
$required = @(
    'research\MISSION_SYSTEM_AUDIT.md',
    'HANDOFF.md',
    'PROJECT_MEMORY.md'
)

foreach ($relative in $required) {
    $name = [IO.Path]::GetFileName($relative)
    if (-not ($manifest.files | Where-Object { $_.source -eq $relative })) {
        throw "Snapshot manifest does not cover required preservation file: $relative"
    }

    $beforePath = Join-Path $snapshot $name
    $afterPath = Join-Path $repo $relative
    if (-not (Test-Path -LiteralPath $beforePath -PathType Leaf) -or
        -not (Test-Path -LiteralPath $afterPath -PathType Leaf)) {
        throw "Preservation comparison file is missing: $relative"
    }

    $before = [IO.File]::ReadAllText($beforePath)
    $after = [IO.File]::ReadAllText($afterPath)
    if (-not $after.Contains($before)) {
        throw "Existing text was removed or changed in $relative. Restore from $beforePath or add a correction without deleting the prior record."
    }

    $length = (Get-Item -LiteralPath $afterPath).Length
    $hash = (Get-FileHash -LiteralPath $afterPath -Algorithm SHA256).Hash
    [pscustomobject]@{
        file = $relative
        prior_text_preserved = $true
        current_bytes = $length
        current_sha256 = $hash
    }
}
