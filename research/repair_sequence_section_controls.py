from pathlib import Path
p = Path('research/MISSION_SYSTEM_AUDIT.md')
data = p.read_bytes()
marker = b'## 2026-11-08 - Sequence-trigger producer boundary for staged objectives'
start = data.rfind(marker)
if start < 0:
    raise SystemExit('Expected section heading not found')
prefix, tail = data[:start], data[start:]
if tail.count(b'\x00') != 5 or tail.count(b'\x0c') != 1:
    raise SystemExit(f'Unexpected control bytes in latest section: NUL={tail.count(bytes([0]))} FF={tail.count(bytes([12]))}')
fixed = tail.replace(bytes([0]), b'0').replace(bytes([12]), b'f')
p.write_bytes(prefix + fixed)
print(f'Repaired only the six PowerShell-interpolation control bytes in the newly appended section; prior {len(prefix)} report bytes were retained unchanged.')
