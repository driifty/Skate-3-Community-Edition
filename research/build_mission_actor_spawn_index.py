from __future__ import annotations

import csv
import hashlib
import json
import re
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXPORT = ROOT / "private" / "mission-audit-regenerated-20261107"
SCOPE = ROOT / "private" / "missions" / "research" / "SINGLE_PLAYER_SWEEP_SCOPE.csv"
SPAWN_INDEX = ROOT / "research" / "MISSION_SPAWN_INDEX.csv"
OUTPUT = ROOT / "research" / "MISSION_ACTOR_SPAWN_INDEX.csv"
EXPECTED_HASHES = {
    EXPORT / "stategraphs.json": "2A768D136856C2F4410463E2EA724783F41193A99253BD2763398E9E66622787",
    SCOPE: "3843A52A8315F5A8AF6AA071DD13FDCEF7F6A0240CBCF34E9C0C0D97B333E904",
    SPAWN_INDEX: "70773C5D6B284CC80A1039D27F35CAF768D8EDAE3AB6C1F18AD94CFBB36D4637",
}
PARSER_SCRIPT = Path(__file__).resolve().parent / "build_mission_result_handler_index.py"
EXPECTED_PARSER_SHA256 = "4CC14BF6C0781E26AC604E9809E25AB3C5FBC45367D754AC15C41324BD118B8F"
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_mission_result_handler_index as parser

SPAWN_APIS = (
    "SpawnAIAtLocation(", "RepositionAI(", "EnterAiBasedChallenge(",
    "ExitAiBasedChallenge(", "GetLocalPlayerID(", "ToWorldFileLocation(",
    "LoadPaths(", "SetAIRespawnBehaviour(", "UnspawnAISkater(",
    "UnspawnAI(", "TeleportPlayer(", "RepositionPlayer(",
)


def main() -> None:
    for source, expected in EXPECTED_HASHES.items():
        actual = hashlib.sha256(source.read_bytes()).hexdigest().upper()
        if actual != expected:
            raise SystemExit(f"Input hash mismatch: {source}")
    parser_hash = hashlib.sha256(PARSER_SCRIPT.read_bytes()).hexdigest().upper()
    if parser_hash != EXPECTED_PARSER_SHA256:
        raise SystemExit(f"Parser helper hash mismatch: {PARSER_SCRIPT}")
    with SCOPE.open("r", encoding="utf-8-sig", newline="") as stream:
        roster = list(csv.DictReader(stream))
    graphs = json.loads((EXPORT / "stategraphs.json").read_text(encoding="utf-8"))
    by_prefix: dict[str, list[dict]] = defaultdict(list)
    for graph in graphs:
        name = str(graph.get("name", ""))
        for prefix in ("challenges/", "challenge_stategraph/"):
            if name.startswith(prefix):
                by_prefix[name[len(prefix):].split("/", 1)[0]].append(graph)

    loc_slots: dict[str, set[str]] = defaultdict(set)
    if SPAWN_INDEX.exists():
        with SPAWN_INDEX.open("r", encoding="utf-8", newline="") as stream:
            for row in csv.DictReader(stream):
                if row.get("spawn_source") == "AUTHORED_STARTLOCATION" and row.get("locator_match_status") == "EXACT_SAME_GROUP_UNIQUE_MATCH" and row.get("spawn_slot_index"):
                    loc_slots[row.get("mission_id", "")].add(row["spawn_slot_index"])

    trace_cache: dict[str, tuple[list[str], bool]] = {}
    out: list[dict[str, str]] = []
    unmatched_templates = 0
    trace_missing = 0
    missions_with_calls = 0
    for mission in roster:
        templates = [x.strip() for x in re.split(r"[;,|]", mission.get("stategraphs", "")) if x.strip()] or [""]
        matched = False
        mission_calls = []
        for template in templates:
            records = by_prefix.get(template, []) if template else []
            matched |= bool(records)
            for graph in records:
                if graph.get("class") != "challenge_messagehandlers":
                    continue
                for field in graph.get("fields", {}).values():
                    if not isinstance(field, dict):
                        continue
                    for ref in field.get("logic", []):
                        if not isinstance(ref, str):
                            continue
                        luac = Path(ref).name
                        if luac not in trace_cache:
                            binary = EXPORT / ref
                            text = binary.with_suffix(".txt")
                            if not binary.exists() or not text.exists():
                                trace_cache[luac] = ([], False)
                            else:
                                if hashlib.sha256(binary.read_bytes()).hexdigest() != binary.stem:
                                    raise SystemExit(f"Lua SHA-256 mismatch: {binary}")
                                trace_cache[luac] = (parser.call_trace(text), True)
                        calls, verified = trace_cache[luac]
                        if not verified:
                            trace_missing += 1
                            continue
                        for call_index, call in enumerate(calls):
                            if any(api in call for api in SPAWN_APIS):
                                mission_calls.append({
                                    "mission_id": mission.get("mission_id", ""),
                                    "title": mission.get("title", ""),
                                    "scope_class": mission.get("scope_class", ""),
                                    "playability": mission.get("playability", "UNKNOWN"),
                                    "family": mission.get("family", ""),
                                    "challenge_type": mission.get("challenge_type", ""),
                                    "scope_stategraph_template": template,
                                    "handler_name": graph.get("name", ""),
                                    "handler_call_ordinal": str(call_index),
                                    "spawn_api_call_trace": call,
                                    "lua_file": ref,
                                    "lua_sha256_matches_filename": "true",
                                    "same_group_start_locator_slot_count": str(len(loc_slots.get(mission.get("mission_id", ""), set()))),
                                    "handler_reachability": "NOT_PROVEN",
                                    "actor_to_slot_mapping": "UNKNOWN",
                                    "runtime_status": "NOT_RUN",
                                })
        if not matched:
            unmatched_templates += 1
        if mission_calls:
            missions_with_calls += 1
            out.extend(mission_calls)
        else:
            out.append({
                "mission_id": mission.get("mission_id", ""),
                "title": mission.get("title", ""),
                "scope_class": mission.get("scope_class", ""),
                "playability": mission.get("playability", "UNKNOWN"),
                "family": mission.get("family", ""),
                "challenge_type": mission.get("challenge_type", ""),
                "scope_stategraph_template": ";".join(templates),
                "handler_name": "", "handler_call_ordinal": "", "spawn_api_call_trace": "",
                "lua_file": "", "lua_sha256_matches_filename": "",
                "same_group_start_locator_slot_count": str(len(loc_slots.get(mission.get("mission_id", ""), set()))),
                "handler_reachability": "NO_MATCHED_CALL_FOUND",
                "actor_to_slot_mapping": "UNKNOWN", "runtime_status": "NOT_RUN",
            })

    fields = list(out[0])
    with OUTPUT.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
        writer.writeheader()
        writer.writerows(out)
    print(f"Missions represented: {len(roster)}; output rows: {len(out)}")
    print(f"Missions with traced spawn/selector calls: {missions_with_calls}")
    print(f"Roster rows without exact template-prefix graph join: {unmatched_templates}")
    print(f"Unique bytecode chunks hash-checked: {sum(valid for _, valid in trace_cache.values())}; missing/mismatched traces: {trace_missing}")


if __name__ == "__main__":
    main()