#!/usr/bin/env python3
"""Index the authored entry and exit data for retail teleport-template challenges."""
from __future__ import annotations

import csv
import hashlib
import json
import sqlite3
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MISSIONS = ROOT / "private/mission-data/missions.json"
SQLITE = ROOT / "private/mission-data/mission-data.sqlite"
TRIGGERS = ROOT / "private/mission-data/triggers.json"
OUT = ROOT / "research/MISSION_TELEPORT_INDEX.csv"
EXPECTED = {
    MISSIONS: "6D7D1741B562B1BBEF89211EED12D5CC566AA0E3C6AEE82F5B5F4BF7C534F7A9",
    SQLITE: "7DBA752D44391B932D1AD5805F28CAF95BAD0221C171B3D91BC5E80852FD8C25",
    TRIGGERS: "191BDA652B9CFB62482C9CDB7A08C79D42C9560A8D881B12CBAB54897B78F510",
}
for path, expected in EXPECTED.items():
    actual = hashlib.sha256(path.read_bytes()).hexdigest().upper()
    if actual != expected:
        raise SystemExit(f"Input hash mismatch for {path}: {actual}")

catalog = json.loads(MISSIONS.read_text(encoding="utf-8"))
teleports = [mission for mission in catalog if mission.get("template") == "teleports"]
if len(teleports) != 16:
    raise SystemExit(f"Expected 16 teleport-template records, found {len(teleports)}")

trigger_inventory = json.loads(TRIGGERS.read_text(encoding="utf-8"))
triggers_by_id = {trigger["id"].lower(): trigger for trigger in trigger_inventory}
if len(triggers_by_id) != len(trigger_inventory):
    raise SystemExit("Duplicate IDs in global trigger inventory")

db = sqlite3.connect(SQLITE)
rows = []
for mission in teleports:
    detail_path = ROOT / "private/mission-data" / mission["detail"]
    detail_bytes = detail_path.read_bytes()
    detail = json.loads(detail_bytes)
    local = next(record for record in detail["local_data"] if record["class"] == "challenge_local_data")
    local_fields = local["fields"]
    exits = local_fields.get("TeleportExitLocation", {}).get("value", [])
    ref_rows = [
        json.loads(row[0])
        for row in db.execute(
            "select json from refs where source=? and field=?",
            (local["id"], "TeleportExitLocation"),
        )
    ]
    refs_by_index = {int(ref.get("array_index", 0)): ref for ref in ref_rows}
    if len(exits) != 1 or set(refs_by_index) != {0}:
        raise SystemExit(f"Unexpected TeleportExitLocation shape for {mission['id']}")
    exit_ref = refs_by_index[0]
    exit_value = exits[0]
    trigger_ref = local_fields.get("TeleporterTrigger", {}).get("value", {})
    trigger_raw = trigger_ref.get("raw_hex", "")
    trigger_id = trigger_raw[-16:].lower() if len(trigger_raw) >= 16 else ""
    local_trigger = next(
        (volume for volume in detail.get("triggers", []) if volume["id"].lower() == trigger_id),
        None,
    )
    inventory_trigger = triggers_by_id.get(trigger_id)
    if inventory_trigger is None:
        raise SystemExit(f"TeleporterTrigger {trigger_id} missing from global inventory for {mission['id']}")
    source_world = detail["global_data"]["fields"].get("World", {}).get("value", {}).get("name", "")
    entry_locator = detail["global_data"]["fields"].get("Location", {}).get("value", {}).get("locator", "")
    rows.append({
        "mission_id": mission["id"],
        "title": mission["title"],
        "stategraph": ";".join(graph["name"] for graph in mission.get("stategraphs", [])),
        "source_world_stream": mission["world_stream"],
        "source_world": source_world,
        "entry_locator": entry_locator,
        "teleporter_trigger_id": trigger_id,
        "teleporter_trigger_name": inventory_trigger["name"],
        "teleporter_trigger_match": "true",
        "teleporter_trigger_inventory_match": "true",
        "teleporter_trigger_local_name": local_trigger["name"] if local_trigger else "",
        "teleporter_trigger_local_match": str(local_trigger is not None).lower(),
        "exit_array_count": len(exits),
        "exit_array_index": 0,
        "destination_world": exit_ref.get("name", ""),
        "destination_world_key": exit_ref.get("key", ""),
        "exit_record_raw_hex": exit_value.get("raw_hex", ""),
        "exit_trailing_words_raw": ";".join(f"{int(word):08X}" for word in exit_value.get("u32_words", [])[-2:]),
        "reference_evidence": exit_ref.get("evidence", ""),
        "detail_sha256": hashlib.sha256(detail_bytes).hexdigest().upper(),
        "runtime_status": "NOT_RUN",
        "destination_transform_status": "NOT_RESOLVED_HERE",
    })

db.close()
if sum(row["teleporter_trigger_local_match"] == "true" for row in rows) != 11:
    raise SystemExit("Unexpected local-detail TeleporterTrigger-to-volume match count")
if sum(row["teleporter_trigger_inventory_match"] == "true" for row in rows) != 16:
    raise SystemExit("Expected all TeleporterTrigger IDs to resolve in global inventory")
fields = list(rows[0])
with OUT.open("w", encoding="utf-8", newline="") as stream:
    writer = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
    writer.writeheader()
    writer.writerows(rows)
print(f"Teleport-template missions: {len(rows)}")
print(f"TeleportExitLocation arrays: {sum(int(row['exit_array_count']) for row in rows)}")
print(f"Global trigger-inventory matches: {sum(row['teleporter_trigger_inventory_match'] == 'true' for row in rows)}")
print(f"Local-detail trigger matches: {sum(row['teleporter_trigger_local_match'] == 'true' for row in rows)}")
print(f"Destination worlds: {', '.join(sorted({row['destination_world'] for row in rows}))}")
print(f"Output: {OUT}; SHA-256 {hashlib.sha256(OUT.read_bytes()).hexdigest().upper()}")
