$ErrorActionPreference = 'Stop'

# Preserve the two shared mission-audit documents before editing. Snapshots are
# immutable, ignored local files; this script never modifies either source file.
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$backupRoot = Join-Path $repo 'private\mission-audit-backups'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$snapshot = Join-Path $backupRoot $stamp
$files = @(
    @{ Path = 'research\MISSION_SYSTEM_AUDIT.md'; MinimumBytes = 90000 },
    @{ Path = 'HANDOFF.md'; MinimumBytes = 500000 },
    @{ Path = 'PROJECT_MEMORY.md'; MinimumBytes = 1000 }
)

if (Test-Path -LiteralPath $snapshot) {
    throw "Snapshot destination already exists; refusing to overwrite: $snapshot"
}
New-Item -ItemType Directory -Path $snapshot | Out-Null
$records = foreach ($entry in $files) {
    $relative = $entry.Path
    $source = Join-Path $repo $relative
    if (-not (Test-Path -LiteralPath $source -PathType Leaf)) {
        throw "Required audit file not found: $source"
    }

    $item = Get-Item -LiteralPath $source
    if ($item.Length -lt $entry.MinimumBytes) {
        throw "Refusing to snapshot audit file below its safety floor ($($item.Length) < $($entry.MinimumBytes) bytes): $source"
    }

    $destination = Join-Path $snapshot ([IO.Path]::GetFileName($relative))
    Copy-Item -LiteralPath $source -Destination $destination
    $sourceHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
    $copyHash = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash
    $copyLength = (Get-Item -LiteralPath $destination).Length
    if ($sourceHash -ne $copyHash -or $item.Length -ne $copyLength) {
        throw "Snapshot verification failed for $source"
    }

    [pscustomobject]@{
        source = $relative
        bytes = $copyLength
        sha256 = $copyHash
    }
}

$manifest = [pscustomobject]@{
    created_utc = [DateTime]::UtcNow.ToString('o')
    files = @($records)
}
$manifestPath = Join-Path $snapshot 'snapshot.json'
$manifest | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $manifestPath -Encoding utf8
Write-Output "Verified audit snapshot: $snapshot"
$records | Format-Table source, bytes, sha256 -AutoSize | Out-String | Write-Output
