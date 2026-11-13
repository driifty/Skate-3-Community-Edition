from pathlib import Path
import hashlib, json

repo = Path(__file__).resolve().parent.parent
snapshot = repo / 'private/mission-audit-backups/20261108-211105-277'
manifest = json.loads((snapshot / 'snapshot.json').read_text(encoding='utf-8-sig'))
paths = {
    'research/MISSION_SYSTEM_AUDIT.md': repo / 'research/MISSION_SYSTEM_AUDIT.md',
    'HANDOFF.md': repo / 'HANDOFF.md',
    'PROJECT_MEMORY.md': repo / 'PROJECT_MEMORY.md',
}
for relative, target in paths.items():
    entry = next(item for item in manifest['files'] if item['source'].replace('\\', '/') == relative)
    original = (snapshot / Path(relative).name).read_bytes()
    current = target.read_bytes()
    if len(current) != entry['bytes'] or hashlib.sha256(current).hexdigest().upper() != entry['sha256'].upper():
        raise SystemExit(f'Current source differs from the pre-edit snapshot: {relative}')

report_path = paths['research/MISSION_SYSTEM_AUDIT.md']
report_before = report_path.read_bytes()
heading = b'### Reward-roster scope correction'
start = report_before.index(heading)
old_prefix = b'The phrase '
old_suffix = b' in the earlier reward crosswalk checkpoint was inaccurate.'
sentence_start = report_before.index(old_prefix, start)
sentence_end = report_before.index(old_suffix, sentence_start) + len(old_suffix)
old_sentence = report_before[sentence_start:sentence_end]
if len(old_sentence.decode('utf-8', errors='replace').encode('utf-8')) == len(old_sentence):
    raise SystemExit('Expected malformed legacy sentence did not contain replacement characters.')
new_sentence = b'The earlier reward crosswalk checkpoint incorrectly characterized two reward-bearing challenge IDs outside the mission-detail roster.'
report_fixed = report_before[:sentence_start] + new_sentence + report_before[sentence_end:]
repair_note = b'''

## 2026-11-08 - Reward-roster correction text integrity repair

**RECOVERED correction:** the malformed sentence in the preceding reward-roster scope note was replaced with a readable UTF-8 sentence. Its exact pre-edit report is preserved in `private/mission-audit-backups/20261108-211105-277/MISSION_SYSTEM_AUDIT.md`. The replacement states only that the earlier crosswalk incorrectly described two out-of-roster IDs as reward-bearing; the following existing text remains unchanged and records that `otl_ind_01` and `street_dtwn_01` have empty scalar/reference payloads and no `challenges`/`missions` join. Every report byte outside that one malformed sentence remains identical and in its original order. No audit finding or section was removed. The full report now decodes as UTF-8.
'''
report_after = report_fixed + repair_note
report_after.decode('utf-8')
report_path.write_bytes(report_after)

checkpoint = ('Latest checkpoint (2026-11-08, audit text integrity): one malformed UTF-8 sentence in the reward-roster scope note was replaced with a readable correction; all other report bytes are preserved exactly and in order, with no audit content removed. The 551,801-byte pre-edit audit is preserved at private/mission-audit-backups/20261108-211105-277. A clean UTF-8 integrity note is appended to research/MISSION_SYSTEM_AUDIT.md. PROJECT_MEMORY.md is unchanged. No gameplay/build/commit/push.\n\n').encode('utf-8')
handoff_before = paths['HANDOFF.md'].read_bytes()
if checkpoint.decode('utf-8').splitlines()[0].encode('utf-8') in handoff_before[:len(checkpoint)+16]:
    raise SystemExit('The handoff checkpoint is already present; refusing to duplicate it.')
handoff_after = checkpoint + handoff_before
paths['HANDOFF.md'].write_bytes(handoff_after)

# Verify exact preservation/transformation from the immutable snapshot.
expected_report = report_before[:sentence_start] + new_sentence + report_before[sentence_end:] + repair_note
if report_path.read_bytes() != expected_report:
    raise SystemExit('Report differs from the exact one-sentence replacement plus appended integrity note.')
handoff_path_bytes = paths['HANDOFF.md'].read_bytes()
if not handoff_path_bytes:
    raise SystemExit('HANDOFF is empty.')
if handoff_path_bytes[len(checkpoint):] != handoff_before:
    raise SystemExit('HANDOFF prior bytes are not an exact suffix.')
if paths['PROJECT_MEMORY.md'].read_bytes() != (snapshot / 'PROJECT_MEMORY.md').read_bytes():
    raise SystemExit('PROJECT_MEMORY changed unexpectedly.')
print('Verified: only the malformed reward-roster sentence changed; all other prior report bytes retained in order.')
print('Verified: report is valid UTF-8; prior HANDOFF bytes are an exact suffix; PROJECT_MEMORY is byte-identical.')
print('Pre-edit audit SHA-256:', manifest['files'][0]['sha256'])
print('Post-edit audit SHA-256:', hashlib.sha256(report_path.read_bytes()).hexdigest().upper())
