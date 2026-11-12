from pathlib import Path
import hashlib, json

repo = Path(__file__).resolve().parent.parent
snapshot = repo / 'private/mission-audit-backups/20261108-211345-610'
manifest = json.loads((snapshot / 'snapshot.json').read_text(encoding='utf-8-sig'))

def assert_snapshot(relative, path):
    entry = next(item for item in manifest['files'] if item['source'].replace('\\', '/') == relative)
    before = (snapshot / Path(relative).name).read_bytes()
    current = path.read_bytes()
    if len(current) != entry['bytes'] or hashlib.sha256(current).hexdigest().upper() != entry['sha256'].upper():
        raise SystemExit(f'Pre-edit file differs from snapshot: {relative}')
    return before

report_path = repo / 'research/MISSION_SYSTEM_AUDIT.md'
handoff_path = repo / 'HANDOFF.md'
memory_path = repo / 'PROJECT_MEMORY.md'
report_before = assert_snapshot('research/MISSION_SYSTEM_AUDIT.md', report_path)
handoff_before = assert_snapshot('HANDOFF.md', handoff_path)
memory_before = assert_snapshot('PROJECT_MEMORY.md', memory_path)
report_before.decode('utf-8')
section = '''

## 2026-11-08 - Mission coverage crosswalk triage: career candidates have template joins

**RECOVERED static crosswalk result:** the current 493-row `MISSION_IMPLEMENTATION_COVERAGE_INDEX.csv` contains 347 rows classified `SINGLE_PLAYER_FAMILY_CANDIDATE`. All 347 have `STATIC_TEMPLATE_PREFIX_JOIN_ONLY` for both the HUD-handler and result-handler joins. Therefore no row in this candidate scope is currently missing a shared-template prefix join for those two audit dimensions.

The six rows without an exact template-prefix join are `default` (unknown type), `flow`, `freeskate_activities`, `main`, `unlock_ind_01`, and `unlocks`; their scope labels are `UNKNOWN_NO_CHALLENGE_TYPE` or `ROOT_TEMPLATE_OR_SUPPORT`. These are root/support/unlock records in this roster, not six demonstrated playable missions. Their unmatched joins are retained as catalog exceptions, not misreported as career-mission HUD failures.

**Remaining coverage boundary:** all 493 playability values remain `UNKNOWN`; all HUD and result runtime statuses remain `NOT_RUN`; reward delivery remains `NOT_PROVEN`; retail runs/captures and save-reload checks remain `NOT_RUN`/`NOT_CAPTURED_PER_RECORD`. A template-prefix join supplies candidate handler/API evidence only. It does not prove a mission is selectable, that its stategraph is reached, which conditional result/HUD branch is selected, or that the screen is visible in retail. The next broad sweep should prioritize mission reachability and family-specific runtime/capture evidence rather than spend time filling missing template joins for these 347 candidates.

**Evidence / provenance:** `research/MISSION_IMPLEMENTATION_COVERAGE_INDEX.csv` SHA-256 `D42D4B2A0CF3F1F333D2B4E6DC876B66747CB821D7BD3FA714B272F13E5255A4`; builder `research/build_mission_implementation_coverage_index.py` SHA-256 `7B020A5829CF8130126A45A285404FD661AD21775823C64C9101C88C1A8567DD`. Direct CSV aggregation of the status/scope columns; no index regeneration was run. This is a static join audit, not a playability or runtime test. Candidate-image identity and the ISO/default.xex + TU3 producer gate remain unresolved. No build, gameplay, capture, save mutation, commit or push.
'''
if '## 2026-11-08 - Mission coverage crosswalk triage: career candidates have template joins' in report_before.decode('utf-8'):
    raise SystemExit('Report section already exists.')
report_after = report_before + section.encode('utf-8')
report_after.decode('utf-8')
report_path.write_bytes(report_after)

checkpoint = '''Latest checkpoint (2026-11-08, mission coverage crosswalk triage): the 493-row implementation index has 347 SINGLE_PLAYER_FAMILY_CANDIDATE rows, and all 347 statically join to both HUD and result template handlers. The six missing template-prefix joins are root/support/unlock/unknown-type records, not proven playable missions. Playability, every runtime HUD/result check, reward delivery, retail capture and save/reload remain unverified. Details and source hashes appended to research/MISSION_SYSTEM_AUDIT.md. Pre-edit snapshot: 20261108-211345-610. Static index review only; no build/gameplay/capture/save test.\n\n'''.encode('utf-8')
handoff_after = checkpoint + handoff_before
handoff_path.write_bytes(handoff_after)

if report_path.read_bytes() != report_after:
    raise SystemExit('Report append verification failed.')
if handoff_path.read_bytes() != checkpoint + handoff_before:
    raise SystemExit('Prior handoff bytes are not an exact suffix.')
if memory_path.read_bytes() != memory_before:
    raise SystemExit('PROJECT_MEMORY changed unexpectedly.')
print('Verified one append-only coverage section; all prior report bytes retained.')
print('Verified prior HANDOFF bytes retained as exact suffix; PROJECT_MEMORY unchanged.')
print('Report SHA-256:', hashlib.sha256(report_after).hexdigest().upper())
