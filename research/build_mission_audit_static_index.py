from __future__ import annotations

import csv
import hashlib
import json
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXPORT = ROOT / "private" / "mission-audit-regenerated-20261107"
SCOPE_CSV = ROOT / "private" / "missions" / "research" / "SINGLE_PLAYER_SWEEP_SCOPE.csv"
GAP_CSV = EXPORT / "objective-api-gaps-restart-20261107.csv"
OUTPUT = ROOT / "research" / "MISSION_AUDIT_STATIC_INDEX.csv"


def read_csv(path: Path) -> list[dict[str, str]]:
    with path.open("r", encoding="utf-8-sig", newline="") as stream:
        return list(csv.DictReader(stream))


def ref_name(value: object) -> str:
    if isinstance(value, dict):
        return str(value.get("locator", "") or "").strip()
    if isinstance(value, str):
        return value.strip()
    return ""


def field_value(fields: dict, name: str):
    field = fields.get(name)
    return field.get("value") if isinstance(field, dict) else None


def names_for(records: list[dict]) -> str:
    result = []
    for record in records:
        value = field_value(record.get("fields", {}), "Name") or record.get("name")
        if value and str(value) not in result:
            result.append(str(value))
    return "; ".join(result)


def joined(values) -> str:
    return "; ".join(sorted({str(value) for value in values if value not in (None, "")}))


def main() -> None:
    scope_rows = read_csv(SCOPE_CSV)
    scope_by_id = {row["mission_id"]: row for row in scope_rows}
    if len(scope_by_id) != len(scope_rows):
        raise SystemExit("Scope roster contains duplicate mission IDs; refusing to merge ambiguously.")

    detail_by_id = {}
    for path in sorted((EXPORT / "missions").glob("*.json")):
        detail = json.loads(path.read_text(encoding="utf-8"))
        mission_id = detail["mission"]["id"]
        if mission_id in detail_by_id:
            raise SystemExit(f"Duplicate mission detail ID: {mission_id}")
        detail_by_id[mission_id] = (path, detail)

    missing_details = sorted(set(scope_by_id) - set(detail_by_id))
    extra_details = sorted(set(detail_by_id) - set(scope_by_id))
    if missing_details or extra_details:
        raise SystemExit(
            f"Scope/detail mismatch; missing={missing_details[:10]}, extra={extra_details[:10]}"
        )

    local_locators = defaultdict(list)
    for locator in json.loads((EXPORT / "mission-locators.json").read_text(encoding="utf-8")):
        local_locators[locator.get("locator", "")].append(locator)
    global_locators = defaultdict(list)
    for locator in json.loads((EXPORT / "locators.json").read_text(encoding="utf-8")):
        global_locators[locator.get("locator", "")].append(locator)

    gaps_by_id = defaultdict(list)
    for row in read_csv(GAP_CSV):
        gaps_by_id[row["mission_id"]].append(row)

    columns = [
        "mission_id", "title", "scope_class", "playability", "scope_reason",
        "family", "challenge_type", "challenge_type_raw_hex", "district",
        "world", "world_stream", "definition_record_id", "definition_template",
        "stategraph_templates", "progression_groups",
        "activation_or_deactivation_candidates", "map_location_locator",
        "map_location_match_count", "map_location_spawn_matrix_counts",
        "local_start_location_names", "start_locator_match_status",
        "start_locator_record_match_count", "start_locator_groups",
        "start_locator_spawn_matrix_counts", "objective_group_count",
        "objective_group_names", "owned_objective_record_count",
        "owned_objective_names", "failure_objective_record_count",
        "failure_objective_names", "trigger_record_count", "mission_time_limit",
        "objective_api_gap_scan_row_count", "objective_api_gap_scan_names",
        "objective_api_gap_scan_call_occurrences", "detail_source_path",
        "detail_source_sha256", "static_data_evidence", "retail_run_status",
        "native_run_status", "retail_capture_status", "save_reload_status",
        "bugtest_notes",
    ]
    rows = []
    for mission_id, scope in sorted(scope_by_id.items()):
        path, detail = detail_by_id[mission_id]
        mission = detail.get("mission", {})
        global_fields = detail.get("global_data", {}).get("fields", {})
        local_data = detail.get("local_data", [])
        start_names = []
        for local in local_data:
            field = local.get("fields", {}).get("StartLocation", {})
            name = ref_name(field.get("value"))
            if name and name not in start_names:
                start_names.append(name)
        start_matches = [record for name in start_names for record in local_locators.get(name, [])]
        global_matches = [record for name in start_names for record in global_locators.get(name, [])]
        per_name_counts = [len(local_locators.get(name, [])) for name in start_names]
        if not start_names:
            start_status = "NO_NONEMPTY_STARTLOCATION_REF"
        elif any(count > 1 for count in per_name_counts):
            start_status = "AMBIGUOUS_EXACT_NAME_MATCH"
        elif any(count == 0 and global_locators.get(name) for name, count in zip(start_names, per_name_counts)):
            start_status = "GLOBAL_LOCATOR_ONLY"
        elif any(count == 0 for count in per_name_counts):
            start_status = "NO_EXACT_LOCATOR_MATCH"
        else:
            start_status = "EXACT_MISSION_LOCATOR_NAME_MATCH"

        objective_records = detail.get("objectives", [])
        groups = [x for x in objective_records if x.get("class") == "challenge_objectives_group"]
        owned = [x for x in objective_records if x.get("class") == "challenge_objective"]
        failures = [x for x in objective_records if x.get("class") == "challenge_failure_objective"]
        map_matches = mission.get("location_matches", [])
        api_rows = gaps_by_id.get(mission_id, [])
        api_names = []
        api_occurrences = 0
        for api_row in api_rows:
            api_occurrences += int(api_row.get("missing_api_call_occurrences") or 0)
            for item in (api_row.get("missing_api_names") or "").split(";"):
                item = item.strip()
                if item and item not in api_names:
                    api_names.append(item)
        type_value = field_value(global_fields, "ChallengeType")
        rows.append({
            "mission_id": mission_id,
            "title": scope.get("title") or mission.get("title", ""),
            "scope_class": scope.get("scope_class", ""),
            "playability": scope.get("playability", "UNKNOWN"),
            "scope_reason": scope.get("scope_reason", ""),
            "family": scope.get("family", ""),
            "challenge_type": scope.get("challenge_type", ""),
            "challenge_type_raw_hex": type_value.get("raw_hex", "") if isinstance(type_value, dict) else "",
            "district": scope.get("district", ""),
            "world": mission.get("world", ""),
            "world_stream": mission.get("world_stream", ""),
            "definition_record_id": mission.get("record_id", ""),
            "definition_template": mission.get("template", ""),
            "stategraph_templates": joined(x.get("name") for x in mission.get("stategraphs", [])),
            "progression_groups": scope.get("progression_groups", ""),
            "activation_or_deactivation_candidates": scope.get("activation_or_deactivation_candidates", ""),
            "map_location_locator": ref_name(field_value(global_fields, "Location")) or mission.get("locator", ""),
            "map_location_match_count": len(map_matches),
            "map_location_spawn_matrix_counts": joined(len(x.get("spawn_matrices", [])) for x in map_matches),
            "local_start_location_names": joined(start_names),
            "start_locator_match_status": start_status,
            "start_locator_record_match_count": len(start_matches),
            "start_locator_groups": joined(x.get("group") for x in start_matches),
            "start_locator_spawn_matrix_counts": joined(len(x.get("spawn_matrices", [])) for x in start_matches),
            "objective_group_count": len(groups),
            "objective_group_names": names_for(groups),
            "owned_objective_record_count": len(owned),
            "owned_objective_names": names_for(owned),
            "failure_objective_record_count": len(failures),
            "failure_objective_names": names_for(failures),
            "trigger_record_count": len(detail.get("triggers", [])),
            "mission_time_limit": mission.get("time_limit") if mission.get("time_limit") is not None else "",
            "objective_api_gap_scan_row_count": len(api_rows),
            "objective_api_gap_scan_names": "; ".join(sorted(api_names)),
            "objective_api_gap_scan_call_occurrences": api_occurrences,
            "detail_source_path": path.relative_to(ROOT).as_posix(),
            "detail_source_sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
            "static_data_evidence": "RECOVERED_FROM_RETAIL_DERIVED_EXPORT",
            "retail_run_status": "NOT_RUN",
            "native_run_status": "NOT_RUN",
            "retail_capture_status": "NOT_CAPTURED_PER_RECORD",
            "save_reload_status": "NOT_RUN",
            "bugtest_notes": "",
        })

    with OUTPUT.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=columns, lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)

    print(f"Wrote {len(rows)} mission rows to {OUTPUT.relative_to(ROOT)}")
    print(f"Scope/detail IDs: {len(scope_by_id)} one-to-one; start refs: {sum(bool(r['local_start_location_names']) for r in rows)}")
    print(f"Objective API gap-scan rows attached: {sum(int(r['objective_api_gap_scan_row_count']) > 0 for r in rows)}")
    print("All runtime, capture and save/reload columns are initialized as not run.")


if __name__ == "__main__":
    main()