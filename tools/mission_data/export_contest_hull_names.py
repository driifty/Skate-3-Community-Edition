#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Resolve contest RequiredChallengeHull string offsets to retail mission groups.

Audit-only: consumes the typed export and raw vault heaps from
tools/mission_data/export.py plus its retail archive index. It does not produce
or stage a runtime input and is not part of the ISO installer.
"""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import sqlite3


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def read_heap_string(heap: bytes, offset: int) -> str:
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
    parser.add_argument("--catalog", type=Path, default=Path("private/mission-data"),
                        help="Output directory from tools/mission_data/export.py")
    parser.add_argument("--out", type=Path,
                        default=Path("private/mission-data/contest-hull-name-join.json"))
    args = parser.parse_args()

    out = args.out.resolve()
    if "private" not in out.parts:
        raise ValueError("Audit output must remain below a private directory")

    db_big = args.game_data / "big/db.big"
    missions_big = args.game_data / "content/missions.big"
    sqlite_path = args.catalog / "mission-data.sqlite"
    index_path = args.catalog / "archive-index.json"
    for path in (db_big, missions_big, sqlite_path, index_path):
        if not path.is_file():
            raise FileNotFoundError(path)

    archive_index = json.loads(index_path.read_text(encoding="utf-8"))
    mission_archives = [a for a in archive_index
                        if a.get("archive") == "content/missions.big"]
    if len(mission_archives) != 1:
        raise ValueError("Expected one missions.big row in archive-index.json")
    if mission_archives[0].get("size") != missions_big.stat().st_size:
        raise ValueError("archive index size does not match the supplied missions.big")
    mission_index_sha256 = mission_archives[0].get("index_sha256")
    archive_paths = {
        entry["path"]
        for archive in archive_index
        if archive.get("archive") == "content/missions.big"
        for entry in archive.get("entries", [])
    }

    records = []
    heaps: dict[Path, tuple[bytes, str]] = {}
    with sqlite3.connect(sqlite_path) as db:
        rows = db.execute(
            "SELECT id, vault, name, json FROM collections "
            "WHERE class = 'challenge_contest_round' ORDER BY vault, name"
        )
        for collection_id, vault, round_name, raw_json in rows:
            fields = json.loads(raw_json).get("fields", {})
            field = fields.get("RequiredChallengeHulls")
            if not field:
                continue
            heap_path = (args.catalog / "raw/db" / vault).with_suffix(".bin")
            if heap_path not in heaps:
                raw_heap = heap_path.read_bytes()
                heaps[heap_path] = (raw_heap, sha256(heap_path))
            heap, heap_hash = heaps[heap_path]
            values = field.get("value", [])
            if not isinstance(values, list):
                raise ValueError(f"{collection_id}: expected an array")
            for index, value in enumerate(values):
                words = value.get("u32_words", [])
                if len(words) != 1:
                    raise ValueError(
                        f"{collection_id}[{index}]: expected one 32-bit heap offset"
                    )
                offset = words[0]
                hull_name = read_heap_string(heap, offset)
                presentation_path = (
                    f"data/content/missions/{hull_name}/cPres_Global.xsf"
                )
                present = presentation_path in archive_paths
                records.append({
                    "collection_id": collection_id,
                    "vault": vault,
                    "round_record": round_name,
                    "array_index": index,
                    "raw_hex": value.get("raw_hex"),
                    "heap_offset": offset,
                    "hull_name": hull_name,
                    "cPres_Global_path": presentation_path if present else None,
                    "present": present,
                    "source_vault_heap_sha256": heap_hash,
                })

    unique_names = sorted({record["hull_name"] for record in records})
    payload = {
        "status": "RECOVERED heap-string join; audit-only, not a runtime input",
        "sources": {
            "db_big_sha256": sha256(db_big),
            "missions_big_sha256": sha256(missions_big),
            "missions_big_index_sha256": mission_index_sha256,
            "mission_data_sqlite_sha256": sha256(sqlite_path),
            "archive_index_sha256": sha256(index_path),
        },
        "counts": {
            "references": len(records),
            "unique_hull_names": len(unique_names),
            "references_with_cpres": sum(r["present"] for r in records),
            "references_without_cpres": sum(not r["present"] for r in records),
            "unique_names_without_cpres": sum(
                not any(r["hull_name"] == name and r["present"] for r in records)
                for name in unique_names
            ),
        },
        "records": records,
    }
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(payload, indent=2, ensure_ascii=False) + "\n",
                   encoding="utf-8")
    missing = [name for name in unique_names
               if not any(r["hull_name"] == name and r["present"] for r in records)]
    print(json.dumps({"out": str(out), "counts": payload["counts"],
                      "missing_names": missing}, indent=2))


if __name__ == "__main__":
    main()
