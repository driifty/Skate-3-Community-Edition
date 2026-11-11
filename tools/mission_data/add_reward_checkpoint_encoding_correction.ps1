param(
    [Parameter(Mandatory = $true)]
    [string] $SnapshotDirectory
)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$handoff = Join-Path $repo 'HANDOFF.md'
$snapshot = (Resolve-Path -LiteralPath $SnapshotDirectory).Path
$manifest = Get-Content -LiteralPath (Join-Path $snapshot 'snapshot.json') -Raw | ConvertFrom-Json
$entry = $manifest.files | Where-Object { $_.source -eq 'HANDOFF.md' }
if (-not $entry) { throw 'Snapshot does not include HANDOFF.md' }
if ((Get-FileHash -LiteralPath $handoff -Algorithm SHA256).Hash -ne $entry.sha256) {
    throw 'HANDOFF.md changed after the pre-edit snapshot'
}
$correction = @"
Correction checkpoint (2026-11-08, UTF-8 quote): The previous checkpoint's non-ASCII quotation marks were misencoded. The audit report's recovered localization is exactly '"Toll Free" board unlocked!' (ASCII quotes); no evidence or counts changed. The original checkpoint remains below unchanged.
"@
$oldBytes = [IO.File]::ReadAllBytes($handoff)
$enc = [Text.UTF8Encoding]::new($false)
$prefix = $enc.GetBytes($correction + [Environment]::NewLine + [Environment]::NewLine)
$next = New-Object byte[] ($prefix.Length + $oldBytes.Length)
[Buffer]::BlockCopy($prefix, 0, $next, 0, $prefix.Length)
[Buffer]::BlockCopy($oldBytes, 0, $next, $prefix.Length, $oldBytes.Length)
$temp = $handoff + '.encoding-correction.tmp'
if (Test-Path -LiteralPath $temp) { throw "Refusing to overwrite temporary file: $temp" }
[IO.File]::WriteAllBytes($temp, $next)
Move-Item -LiteralPath $temp -Destination $handoff -Force
$after = [IO.File]::ReadAllBytes($handoff)
$tail = New-Object byte[] $oldBytes.Length
[Buffer]::BlockCopy($after, ($after.Length - $oldBytes.Length), $tail, 0, $oldBytes.Length)
$sha = [Security.Cryptography.SHA256]::Create()
$tailHash = [BitConverter]::ToString($sha.ComputeHash($tail)).Replace('-', '')
if ($tailHash -ne $entry.sha256) { throw 'Prior handoff bytes were not preserved exactly' }
Write-Output "Prepended ASCII correction; prior handoff bytes preserved exactly ($tailHash)."
