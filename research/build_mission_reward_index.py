#!/usr/bin/env python3
"""Build a research-only per-mission crosswalk of retail-derived reward blocks."""
from __future__ import annotations

import csv
import hashlib
import json
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCOPE = ROOT / "private/missions/research/SINGLE_PLAYER_SWEEP_SCOPE.csv"
REWARDS = ROOT / "private/mission-data/challenge-rewards.json"
EXPORTER = ROOT / "tools/mission_data/export_challenge_rewards.py"
OUT = ROOT / "research/MISSION_REWARD_INDEX.csv"

EXPECTED = {
    SCOPE: "3843A52A8315F5A8AF6AA071DD13FDCEF7F6A0240CBCF34E9C0C0D97B333E904",
    REWARDS: "31559C3A6106B642C1DE118C2C6C547084ECB3A3E775A6576D54DB63258B5F2F",
    EXPORTER: "500A9C9B2FC5D77E28ACA384486EE09F4B6C8266B9CCA033D744FCCEA9B9D7EC",
}
BLOCKS = (
    ("first_completion", "Hash_047ED7FFBB024AB8"),
    ("upgrade", "Hash_67699C4B88712759"),
    ("online", "Hash_412EB92DE2583FA2"),
)


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest().upper()


for path, expected in EXPECTED.items():
    actual = sha256(path)
    if actual != expected:
        raise SystemExit(f"Input hash mismatch for {path}: {actual}")

with SCOPE.open(encoding="utf-8-sig", newline="") as stream:
    missions = list(csv.DictReader(stream))
if len(missions) != 493 or len({row["mission_id"] for row in missions}) != 493:
    raise SystemExit("Expected 493 unique mission scope rows")

reward_json = json.loads(REWARDS.read_text(encoding="utf-8"))
reward_rows = reward_json["records"]
by_challenge: dict[str, dict[str, dict]] = {}
for record in reward_rows:
    challenge_blocks = by_challenge.setdefault(record["challenge"], {})
    if record["field"] in challenge_blocks:
        raise SystemExit(f"Duplicate block {record['field']} for {record['challenge']}")
    challenge_blocks[record["field"]] = record

output_rows = []
family_summary: dict[str, Counter] = {}
for mission in missions:
    challenge = mission["mission_id"]
    authored = by_challenge.get(challenge)
    if authored is None:
        raise SystemExit(f"Missing reward records for mission {challenge}")
    row = {
        "mission_id": challenge,
        "title": mission["title"],
        "family": mission["family"],
        "challenge_type": mission["challenge_type"],
        "scope_class": mission["scope_class"],
        "playability": mission["playability"],
        "reward_evidence": "RECOVERED_AUTHORED_BLOCKS",
        "delivery_status": "NOT_PROVEN",
    }
    any_payload = False
    for label, field in BLOCKS:
        block = authored.get(field)
        if block is None:
            raise SystemExit(f"Missing {field} for mission {challenge}")
        references = [item for item in block.get("rewards", []) if not item.get("null")]
        null_slots = sum(1 for item in block.get("rewards", []) if item.get("null"))
        categories = sorted({str(item.get("category")) for item in references})
        names = [str(item.get("name", "")) for item in references]
        row[f"{label}_scalar0"] = block["scalar0"]
        row[f"{label}_scalar1"] = block["scalar1"]
        row[f"{label}_ref_count"] = len(references)
        row[f"{label}_categories"] = ";".join(categories)
        row[f"{label}_reward_names"] = ";".join(names)
        row[f"{label}_null_slots"] = null_slots
        any_payload |= bool(block["scalar0"] or block["scalar1"] or references)

    row["has_authored_reward_payload"] = str(any_payload).lower()
    output_rows.append(row)
    if mission["scope_class"] == "SINGLE_PLAYER_FAMILY_CANDIDATE":
        summary = family_summary.setdefault(mission["family"], Counter())
        summary["candidate_missions"] += 1
        summary["missions_with_payload"] += int(any_payload)
        for label, field in BLOCKS:
            block = authored[field]
            references = [item for item in block.get("rewards", []) if not item.get("null")]
            summary[f"{label}_missions_with_refs"] += int(bool(references))
            summary[f"{label}_reference_count"] += len(references)
            summary[f"{label}_missions_with_scalar0"] += int(bool(block["scalar0"]))
            summary[f"{label}_missions_with_scalar1"] += int(bool(block["scalar1"]))

extra_challenges = sorted(set(by_challenge) - {row["mission_id"] for row in missions})
if set(extra_challenges) != {"otl_ind_01", "street_dtwn_01"}:
    raise SystemExit(f"Unexpected reward-only challenge IDs: {extra_challenges}")

fieldnames = list(output_rows[0])
with OUT.open("w", encoding="utf-8", newline="") as stream:
    writer = csv.DictWriter(stream, fieldnames=fieldnames, lineterminator="\n")
    writer.writeheader()
    writer.writerows(output_rows)

candidates = [row for row in missions if row["scope_class"] == "SINGLE_PLAYER_FAMILY_CANDIDATE"]
print(f"Mission rows indexed: {len(output_rows)}; single-player family candidates: {len(candidates)}")
print(f"Reward records: {len(reward_rows)}; unique challenge IDs: {len(by_challenge)}; roster misses: 0; extra IDs: {', '.join(extra_challenges)}")
print("Family payload coverage (candidate missions / with authored nonzero scalar or non-null ref):")
for family, counts in sorted(family_summary.items()):
    print(f"  {family}: {counts['candidate_missions']} / {counts['missions_with_payload']}")
print(f"Output: {OUT} ({OUT.stat().st_size} bytes), SHA-256 {sha256(OUT)}")
