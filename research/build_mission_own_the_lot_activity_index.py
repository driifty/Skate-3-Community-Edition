#!/usr/bin/env python3
"""Crosswalk Own-the-Lots location records to their authored activity missions.

This reads only local retail-derived research exports. The CSV is an audit aid,
not a runtime input and not evidence of selector reachability or gameplay.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RESEARCH = ROOT / "research"
CATALOG = ROOT / "private/mission-audit-regenerated-20261107/missions.json"
STATIC_INDEX = RESEARCH / "MISSION_AUDIT_STATIC_INDEX.csv"
COVERAGE_INDEX = RESEARCH / "MISSION_IMPLEMENTATION_COVERAGE_INDEX.csv"
DEFAULT_OUTPUT = RESEARCH / "MISSION_OWN_THE_LOT_ACTIVITY_INDEX.csv"
EXPECTED_CATALOG_SHA256 = "6D7D1741B562B1BBEF89211EED12D5CC566AA0E3C6AEE82F5B5F4BF7C534F7A9"
EXPECTED_PARENT_COUNTS = {
    "otl_bbx_01": 8,
    "otl_dwtn_01": 9,
    "otl_dwtn_02": 10,
    "otl_dwtn_03": 10,
    "otl_indu_01": 9,
    "otl_indu_02": 8,
    "otl_indu_03": 9,
    "otl_mmcp_01": 9,
    "otl_univ_01": 6,
    "otl_univ_02": 8,
    "otl_univ_03": 9,
    "otl_univ_04": 7,
}
EXPECTED_TEMPLATE_COUNTS = {
    "freeskate_activities_gap_tag": 57,
    "freeskate_activities_simultrick": 16,
    "freeskate_activities_accumulation": 15,
    "freeskate_activities_tricklist": 14,
}


def read_csv(path: Path) -> list[dict[str, str]]:
    with path.open("r", newline="", encoding="utf-8-sig") as stream:
        return list(csv.DictReader(stream))


def read_json(path: Path) -> dict:
    return json.loads(path.read_text(encoding="utf-8"))


def field_value(fields: dict, name: str):
    item = fields.get(name, {})
    return item.get("value", "") if isinstance(item, dict) else ""


def stategraph_names(mission: dict) -> str:
    return "|".join(item.get("name", "") for item in mission.get("stategraphs", []) if item.get("name"))


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args()

    catalog_hash = hashlib.sha256(CATALOG.read_bytes()).hexdigest().upper()
    if catalog_hash != EXPECTED_CATALOG_SHA256:
        raise ValueError(f"Unexpected catalog hash: {catalog_hash}")
    catalog = read_json(CATALOG)
    catalog_by_id: dict[str, list[dict]] = {}
    for item in catalog:
        catalog_by_id.setdefault(item.get("id", ""), []).append(item)

    parent_index = {
        row["mission_id"]: row
        for row in read_csv(STATIC_INDEX)
        if row.get("mission_id") in EXPECTED_PARENT_COUNTS
    }
    coverage = {
        row["mission_id"]: row
        for row in read_csv(COVERAGE_INDEX)
        if row.get("mission_id")
    }
    if set(parent_index) != set(EXPECTED_PARENT_COUNTS):
        raise ValueError(f"Unexpected Own-the-Lots parent set: {sorted(parent_index)}")

    rows: list[dict[str, str | int]] = []
    observed_parent_counts: Counter[str] = Counter()
    observed_templates: Counter[str] = Counter()
    seen_activity_ids: set[str] = set()
    for parent_id, expected_count in EXPECTED_PARENT_COUNTS.items():
        parent_row = parent_index[parent_id]
        parent_coverage = coverage.get(parent_id, {})
        parent_detail_path = ROOT / parent_row["detail_source_path"]
        parent_detail = read_json(parent_detail_path)
        parent = parent_detail["mission"]
        activities = field_value(parent_detail["global_data"].get("fields", {}), "OnlineFreeSkateActivities")
        if not isinstance(activities, list):
            raise ValueError(f"{parent_id} has no decoded OnlineFreeSkateActivities array")
        if len(activities) != expected_count:
            raise ValueError(f"{parent_id}: expected {expected_count} activity refs, got {len(activities)}")

        for ordinal, ref in enumerate(activities):
            activity_id = ref.get("name", "")
            if not activity_id or activity_id in seen_activity_ids:
                raise ValueError(f"Missing or duplicate activity ID: {activity_id!r}")
            seen_activity_ids.add(activity_id)
            matches = catalog_by_id.get(activity_id, [])
            if len(matches) != 1:
                raise ValueError(f"Activity {activity_id} resolves to {len(matches)} catalog rows")
            child_catalog = matches[0]
            child_detail_relpath = Path("private/mission-audit-regenerated-20261107") / child_catalog["detail"]
            child_detail_path = ROOT / child_detail_relpath
            child_detail = read_json(child_detail_path)
            child = child_detail["mission"]
            if child.get("id") != activity_id:
                raise ValueError(f"Catalog/detail ID mismatch for {activity_id}")
            observed_parent_counts[parent_id] += 1
            observed_templates[child.get("template", "")] += 1
            child_coverage = coverage.get(activity_id, {})

            rows.append({
                "parent_mission_id": parent_id,
                "parent_title": parent.get("title", ""),
                "parent_record_id": parent.get("record_id", ""),
                "parent_detail_source_path": parent_row["detail_source_path"],
                "parent_detail_sha256": hashlib.sha256(parent_detail_path.read_bytes()).hexdigest().upper(),
                "parent_challenge_type": str(field_value(parent_detail["global_data"].get("fields", {}), "ChallengeType")),
                "parent_template": parent.get("template", ""),
                "parent_stategraphs": stategraph_names(parent),
                "parent_world": parent.get("world", ""),
                "parent_world_stream": parent.get("world_stream", ""),
                "parent_location_locator": parent.get("locator", ""),
                "parent_progression_groups": parent_row.get("progression_groups", ""),
                "parent_objective_count": parent.get("objective_count", 0),
                "parent_trigger_count": parent.get("trigger_count", 0),
                "parent_reward_evidence": parent_coverage.get("reward_evidence", ""),
                "parent_reward_delivery_status": parent_coverage.get("reward_delivery_status", ""),
                "activity_array_index": ordinal,
                "activity_ref_class": ref.get("class", ""),
                "activity_ref_class_id": ref.get("class_id", ""),
                "activity_ref_key": ref.get("key", ""),
                "activity_id": activity_id,
                "activity_ref_extra": ref.get("extra", ""),
                "activity_title": child.get("title", ""),
                "activity_detail_source_path": child_detail_relpath.as_posix(),
                "activity_detail_sha256": hashlib.sha256(child_detail_path.read_bytes()).hexdigest().upper(),
                "activity_challenge_type": str(field_value(child_detail.get("global_data", {}).get("fields", {}), "ChallengeType")),
                "activity_template": child.get("template", ""),
                "activity_stategraphs": stategraph_names(child),
                "activity_world": child.get("world", ""),
                "activity_world_stream": child.get("world_stream", ""),
                "activity_locator": child.get("locator", ""),
                "activity_objective_count": child.get("objective_count", 0),
                "activity_trigger_count": child.get("trigger_count", 0),
                "activity_result_handler_count": child_coverage.get("template_joined_result_handler_count", ""),
                "activity_result_api_calls": child_coverage.get("result_api_calls", ""),
                "activity_hud_handler_count": child_coverage.get("template_joined_hud_handler_count", ""),
                "activity_hud_api_calls": child_coverage.get("hud_api_calls", ""),
                "activity_reward_evidence": child_coverage.get("reward_evidence", ""),
                "activity_reward_delivery_status": child_coverage.get("reward_delivery_status", ""),
                "activity_retail_run_status": child_coverage.get("retail_run_status", ""),
            })

    if sum(observed_parent_counts.values()) != 102 or observed_templates != Counter(EXPECTED_TEMPLATE_COUNTS):
        raise ValueError(f"Unexpected activity census: {sum(observed_parent_counts.values())}, {dict(observed_templates)}")
    if len(seen_activity_ids) != 102:
        raise ValueError(f"Expected 102 unique activity IDs, got {len(seen_activity_ids)}")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)

    print(f"Wrote {len(rows)} authored activity references to {args.output}")
    print(f"Unique activity IDs: {len(seen_activity_ids)}; catalog SHA-256: {catalog_hash}")
    print("Parent counts: " + ", ".join(f"{key}={observed_parent_counts[key]}" for key in EXPECTED_PARENT_COUNTS))
    print("Template counts: " + ", ".join(f"{key}={observed_templates[key]}" for key in EXPECTED_TEMPLATE_COUNTS))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
