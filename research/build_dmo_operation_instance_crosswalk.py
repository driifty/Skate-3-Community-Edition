#!/usr/bin/env python3
"""Join authored mission DMO operations to same-group instances by trigger AABB."""
from __future__ import annotations

import collections
import csv
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "private" / "mission-data"
OPS = DATA / "dmo-reset-operations.json"
DMOS = DATA / "mission-dmo-audit.json"
TRIGGERS = DATA / "triggers.json"
OUT = ROOT / "research" / "MISSION_DMO_OPERATION_INSTANCE_CROSSWALK.csv"


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest().upper()


def contained(inner: dict, outer: dict) -> bool:
    return all(
        inner["aabb_min"][axis] >= outer["min"][axis]
        and inner["aabb_max"][axis] <= outer["max"][axis]
        for axis in range(3)
    )


def main() -> None:
    operations = json.loads(OPS.read_text(encoding="utf-8"))["records"]
    dmo_export = json.loads(DMOS.read_text(encoding="utf-8"))
    triggers = json.loads(TRIGGERS.read_text(encoding="utf-8"))
    by_trigger: dict[str, list[dict]] = collections.defaultdict(list)
    by_group: dict[str, list[dict]] = collections.defaultdict(list)
    for trigger in triggers:
        by_trigger[trigger["id"].lower()].append(trigger)
    for instance in dmo_export["instances"]:
        by_group[instance["mission_group"]].append(instance)

    fields = [
        "operation_index", "challenge_global_data", "operation_type_raw", "volume_id",
        "trigger_match_count", "trigger_name", "group_instance_count",
        "contained_instance_count", "contained_guids", "contained_model_ids", "contained_names",
    ]
    rows = []
    pair_types = collections.Counter()
    unique_guids = set()
    group_matches = 0
    no_contained = 0
    unresolved_trigger = 0
    for operation in operations:
        group = by_group.get(operation["challenge_global_data"], [])
        if group:
            group_matches += 1
        candidates = by_trigger.get(operation["volume_id"].lower(), [])
        trigger = candidates[0] if len(candidates) == 1 else None
        if len(candidates) != 1:
            unresolved_trigger += 1
        bounds = trigger.get("aabb") if trigger else None
        inside = [instance for instance in group if bounds and contained(instance, bounds)]
        if group and not inside:
            no_contained += 1
        for instance in inside:
            pair_types[str(operation["operation_type_raw"])] += 1
            unique_guids.add(instance["guid"])
        rows.append({
            "operation_index": operation["array_index"],
            "challenge_global_data": operation["challenge_global_data"],
            "operation_type_raw": operation["operation_type_raw"],
            "volume_id": operation["volume_id"],
            "trigger_match_count": len(candidates),
            "trigger_name": trigger.get("name", "") if trigger else "",
            "group_instance_count": len(group),
            "contained_instance_count": len(inside),
            "contained_guids": ";".join(instance["guid"] for instance in inside),
            "contained_model_ids": ";".join(instance["model_id"] for instance in inside),
            "contained_names": ";".join(instance["name"] for instance in inside),
        })

    rows.sort(key=lambda row: (row["challenge_global_data"], int(row["operation_index"])))
    with OUT.open("w", encoding="utf-8-sig", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields)
        writer.writeheader()
        writer.writerows(rows)

    print(f"operations={len(operations)} exact_group_matches={group_matches}")
    print(f"aabb_contained_operation_instance_pairs={sum(pair_types.values())} unique_instances={len(unique_guids)}")
    print(f"contained_pairs_by_operation_type={dict(sorted(pair_types.items()))}")
    print(f"matched_operations_with_zero_contained_instances={no_contained} unresolved_trigger_ids={unresolved_trigger}")
    print(f"operations_sha256={sha256(OPS)} dmo_sha256={sha256(DMOS)} triggers_sha256={sha256(TRIGGERS)}")
    print(f"output={OUT} output_sha256={sha256(OUT)}")


if __name__ == "__main__":
    main()
