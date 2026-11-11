#!/usr/bin/env python3
"""Join existing mission audit indexes into a one-row-per-definition worksheet.

All inputs are local retail-derived research exports under research/ and private/.
This output is an audit aid only: authored/static leads are not proof of reachability,
retail runtime behavior, or a complete ISO/default.xex + TU3 producer.
"""
from __future__ import annotations

import argparse
import csv
from collections import defaultdict
from pathlib import Path
from typing import Iterable

ROOT = Path(__file__).resolve().parents[1]
RESEARCH = ROOT / "research"
DEFAULT_OUTPUT = RESEARCH / "MISSION_IMPLEMENTATION_COVERAGE_INDEX.csv"

SOURCES = {
    "mission": RESEARCH / "MISSION_AUDIT_STATIC_INDEX.csv",
    "hud": RESEARCH / "MISSION_HUD_TIMER_HANDLER_INDEX.csv",
    "result": RESEARCH / "MISSION_RESULT_HANDLER_INDEX.csv",
    "reward": RESEARCH / "MISSION_REWARD_INDEX.csv",
    "spawn": RESEARCH / "MISSION_SPAWN_INDEX.csv",
    "actor": RESEARCH / "MISSION_ACTOR_SPAWN_INDEX.csv",
    "teleport": RESEARCH / "MISSION_TELEPORT_INDEX.csv",
}


def read_csv(path: Path) -> list[dict[str, str]]:
    with path.open("r", newline="", encoding="utf-8-sig") as stream:
        return list(csv.DictReader(stream))


def group_by_id(rows: Iterable[dict[str, str]]) -> dict[str, list[dict[str, str]]]:
    groups: dict[str, list[dict[str, str]]] = defaultdict(list)
    for row in rows:
        if row.get("mission_id"):
            groups[row["mission_id"]].append(row)
    return groups


def unique_values(rows: Iterable[dict[str, str]], field: str) -> str:
    values: list[str] = []
    seen: set[str] = set()
    for row in rows:
        value = (row.get(field) or "").strip()
        if value and value not in seen:
            seen.add(value)
            values.append(value)
    return "|".join(values)


def first(rows: list[dict[str, str]], field: str) -> str:
    return rows[0].get(field, "") if rows else ""


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args()

    loaded = {name: read_csv(path) for name, path in SOURCES.items()}
    grouped = {name: group_by_id(rows) for name, rows in loaded.items()}
    base_rows = loaded["mission"]
    base_ids = [row["mission_id"] for row in base_rows if row.get("mission_id")]
    if len(base_ids) != len(set(base_ids)):
        raise ValueError("Mission audit static index has duplicate mission_id values.")

    fields = [
        "mission_id", "title", "scope_class", "playability", "family",
        "challenge_type", "definition_template", "stategraph_templates",
        "district", "world", "progression_groups", "activation_candidates",
        "objective_group_names", "owned_objective_count", "owned_objective_names",
        "failure_objective_count", "failure_objective_names", "objective_api_gap_count",
        "objective_api_gap_names",
        "signup_locator_names", "authored_start_locator_names", "spawn_index_row_count", "spawn_sources",
        "spawn_join_statuses", "start_reference_groups", "spawn_slots",
        "spawn_slot_roles", "actor_spawn_call_count", "actor_spawn_handler_names",
        "actor_to_slot_mapping_statuses",
        "template_joined_hud_handler_count", "template_joined_hud_handler_names", "hud_components",
        "hud_api_calls", "timer_api_calls", "objective_indicator_api_calls",
        "hud_join_status", "hud_runtime_status",
        "template_joined_result_handler_count", "template_joined_result_handler_names", "result_api_calls",
        "result_join_status", "result_runtime_status",
        "reward_evidence", "reward_delivery_status", "has_authored_reward_payload",
        "first_completion_reward_names", "upgrade_reward_names", "online_reward_names",
        "teleporter_entry_locators", "teleporter_destination_worlds",
        "teleporter_destination_statuses",
        "retail_run_status", "native_run_status", "retail_capture_status",
        "save_reload_status", "coverage_note",
    ]

    output: list[dict[str, str | int]] = []
    for mission in base_rows:
        mid = mission["mission_id"]
        spawn = grouped["spawn"].get(mid, [])
        actor = grouped["actor"].get(mid, [])
        tele = grouped["teleport"].get(mid, [])
        hud = grouped["hud"].get(mid, [])
        result = grouped["result"].get(mid, [])
        reward = grouped["reward"].get(mid, [])

        actor_calls = [r for r in actor if (r.get("spawn_api_call_trace") or "").strip()]
        row: dict[str, str | int] = {
            "mission_id": mid,
            "title": mission.get("title", ""),
            "scope_class": mission.get("scope_class", ""),
            "playability": mission.get("playability", ""),
            "family": mission.get("family", ""),
            "challenge_type": mission.get("challenge_type", ""),
            "definition_template": mission.get("definition_template", ""),
            "stategraph_templates": mission.get("stategraph_templates", ""),
            "district": mission.get("district", ""),
            "world": mission.get("world", ""),
            "progression_groups": mission.get("progression_groups", ""),
            "activation_candidates": mission.get("activation_or_deactivation_candidates", ""),
            "objective_group_names": mission.get("objective_group_names", ""),
            "owned_objective_count": mission.get("owned_objective_record_count", ""),
            "owned_objective_names": mission.get("owned_objective_names", ""),
            "failure_objective_count": mission.get("failure_objective_record_count", ""),
            "failure_objective_names": mission.get("failure_objective_names", ""),
            "objective_api_gap_count": mission.get("objective_api_gap_scan_row_count", ""),
            "objective_api_gap_names": mission.get("objective_api_gap_scan_names", ""),
            "signup_locator_names": mission.get("map_location_locator", ""),
            "authored_start_locator_names": mission.get("local_start_location_names", ""),
            "spawn_index_row_count": len(spawn),
            "spawn_sources": unique_values(spawn, "spawn_source"),
            "spawn_join_statuses": unique_values(spawn, "join_status"),
            "start_reference_groups": unique_values(spawn, "start_ref_group"),
            "spawn_slots": unique_values(spawn, "spawn_slot_index"),
            "spawn_slot_roles": unique_values(spawn, "spawn_slot_role"),
            "actor_spawn_call_count": len(actor_calls),
            "actor_spawn_handler_names": unique_values(actor_calls, "handler_name"),
            "actor_to_slot_mapping_statuses": unique_values(actor, "actor_to_slot_mapping"),
            "template_joined_hud_handler_count": first(hud, "ui_call_handler_count"),
            "template_joined_hud_handler_names": first(hud, "ui_handler_names"),
            "hud_components": first(hud, "hud_components_referenced"),
            "hud_api_calls": first(hud, "hud_api_calls"),
            "timer_api_calls": first(hud, "timer_api_calls"),
            "objective_indicator_api_calls": first(hud, "objective_indicator_api_calls"),
            "hud_join_status": first(hud, "join_status"),
            "hud_runtime_status": first(hud, "runtime_status"),
            "template_joined_result_handler_count": first(result, "result_related_handler_count"),
            "template_joined_result_handler_names": first(result, "result_related_handler_names"),
            "result_api_calls": first(result, "observed_result_api_calls"),
            "result_join_status": first(result, "join_status"),
            "result_runtime_status": first(result, "runtime_status"),
            "reward_evidence": first(reward, "reward_evidence"),
            "reward_delivery_status": first(reward, "delivery_status"),
            "has_authored_reward_payload": first(reward, "has_authored_reward_payload"),
            "first_completion_reward_names": first(reward, "first_completion_reward_names"),
            "upgrade_reward_names": first(reward, "upgrade_reward_names"),
            "online_reward_names": first(reward, "online_reward_names"),
            "teleporter_entry_locators": unique_values(tele, "entry_locator"),
            "teleporter_destination_worlds": unique_values(tele, "destination_world"),
            "teleporter_destination_statuses": unique_values(tele, "destination_transform_status"),
            "retail_run_status": mission.get("retail_run_status", ""),
            "native_run_status": mission.get("native_run_status", ""),
            "retail_capture_status": mission.get("retail_capture_status", ""),
            "save_reload_status": mission.get("save_reload_status", ""),
            "coverage_note": "STATIC_TEMPLATE_JOIN_ONLY; handler/API call traces are shared-template evidence, not per-mission reachability or runtime behavior",
        }
        output.append(row)

    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields)
        writer.writeheader()
        writer.writerows(output)

    print(f"mission definitions: {len(output)}")
    for name, rows in loaded.items():
        linked = sum(1 for mid in base_ids if mid in grouped[name])
        print(f"{name}: source_rows={len(rows)}; definitions_with_join_rows={linked}")
    print(f"output: {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
