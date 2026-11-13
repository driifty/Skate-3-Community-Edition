param([Parameter(Mandatory=$true)][string]$SnapshotDirectory)
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$reportPath = Join-Path $repo 'research\MISSION_SYSTEM_AUDIT.md'
$handoffPath = Join-Path $repo 'HANDOFF.md'
$snapshot = (Resolve-Path -LiteralPath $SnapshotDirectory).Path
$manifest = Get-Content -LiteralPath (Join-Path $snapshot 'snapshot.json') -Raw | ConvertFrom-Json
foreach ($relative in @('research\MISSION_SYSTEM_AUDIT.md','HANDOFF.md','PROJECT_MEMORY.md')) {
    $entry = $manifest.files | Where-Object { $_.source -eq $relative }
    if (-not $entry) { throw "Snapshot does not cover $relative" }
    $source = Join-Path $repo $relative
    if ($relative -eq 'research\MISSION_SYSTEM_AUDIT.md') {
        $beforeText = [IO.File]::ReadAllText((Join-Path $snapshot 'MISSION_SYSTEM_AUDIT.md'))
        $afterText = [IO.File]::ReadAllText($source)
        if (-not $afterText.Contains($beforeText) -or -not $afterText.Contains('## 2026-11-08 - Sequence-trigger producer boundary for staged objectives')) { throw 'Audit is not the expected append-only state.' }
    } elseif ((Get-Item -LiteralPath $source).Length -ne $entry.bytes -or (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ne $entry.sha256) {
        throw "Source changed after snapshot: $relative"
    }
}
$section = @'

## 2026-11-08 - Sequence-trigger producer boundary for staged objectives

**RECOVERED candidate TU3 messaging surface:** the image has native `cMsgSequenceBegin::Deliver` (`0x8238CAB8-0x8238CB34`) and `cMsgSequenceComplete::Deliver` (`0x8238CB38-0x8238CBE4`) handlers, plus corresponding Lua post-message bindings at `0x823A13A8-0x823A14B0` and `0x823A15A8-0x823A1B14`. The existing objective manager/group path therefore has both native message types and a script-callable posting surface in the candidate image.

**RECOVERED extraction boundary:** exact-name search of the 965 decoded mission-bytecode text dumps under `private/mission-data/logic/bytecode` found no `cMsgSequenceBegin`, `cMsgSequenceComplete`, or `SequenceBegin/SequenceComplete.PostMessage` call text. This only says the current extracted bytecode corpus has no direct literal call under those names. It does not exclude dynamic lookup, a different alias, a stategraph omitted from the export, or native gameplay producers. No caller of the Lua binding was established by this scan.

**Mission / implementation consequence:** mode-5 objective transitions remain gated by player-scoped sequence messages and objective-group enabled state (see the preceding sequence activation entries). The scan does not connect the `film_univ_05` second-row HUD appearance to completion of its first row, nor establish the event source. Keep that causal mapping UNKNOWN; do not implement mode 5 as “unlock after previous row” without producer and HUD binding evidence. The retail reference still establishes the visible ordering for that mission independently.

**Evidence / provenance:** candidate TU3 mapped image SHA-256 `F4AA113EB541BFBA03DBC108CF5AB43F58C965B20FA3B82F9C40938A0AD841C4`; image base `0x82000000`. Function names/ranges from `private/symbol-research/sk83_tu3-functions.json` SHA-256 `19F23A68CF9675EC05926A7CB5B9EC665D2185C9BC1D0B03F1B45DE792B77E10`; listings reproduced with `work/ppc-listing-build/Release/skate3_ppc_listing.exe research/private/tu3/tu3-mapped.bin 82000000` for the four ranges above. Corpus membership: 965 decoded `.txt` dumps; literal-name scan returned zero matching files. Catalog `private/mission-data/stategraphs.json` SHA-256 `2A768D136856C2F4410463E2EA724783F41193A99253BD2763398E9E66622787`. Candidate-image identity/signature caveat remains. Static native/corpus review only; no build, gameplay, capture, save test or mission execution.
'@
$report = [IO.File]::ReadAllText($reportPath)
if (-not $report.Contains('## 2026-11-08 - Sequence-trigger producer boundary for staged objectives')) {
    [IO.File]::AppendAllText($reportPath, $section, [Text.UTF8Encoding]::new($false))
}
$checkpoint = "Latest checkpoint (2026-11-08, sequence-trigger producer boundary): candidate TU3 has native sequence Begin/Complete message delivery and Lua post-message bindings, but an exact-name search of all 965 decoded mission-bytecode text dumps found no direct literal caller. The producer of the player-scoped mode-5 objective event remains UNKNOWN; do not equate the second film_univ_05 row with a previous-row completion rule. Details, addresses, hashes and limits appended to research/MISSION_SYSTEM_AUDIT.md. Static candidate-image/corpus review only; no build/gameplay/capture/save test. Pre-edit snapshot: $(Split-Path $snapshot -Leaf). Git branch reports main at 29d6cc5f2c21c2cfd6105e14e6fea2513b91cbc8; git status fails with must be run in a work tree, so tree state is unverified. Full audit remains active."
$oldBytes = [IO.File]::ReadAllBytes($handoffPath)
$oldText = [Text.Encoding]::UTF8.GetString($oldBytes)
if ($oldText.StartsWith($checkpoint, [StringComparison]::Ordinal)) { Write-Output 'Checkpoint already present; no handoff write needed.'; return }
$encoding = [Text.UTF8Encoding]::new($false)
$prefix = $encoding.GetBytes($checkpoint + [Environment]::NewLine + [Environment]::NewLine)
$newBytes = New-Object byte[] ($prefix.Length + $oldBytes.Length)
[Buffer]::BlockCopy($prefix,0,$newBytes,0,$prefix.Length)
[Buffer]::BlockCopy($oldBytes,0,$newBytes,$prefix.Length,$oldBytes.Length)
$temp = Join-Path $snapshot 'HANDOFF.sequence-audit-commit.tmp'
if (Test-Path -LiteralPath $temp) { throw "Refusing to overwrite temp file: $temp" }
[IO.File]::WriteAllBytes($temp,$newBytes)
[IO.File]::WriteAllBytes($handoffPath, [IO.File]::ReadAllBytes($temp))
$installed = [IO.File]::ReadAllBytes($handoffPath)
if ($installed.Length -ne $newBytes.Length) { throw 'HANDOFF length verification failed.' }
$prior = New-Object byte[] $oldBytes.Length
[Buffer]::BlockCopy($installed,$installed.Length-$oldBytes.Length,$prior,0,$oldBytes.Length)
if (-not [Linq.Enumerable]::SequenceEqual([byte[]]$prior,[byte[]]$oldBytes)) { throw 'Prior HANDOFF bytes changed.' }
Write-Output "Appended one audit section; exact prior HANDOFF bytes preserved. Snapshot $(Split-Path $snapshot -Leaf)."
