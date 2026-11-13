#!/usr/bin/env python3
"""Build an owned-objective activation-mode census from the retail export."""
from __future__ import annotations

import collections
import csv
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXPORT = ROOT / "private" / "mission-audit-regenerated-20261107"
MISSIONS = EXPORT / "missions.json"
OBJECTIVES = EXPORT / "objectives.json"
OUT = ROOT / "research" / "MISSION_OBJECTIVE_ACTIVATION_CENSUS.csv"
FIELD = "Hash_D7332063BE5CC0EB"


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest().upper()


def main() -> None:
    missions = json.loads(MISSIONS.read_text(encoding="utf-8"))
    objective_records = json.loads(OBJECTIVES.read_text(encoding="utf-8"))
    by_id = {obj["id"]: obj for obj in objective_records}
    rows: dict[tuple[str, str], dict[str, str]] = {}
    unresolved = collections.Counter()
    mission_count = 0

    for mission in missions:
        detail_path = EXPORT / mission["detail"]
        if not detail_path.is_file():
            unresolved["missing_detail"] += 1
            continue
        detail = json.loads(detail_path.read_text(encoding="utf-8"))
        owned = detail.get("global_data", {}).get("fields", {}).get("ObjectivesOwned", {}).get("value", [])
        mission_record_ids = set(mission.get("objective_records", []))
        contributed = False

        for group_ref in owned:
            candidates = [
                record_id for record_id in mission_record_ids
                if record_id.endswith("/" + group_ref.get("key", ""))
                and record_id in by_id
                and by_id[record_id].get("class") == group_ref.get("class")
                and by_id[record_id].get("name") == group_ref.get("name")
            ]
            if len(candidates) != 1:
                unresolved["owned_group_ref_" + ("missing" if not candidates else "ambiguous")] += 1
                continue
            group = by_id[candidates[0]]
            objective_refs = group.get("fields", {}).get("Objectives", {}).get("value", [])

            for objective_ref in objective_refs:
                objective_candidates = [
                    record_id for record_id in mission_record_ids
                    if record_id.endswith("/" + objective_ref.get("key", ""))
                    and record_id in by_id
                    and by_id[record_id].get("class") == objective_ref.get("class")
                    and by_id[record_id].get("name") == objective_ref.get("name")
                ]
                if len(objective_candidates) != 1:
                    unresolved["objective_ref_" + ("missing" if not objective_candidates else "ambiguous")] += 1
                    continue
                objective_id = objective_candidates[0]
                objective = by_id[objective_id]
                value = objective.get("fields", {}).get(FIELD, {}).get("value")
                if isinstance(value, dict):
                    raw = value.get("raw_hex", "")
                elif value is None:
                    raw = "MISSING"
                else:
                    raw = str(value)
                key = (mission["id"], objective_id)
                rows[key] = {
                    "mission_id": mission["id"],
                    "mission_title": mission.get("title", ""),
                    "objective_id": objective_id,
                    "objective_name": objective.get("name", ""),
                    "activation_raw_hex": raw,
                }
                contributed = True

        mission_count += int(contributed)

    ordered = sorted(rows.values(), key=lambda row: (row["mission_id"], row["objective_id"]))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fields = ["mission_id", "mission_title", "objective_id", "objective_name", "activation_raw_hex"]
    with OUT.open("w", encoding="utf-8-sig", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields)
        writer.writeheader()
        writer.writerows(ordered)

    counts = collections.Counter(row["activation_raw_hex"] for row in ordered)
    mission_coverage: dict[str, set[str]] = collections.defaultdict(set)
    for row in ordered:
        mission_coverage[row["activation_raw_hex"]].add(row["mission_id"])
    coverage = ", ".join(f"{key}: {len(value)}" for key, value in sorted(mission_coverage.items()))
    print(f"catalog_missions={len(missions)} missions_with_owned_objectives={mission_count}")
    print(f"unique_mission_objective_pairs={len(ordered)} activation_counts={dict(sorted(counts.items()))}")
    print(f"mission_coverage={{{coverage}}}")
    print(f"unresolved_refs={dict(unresolved)}")
    print(f"missions_sha256={sha256(MISSIONS)}")
    print(f"objectives_sha256={sha256(OBJECTIVES)}")
    print(f"output={OUT} output_sha256={sha256(OUT)}")


if __name__ == "__main__":
    main()
