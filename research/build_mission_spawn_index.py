from __future__ import annotations

import csv
import hashlib
import json
import sys
from collections import defaultdict, Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXPORT = ROOT / "private" / "mission-audit-regenerated-20261107"
SCOPE = ROOT / "private" / "missions" / "research" / "SINGLE_PLAYER_SWEEP_SCOPE.csv"
OUTPUT = ROOT / "research" / "MISSION_SPAWN_INDEX.csv"
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_mission_audit_static_index as common


def origin(matrix):
    if not isinstance(matrix, list) or len(matrix) < 4 or not isinstance(matrix[3], list) or len(matrix[3]) < 3:
        return ("", "", "")
    return tuple(matrix[3][i] for i in range(3))


def matrix_json(value):
    return json.dumps(value, separators=(",", ":"), ensure_ascii=False) if value is not None else ""


def append_transform(rows, base, locator_record, join_status):
    locator_matrix = locator_record.get("matrix") if isinstance(locator_record, dict) else None
    lx, ly, lz = origin(locator_matrix)
    slots = locator_record.get("spawn_matrices", []) if isinstance(locator_record, dict) else []
    if not isinstance(slots, list):
        slots = []
    if not slots:
        rows.append({
            **base, "locator_record_group": locator_record.get("group", "") if locator_record else "",
            "locator_stream": locator_record.get("stream", "") if locator_record else "",
            "locator_arena": locator_record.get("arena", "") if locator_record else "",
            "locator_source_offset": locator_record.get("source_offset", "") if locator_record else "",
            "locator_position_x": lx, "locator_position_y": ly, "locator_position_z": lz,
            "locator_matrix_json": matrix_json(locator_matrix), "spawn_slot_index": "",
            "spawn_slot_role": "UNKNOWN", "spawn_position_x": "", "spawn_position_y": "",
            "spawn_position_z": "", "spawn_matrix_json": "", "join_status": join_status,
        })
        return
    for index, spawn_matrix in enumerate(slots):
        sx, sy, sz = origin(spawn_matrix)
        rows.append({
            **base, "locator_record_group": locator_record.get("group", "") if locator_record else "",
            "locator_stream": locator_record.get("stream", "") if locator_record else "",
            "locator_arena": locator_record.get("arena", "") if locator_record else "",
            "locator_source_offset": locator_record.get("source_offset", "") if locator_record else "",
            "locator_position_x": lx, "locator_position_y": ly, "locator_position_z": lz,
            "locator_matrix_json": matrix_json(locator_matrix), "spawn_slot_index": index,
            "spawn_slot_role": "UNKNOWN", "spawn_position_x": sx, "spawn_position_y": sy,
            "spawn_position_z": sz, "spawn_matrix_json": matrix_json(spawn_matrix),
            "join_status": join_status,
        })


def main() -> None:
    scope_rows = common.read_csv(SCOPE)
    scope_by_id = {row["mission_id"]: row for row in scope_rows}
    if len(scope_by_id) != len(scope_rows):
        raise SystemExit("Duplicate mission IDs in scope roster")

    local = defaultdict(list)
    for item in json.loads((EXPORT / "mission-locators.json").read_text(encoding="utf-8")):
        local[item.get("locator", "")].append(item)
    global_items = defaultdict(list)
    for item in json.loads((EXPORT / "locators.json").read_text(encoding="utf-8")):
        global_items[item.get("locator", "")].append(item)

    output_rows: list[dict] = []
    start_statuses: Counter[str] = Counter()
    mission_count = 0
    map_count = 0
    for path in sorted((EXPORT / "missions").glob("*.json")):
        detail = json.loads(path.read_text(encoding="utf-8"))
        mission = detail.get("mission", {})
        mission_id = mission.get("id", "")
        scope = scope_by_id.get(mission_id)
        if scope is None:
            raise SystemExit(f"Mission detail absent from scope roster: {mission_id}")
        mission_count += 1
        source_hash = hashlib.sha256(path.read_bytes()).hexdigest()
        shared = {
            "mission_id": mission_id, "title": mission.get("title", ""),
            "scope_class": scope.get("scope_class", ""), "playability": scope.get("playability", "UNKNOWN"),
            "family": scope.get("family", ""), "challenge_type": scope.get("challenge_type", ""),
            "scope_stategraph_templates": scope.get("stategraphs", ""),
            "detail_source_path": str(path.relative_to(ROOT)).replace("\\", "/"),
            "detail_source_sha256": source_hash,
        }

        map_matches = mission.get("location_matches", [])
        map_count += len(map_matches)
        if map_matches:
            for map_index, item in enumerate(map_matches):
                base = {
                    **shared, "spawn_source": "SIGNUP_MAP_LOCATION", "source_index": map_index,
                    "locator_name": item.get("locator", ""), "start_ref_pointer": "",
                    "locator_match_status": "DETAIL_LOCATION_MATCH",
                }
                append_transform(output_rows, base, item, "RECOVERED_DETAIL_LOCATION_TRANSFORM")
        else:
            output_rows.append({
                **shared, "spawn_source": "SIGNUP_MAP_LOCATION", "source_index": "",
                "locator_name": "", "start_ref_pointer": "", "locator_match_status": "NO_DETAIL_LOCATION_MATCH",
                "locator_record_group": "", "locator_stream": "", "locator_arena": "", "locator_source_offset": "",
                "locator_position_x": "", "locator_position_y": "", "locator_position_z": "", "locator_matrix_json": "",
                "spawn_slot_index": "", "spawn_slot_role": "UNKNOWN", "spawn_position_x": "", "spawn_position_y": "",
                "spawn_position_z": "", "spawn_matrix_json": "", "join_status": "NO_MAP_LOCATION_MATCH",
            })

        starts = []
        for local_record in detail.get("local_data", []):
            fields = local_record.get("fields", {})
            field = fields.get("StartLocation", {})
            if not isinstance(field, dict):
                continue
            ref = field.get("value")
            name = common.ref_name(ref)
            if name:
                starts.append((name, ref.get("pointer", "") if isinstance(ref, dict) else "", local_record.get("name", "")))
        unique_starts = []
        for name, pointer, ref_group in starts:
            if (name, pointer, ref_group) not in unique_starts:
                unique_starts.append((name, pointer, ref_group))

        if not unique_starts:
            start_statuses["NO_NONEMPTY_STARTLOCATION_REF"] += 1
            output_rows.append({
                **shared, "spawn_source": "AUTHORED_STARTLOCATION", "source_index": "",
                "locator_name": "", "start_ref_pointer": "", "start_ref_group": "", "locator_match_status": "NO_NONEMPTY_STARTLOCATION_REF",
                "locator_record_group": "", "locator_stream": "", "locator_arena": "", "locator_source_offset": "",
                "locator_position_x": "", "locator_position_y": "", "locator_position_z": "", "locator_matrix_json": "",
                "spawn_slot_index": "", "spawn_slot_role": "UNKNOWN", "spawn_position_x": "", "spawn_position_y": "",
                "spawn_position_z": "", "spawn_matrix_json": "", "join_status": "NO_STARTLOCATION_REFERENCE",
            })
            continue

        for ref_index, (name, pointer, ref_group) in enumerate(unique_starts):
            candidates = local.get(name, [])
            same_group = [item for item in candidates if item.get("group", "") == ref_group]
            other_group = [item for item in candidates if item.get("group", "") != ref_group]
            global_candidates = global_items.get(name, [])
            if len(same_group) == 1:
                status = "EXACT_SAME_GROUP_UNIQUE_MATCH"
                records = [(item, "SAME_GROUP_LOCATOR_MATCH") for item in same_group]
            elif len(same_group) > 1:
                status = "AMBIGUOUS_SAME_GROUP_MATCH"
                records = [(item, "SAME_GROUP_LOCATOR_AMBIGUOUS") for item in same_group]
            elif other_group:
                status = "OTHER_GROUP_ONLY_NAME_MATCH"
                records = [(item, "CROSS_GROUP_LOCATOR_CANDIDATE") for item in other_group]
            elif global_candidates:
                status = "GLOBAL_LOCATOR_ONLY_NAME_MATCH"
                records = [(item, "GLOBAL_LOCATOR_CANDIDATE") for item in global_candidates]
            else:
                status = "NO_EXACT_LOCATOR_NAME_MATCH"
                records = []
            start_statuses[status] += 1
            base = {
                **shared, "spawn_source": "AUTHORED_STARTLOCATION", "source_index": ref_index,
                "locator_name": name, "start_ref_pointer": pointer, "start_ref_group": ref_group,
                "locator_match_status": status,
            }
            if records:
                for item, record_scope in records:
                    append_transform(output_rows, base, item, record_scope)
            else:
                append_transform(output_rows, base, None, status)
    if mission_count != len(scope_by_id):
        raise SystemExit(f"Detail count {mission_count} does not match roster count {len(scope_by_id)}")
    fields = [
        "mission_id", "title", "scope_class", "playability", "family", "challenge_type",
        "scope_stategraph_templates", "spawn_source", "source_index", "locator_name", "start_ref_pointer", "start_ref_group",
        "locator_match_status", "locator_record_group", "locator_stream", "locator_arena", "locator_source_offset",
        "locator_position_x", "locator_position_y", "locator_position_z", "locator_matrix_json",
        "spawn_slot_index", "spawn_slot_role", "spawn_position_x", "spawn_position_y", "spawn_position_z",
        "spawn_matrix_json", "join_status", "detail_source_path", "detail_source_sha256",
    ]
    with OUTPUT.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
        writer.writeheader()
        writer.writerows(output_rows)
    print(f"Missions joined one-to-one: {mission_count}")
    print(f"Transform rows (map locations plus authored start locators/slots): {len(output_rows)}")
    print(f"Authored StartLocation status by mission: {dict(start_statuses)}")
    print(f"Mission signup/map location matches: {map_count}")


if __name__ == "__main__":
    main()