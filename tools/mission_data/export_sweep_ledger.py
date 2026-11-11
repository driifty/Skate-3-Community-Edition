#!/usr/bin/env python3
"""Create a private, fillable mission bug-sweep ledger from the retail-derived index.

This is an audit aid, not a runtime input. It refuses to overwrite an existing
ledger so a rerun cannot erase tester notes or results. Duplicate rows for a
mission when testing additional save states, difficulties, or play modes.
"""
import argparse
import csv
import json
from pathlib import Path


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument(
    "--availability",
    type=Path,
    default=Path("private/missions/research/availability.json"),
)
parser.add_argument(
    "--out",
    type=Path,
    default=Path("private/missions/research/MISSION_SWEEP_LEDGER.csv"),
)
args = parser.parse_args()

repo = Path(__file__).resolve().parents[2]
source = args.availability.resolve()
output = args.out.resolve()
if not source.is_relative_to(repo / "private"):
    parser.error("availability input must stay inside private/")
if not output.is_relative_to(repo / "private"):
    parser.error("ledger output must stay inside private/")
if output.exists():
    parser.error(f"refusing to overwrite existing ledger: {output}")

records = json.loads(source.read_text(encoding="utf-8"))
columns = [
    "mission_id",
    "title",
    "family",
    "district",
    "challenge_type",
    "map_tags",
    "stategraphs",
    "progression_groups",
    "activation_candidates",
    "static_evidence_status",
    "career_save_state",
    "difficulty",
    "mode",
    "retail_build_id",
    "retail_result",
    "retail_evidence_paths",
    "native_build_id",
    "native_result",
    "native_evidence_paths",
    "signup_and_acceptance",
    "spawn_and_participants",
    "objectives_and_events",
    "live_hud_and_world_indicators",
    "success_and_failure_screens",
    "rewards_unlocks_and_save",
    "retry_continue_and_next_mission",
    "notes_and_reproduction_inputs",
]

output.parent.mkdir(parents=True, exist_ok=True)
with output.open("x", newline="", encoding="utf-8-sig") as stream:
    writer = csv.DictWriter(stream, fieldnames=columns)
    writer.writeheader()
    for record in records:
        calls = []
        for activation in record.get("activations", []):
            args_text = json.dumps(activation.get("args", []), ensure_ascii=False)
            calls.append(
                f"{activation.get('handler', '')} :: {activation.get('call', '')} "
                f"{args_text} @ pc {activation.get('pc', '')}"
            )
        writer.writerow(
            {
                "mission_id": record.get("id", ""),
                "title": record.get("title", ""),
                "family": record.get("family", ""),
                "district": record.get("district", ""),
                "challenge_type": record.get("type_value", ""),
                "map_tags": "; ".join(record.get("tags", [])),
                "stategraphs": "; ".join(
                    item.get("name", "") if isinstance(item, dict) else str(item)
                    for item in record.get("stategraphs", [])
                ),
                "progression_groups": "; ".join(record.get("groups", [])),
                "activation_candidates": " | ".join(calls),
                "static_evidence_status": "RECOVERED_STATIC_CANDIDATE_ONLY",
            }
        )

print(f"Wrote {len(records)} mission candidates to {output}")
print("Runtime result and evidence columns are blank; duplicate rows for each additional test configuration.")
