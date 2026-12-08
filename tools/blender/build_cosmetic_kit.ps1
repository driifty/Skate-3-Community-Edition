# The Blender cosmetic kit (tools/blender/skate3_cosmetic_tools, docs/COSMETIC_KIT.md) as an installable zip, with the game's default
# female and male skaters inside it (data/skaters.blend). The skaters come from YOUR game files when the kit is packaged; they are never
# in the repository (data/ is ignored).
#   1. the game writes each default skater's profile (--default-skater-profile) and builds it (--build-skater);
#   2. skate3_cosmetics_tool skater exports each as skater.json + textures;
#   3. Blender (build_skaters.py) makes data/skaters.blend;
#   4. the add-on folder is zipped (Blender: Edit > Preferences > Add-ons > Install from Disk).
param([string]$Out = "", [string]$Game = "", [string]$Tool = "", [string]$Blender = "")
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path "$PSScriptRoot\..\..").Path
$addon = "$PSScriptRoot\skate3_cosmetic_tools"
if (-not $Game) { $Game = "$repo\build\game\tools\deck_viewer\Release\skate3_deck_viewer.exe" }
if (-not $Tool) { $Tool = "$repo\build\game\viewer\assets\Release\skate3_cosmetics_tool.exe" }
if (-not $Blender) {
    # the OLDEST Blender from 4.2 on: data/skaters.blend opens in the Blender that saved it and every later one, never an earlier one
    # (2026-12-08: a kit built with 5.2 could not be opened by 4.2, the oldest the add-on supports)
    $Blender = Get-ChildItem "C:\Program Files\Blender Foundation\Blender *\blender.exe" -ErrorAction SilentlyContinue |
               Where-Object { [version]($_.Directory.Name -replace '[^0-9.]', '') -ge [version]'4.2' } |
               Sort-Object { [version]($_.Directory.Name -replace '[^0-9.]', '') } | Select-Object -First 1 -ExpandProperty FullName
}
if (-not $Out) { $Out = "$repo\build\skate3_cosmetic_tools.zip" }
foreach ($f in $Game, $Tool, $Blender) { if (-not (Test-Path $f)) { throw "not found: $f" } }
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("s3_cosmetic_kit_" + [guid]::NewGuid().ToString('N').Substring(0, 8))
New-Item -ItemType Directory -Force $work | Out-Null
try {
    foreach ($g in 'female', 'male') {
        & $Game --default-skater-profile $g "$work\$g.txt" | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "the game could not write the $g default skater" }
        & $Game --build-skater "$work\$g.txt" "$work\$g.s3skater" | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "the game could not build the $g default skater" }
        & $Tool skater "$work\$g.s3skater" "$work\$g" | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "the $g skater could not be exported" }
    }
    New-Item -ItemType Directory -Force "$addon\data" | Out-Null
    & $Blender -b --factory-startup --python "$addon\build_skaters.py" -- "$work\female" "$work\male" "$addon\data\skaters.blend" | Out-Host
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path "$addon\data\skaters.blend")) { throw "Blender could not make data/skaters.blend" }
    # the zip: the add-on folder as skate3_cosmetic_tools/ (no caches)
    $stage = "$work\zip\skate3_cosmetic_tools"
    New-Item -ItemType Directory -Force $stage | Out-Null
    Get-ChildItem $addon -Recurse -File | Where-Object { $_.FullName -notmatch '\\__pycache__\\' -and $_.Extension -ne '.blend1' } | ForEach-Object {
        $rel = $_.FullName.Substring($addon.Length + 1)
        New-Item -ItemType Directory -Force (Split-Path "$stage\$rel") | Out-Null
        Copy-Item $_.FullName "$stage\$rel"
    }
    if (Test-Path $Out) { Remove-Item $Out -Force }
    New-Item -ItemType Directory -Force (Split-Path $Out) | Out-Null
    Compress-Archive -Path $stage -DestinationPath $Out
    "cosmetic kit -> $Out ($([math]::Round((Get-Item $Out).Length / 1MB, 1)) MB)"
} finally {
    Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue
}
