$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '../..')).Path
$referenceRoot = (Resolve-Path -LiteralPath (Join-Path $projectRoot '../skate 3 recomp/crates/skate-core/src/physics')).Path
$stageRoot = Join-Path $projectRoot 'build/reference-contact-build'
New-Item -ItemType Directory -Force -Path (Join-Path $stageRoot 'contact_build') | Out-Null
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'build_reference.rs') -Destination (Join-Path $stageRoot 'main.rs')
$mapping = @(
    @{ Source='solver/contact_build.rs'; Target='contact_build.rs' },
    @{ Source='solver/contact_build/geometry.rs'; Target='contact_build/geometry.rs' },
    @{ Source='solver/contact_build/input.rs'; Target='contact_build/input.rs' },
    @{ Source='solver/contact_build/publication.rs'; Target='contact_build/publication.rs' },
    @{ Source='native_arithmetic.rs'; Target='native_arithmetic.rs' }
)
$identities = foreach ($entry in $mapping) {
    $sourcePath = Join-Path $referenceRoot $entry.Source
    $targetPath = Join-Path $stageRoot $entry.Target
    Copy-Item -LiteralPath $sourcePath -Destination $targetPath
    $sourceHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $sourcePath).Hash
    if ((Get-FileHash -Algorithm SHA256 -LiteralPath $targetPath).Hash -ne $sourceHash) {
        throw "Reference staging hash mismatch: $($entry.Source)"
    }
    [pscustomobject]@{ Source=$entry.Source; SHA256=$sourceHash.ToLowerInvariant() }
}
$identities | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $stageRoot 'source-hashes.json') -Encoding utf8
$rustcExe = (Get-Command rustc -ErrorAction Stop).Source
& $rustcExe --edition=2024 -C opt-level=2 (Join-Path $stageRoot 'main.rs') -o (Join-Path $projectRoot 'build/contact-build-rust-reference.exe')
if ($LASTEXITCODE -ne 0) { throw "Reference compiler failed with exit code $LASTEXITCODE" }
Write-Output 'Built offline Rust builder checker from byte-identical staged reference sources.'
