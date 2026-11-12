#!/usr/bin/env python3
"""Index direct pause menu/backpack toggles in the retail-derived mission export.

Inputs are ignored local audit data under private/mission-data. This is a
research-only scan; it is not part of the runtime installer/build pipeline.
"""
from __future__ import annotations

import argparse
import csv
import json
from collections import Counter
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "private" / "mission-data"
STATEGRAPH_LOGIC_FIELD = "Hash_C3CD4B4183274819"
PAUSE_METHODS = {"DisablePauseMenuAndBackpack", "EnablePauseMenuAndBackpack"}


def direct_pause_calls(proto: dict[str, Any] | None) -> set[str]:
    if not proto:
        return set()
    constants = proto.get("constants") or []
    instructions = proto.get("instructions") or []
    found: set[str] = set()
    for index, ins in enumerate(instructions):
        if ins.get("op") != "GETGLOBAL":
            continue
        global_index = int(ins.get("Bx", -1))
        if global_index < 0 or global_index >= len(constants) or constants[global_index] != "Pause":
            continue
        if index + 2 >= len(instructions):
            continue
        table_get, call = instructions[index + 1], instructions[index + 2]
        register = int(ins.get("A", -1))
        if (
            table_get.get("op") != "GETTABLE"
            or int(table_get.get("A", -2)) != register
            or int(table_get.get("B", -2)) != register
            or int(table_get.get("C", -1)) < 256
            or call.get("op") != "CALL"
            or int(call.get("A", -2)) != register
        ):
            continue
        method_index = int(table_get["C"]) - 256
        if 0 <= method_index < len(constants) and constants[method_index] in PAUSE_METHODS:
            found.add(constants[method_index])
    for child in proto.get("prototypes") or []:
        found.update(direct_pause_calls(child))
    return found


def load_json(path: Path) -> Any:
    with path.open("r", encoding="utf-8-sig") as stream:
        return json.load(stream)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--data-dir", type=Path, default=DATA)
    parser.add_argument("--output", type=Path, default=ROOT / "research" / "MISSION_PAUSE_POLICY_INDEX.csv")
    args = parser.parse_args()

    stategraphs = load_json(args.data_dir / "stategraphs.json")
    missions = load_json(args.data_dir / "missions.json")
    bytecode_dir = args.data_dir / "logic" / "bytecode"

    mission_bank_refs: Counter[str] = Counter()
    for mission in missions:
        banks = {
            record.get("name")
            for record in mission.get("stategraphs", [])
            if isinstance(record, dict) and record.get("name")
        }
        mission_bank_refs.update(banks)

    cache: dict[str, set[str]] = {}
    rows: list[dict[str, str | int]] = []
    for record in stategraphs:
        fields = record.get("fields") or {}
        logic = (fields.get(STATEGRAPH_LOGIC_FIELD) or {}).get("logic")
        if isinstance(logic, list):
            logic = logic[0] if logic else None
        if not isinstance(logic, str):
            continue
        logic_hash = Path(logic).stem
        if logic_hash not in cache:
            bytecode_path = bytecode_dir / f"{logic_hash}.json"
            if not bytecode_path.is_file():
                cache[logic_hash] = set()
            else:
                bytecode = load_json(bytecode_path)
                cache[logic_hash] = direct_pause_calls(bytecode.get("prototype"))
        calls = cache[logic_hash]
        if not calls:
            continue
        source_id = str(record.get("id", ""))
        bank_part = source_id.split("challenge_stategraph/", 1)[-1]
        bank = bank_part.split("::", 1)[0] if bank_part != source_id else ""
        rows.append({
            "stategraph_bank": bank,
            "state_name": str(record.get("name", "")),
            "stategraph_record": source_id,
            "logic_sha256": logic_hash,
            "retail_pause_methods": "|".join(sorted(calls)),
            "mission_definition_bank_refs": mission_bank_refs.get(bank, 0),
            "evidence_status": "RECOVERED_STATIC_EXPORT",
            "runtime_validation": "NOT_RUN",
        })

    rows.sort(key=lambda row: (str(row["stategraph_bank"]), str(row["state_name"]), str(row["logic_sha256"])))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)

    by_bank: dict[str, Counter[str]] = {}
    for row in rows:
        bucket = by_bank.setdefault(str(row["stategraph_bank"]), Counter())
        for method in str(row["retail_pause_methods"]).split("|"):
            bucket[method] += 1
    print(f"stategraph records: {len(rows)}")
    print(f"unique direct-call bytecode hashes: {len({row['logic_sha256'] for row in rows})}")
    print(f"output: {args.output}")
    for bank, counts in sorted(by_bank.items()):
        print(
            f"{bank}: stategraph_records={sum(counts.values())} "
            f"disable={counts['DisablePauseMenuAndBackpack']} "
            f"enable={counts['EnablePauseMenuAndBackpack']} "
            f"mission_bank_refs={mission_bank_refs.get(bank, 0)}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
