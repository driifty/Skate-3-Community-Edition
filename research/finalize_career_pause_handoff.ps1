$ErrorActionPreference='Stop'
$repo=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$path=Join-Path $repo 'HANDOFF.md'
$text=[IO.File]::ReadAllText($path)
$old='Pre-edit snapshot: private/mission-audit-backups\20261108-200634-385; preservation verification is pending.'
$new='Pre-edit audit snapshot: private/mission-audit-backups\20261108-200634-385; the preservation verifier confirmed all prior audit, handoff, and memory text is intact. Snapshot before this checkpoint correction: private/mission-audit-backups\20261108-201112-264.'
if(-not $text.Contains($old)){throw 'Expected checkpoint phrase not found; refusing to edit.'}
$text=$text.Replace($old,$new)
[IO.File]::WriteAllText($path,$text,[Text.UTF8Encoding]::new($false))
Write-Output 'Updated checkpoint with completed preservation verification and correction snapshot.'
