$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$path = Join-Path $repo 'missions\src\map_filter.cpp'
$text = [IO.File]::ReadAllText($path)
$old = '{"HallOfMeat",31}'
$new = '{"HallOfMeat",31},{"HallOfMeatBattle",33}'
if (($text.Split($old).Length - 1) -ne 1) { throw 'Expected exactly one HallOfMeat enum entry; refusing ambiguous edit.' }
$text = $text.Replace($old, $new)
[IO.File]::WriteAllText($path, $text, [Text.UTF8Encoding]::new($false))
Write-Output 'Added recovered HOMBATTLE enum value 33 to the map-filter Lua environment.'