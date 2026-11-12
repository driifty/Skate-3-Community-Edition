#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Resolve challenge DMO reset-operation records to their retail trigger volumes.

Audit-only: reads the existing typed/raw mission-data export plus the user's
retail db.big and writes a provenance-bearing JSON file under private/.
It does not produce a runtime input or replace the mission exporter's readers.
"""
from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import sqlite3


FIELD_KEY = "915C7BF8B06D5A58"
FIELD_NAME = f"Hash_{FIELD_KEY}"
EXPECTED_CLASS = "challenge_global_data"
EXPECTED_TYPE = "Sk8::Challenge::tDMOResetInfo"


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def heap_string(heap: bytes, offset: int) -> str:
    if offset < 0 or offset >= len(heap):
        raise ValueError(f"heap offset {offset} outside heap size {len(heap)}")
    end = heap.find(b"\0", offset)
    if end < 0:
        raise ValueError(f"heap string at {offset} is not null terminated")
    return heap[offset:end].decode("utf-8")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game-data", type=Path, required=True,
                        help="User-owned extracted retail data directory")
    parser.add_argument("--catalog", type=Path,
                        default=Path("private/mission-data"),
                        help="Existing output directory from export.py")
    parser.add_argument("--out", type=Path,
                        default=Path("private/mission-data/dmo-reset-operations.json"))
    args = parser.parse_args()

    out = args.out.resolve()
    if "private" not in {part.lower() for part in out.parts}:
        raise ValueError("Audit output must remain below a private directory")

    db_big = args.game_data / "big/db.big"
    catalog_db = args.catalog / "mission-data.sqlite"
    schema_path = args.catalog / "schema.json"
    triggers_path = args.catalog / "triggers.json"
    for path in (db_big, catalog_db, schema_path, triggers_path):
        if not path.is_file():
            raise FileNotFoundError(path)

    schema = json.loads(schema_path.read_text(encoding="utf-8"))
    field_rows = [
        (item["class"], field)
        for item in schema
        for field in item.get("fields", [])
        if field.get("key", "").upper() == FIELD_KEY
    ]
    if len(field_rows) != 1:
        raise ValueError(f"expected one schema row for {FIELD_KEY}, got {len(field_rows)}")
    field_class, schema_field = field_rows[0]
    if field_class != EXPECTED_CLASS or schema_field.get("type_name") != EXPECTED_TYPE:
        raise ValueError(
            f"unexpected {FIELD_KEY} schema: {field_class} / "
            f"{schema_field.get('type_name')}"
        )

    trigger_rows = json.loads(triggers_path.read_text(encoding="utf-8"))
    trigger_by_id: dict[str, dict] = {}
    duplicate_ids: set[str] = set()
    for trigger in trigger_rows:
        key = trigger["id"].lower()
        if key in trigger_by_id:
            duplicate_ids.add(key)
        trigger_by_id[key] = trigger
    if duplicate_ids:
        raise ValueError(f"trigger IDs are not unique: {sorted(duplicate_ids)[:8]}")

    heaps: dict[Path, tuple[bytes, str]] = {}
    records: list[dict] = []
    with sqlite3.connect(catalog_db) as catalog:
        rows = catalog.execute(
            "SELECT id, vault, name, json FROM collections "
            "WHERE class = ? ORDER BY name, vault, id",
            (EXPECTED_CLASS,),
        )
        for collection_id, vault, collection_name, raw_json in rows:
            fields = json.loads(raw_json).get("fields", {})
            field = fields.get(FIELD_NAME)
            if field is None:
                continue
            array = field.get("array", {})
            for index, raw_hex in enumerate(array.get("items", [])):
                payload = bytes.fromhex(raw_hex)
                if len(payload) != 24:
                    raise ValueError(
                        f"{collection_id}[{index}] has {len(payload)} bytes, expected 24"
                    )
                heap_path = (args.catalog / "raw/db" / vault).with_suffix(".bin")
                if heap_path not in heaps:
                    raw_heap = heap_path.read_bytes()
                    heaps[heap_path] = (raw_heap, sha256(heap_path))
                heap, heap_hash = heaps[heap_path]

                operation_type = int.from_bytes(payload[0:4], "big")
                volume_name_offset = int.from_bytes(payload[8:12], "big")
                volume_instance_name = heap_string(heap, volume_name_offset)
                volume_id = payload[16:24].hex()
                trigger = trigger_by_id.get(volume_id)
                parts = volume_instance_name.split("|")
                encoded_name = parts[-2] if len(parts) >= 3 else None
                encoded_id = parts[-1].removeprefix("0x").lower() if parts else None
                records.append({
                    "collection_id": collection_id,
                    "vault": vault,
                    "challenge_global_data": collection_name,
                    "array_index": index,
                    "raw_hex": raw_hex.lower(),
                    "operation_type_raw": operation_type,
                    "volume_heap_offset": volume_name_offset,
                    "volume_instance_name": volume_instance_name,
                    "volume_id": volume_id,
                    "trigger_name": trigger.get("name") if trigger else None,
                    "trigger_full_name": trigger.get("full_name") if trigger else None,
                    "trigger_group_kind": trigger.get("group_kind") if trigger else None,
                    "trigger_source_offset": trigger.get("source_offset") if trigger else None,
                    "trigger_id_match": trigger is not None,
                    "volume_name_match": trigger is not None and encoded_name == trigger.get("name"),
                    "volume_id_in_heap_name_match": trigger is not None and encoded_id == volume_id,
                    "source_vault_heap_sha256": heap_hash,
                })

    type_counts = Counter(record["operation_type_raw"] for record in records)
    payload = {
        "status": "RECOVERED authored field and trigger-ID join; audit-only",
        "field": {
            "owner_class": field_class,
            "field_key": FIELD_KEY,
            "type_name": EXPECTED_TYPE,
            "raw_record_size": schema_field.get("size"),
            "array_element_size": schema_field.get("size"),
        },
        "sources": {
            "db_big_sha256": sha256(db_big),
            "mission_data_sqlite_sha256": sha256(catalog_db),
            "schema_sha256": sha256(schema_path),
            "triggers_sha256": sha256(triggers_path),
        },
        "counts": {
            "challenge_global_data_rows": catalog.execute(
                "SELECT COUNT(*) FROM collections WHERE class = ?",
                (EXPECTED_CLASS,),
            ).fetchone()[0],
            "records": len(records),
            "collections_with_records": len({r["collection_id"] for r in records}),
            "operation_type_raw": {str(k): type_counts[k] for k in sorted(type_counts)},
            "trigger_id_matches": sum(r["trigger_id_match"] for r in records),
            "heap_name_matches": sum(r["volume_name_match"] for r in records),
            "embedded_id_matches": sum(r["volume_id_in_heap_name_match"] for r in records),
        },
        "records": records,
        "limitations": [
            "The catalog is an audit export made with the existing mission-data reader pipeline.",
            "This helper is not a retail installer producer or runtime input.",
            "Operation enum meanings require the separately recorded TU3 symbol/disassembly evidence.",
            "Trigger joins do not prove native operation timing or visible DMO state changes.",
        ],
    }
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(payload, indent=2, ensure_ascii=False) + "\n",
                   encoding="utf-8")
    print(json.dumps({"out": str(out), "counts": payload["counts"]}, indent=2))


if __name__ == "__main__":
    main()
