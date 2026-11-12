from pathlib import Path
p=Path('research/append_sequence_activation_producer_boundary.ps1')
s=p.read_text(encoding='utf-8-sig')
if '$section = @"' not in s or '\n"@\n$report =' not in s:
    raise SystemExit('Expected expandable section here-string was not found')
s=s.replace('$section = @"', "$section = @'", 1)
s=s.replace('\n"@\n$report =', "\n'@\n$report =", 1)
needle="$oldBytes = [IO.File]::ReadAllBytes($handoffPath)\n"
replacement=needle+"$oldText = [Text.Encoding]::UTF8.GetString($oldBytes)\nif ($oldText.StartsWith($checkpoint, [StringComparison]::Ordinal)) { Write-Output 'Checkpoint already present; no handoff write needed.'; return }\n"
if needle not in s: raise SystemExit('Checkpoint idempotency insertion point not found')
s=s.replace(needle,replacement,1)
p.write_text(s,encoding='utf-8')
print('Changed report section to a literal here-string and made handoff checkpoint insertion idempotent.')
