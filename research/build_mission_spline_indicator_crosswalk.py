#!/usr/bin/env python3
"""Crosswalk kind-1 mission visual indicators to arena spline payloads.

The report deliberately models prepare_district.py's current exact mission-ID
lookup separately from the recovered StartLocation-derived arena-group join.
This research output is not a runtime input.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import re
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CATALOG_ROOT = ROOT / "private/mission-audit-regenerated-20261107"
MISSIONS = CATALOG_ROOT / "missions.json"
SPLINES = CATALOG_ROOT / "mission-splines.json"
PACKER = ROOT / "tools/mission_data/prepare_district.py"
DEFAULT_OUTPUT = ROOT / "research/MISSION_SPLINE_INDICATOR_CROSSWALK.csv"
EXPECTED_HASHES = {
    MISSIONS: "6D7D1741B562B1BBEF89211EED12D5CC566AA0E3C6AEE82F5B5F4BF7C534F7A9",
    SPLINES: "5719AD7CA4702F104A72A1C3CC4CDD03184CA5A6F6A039EA71A57B47123A9243",
    PACKER: "C6A8766D1C80C78497F57882D031A87030F78A3B611C9FE401359D240BDBF4A5",
}


def sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest().upper()


def read_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8"))


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--output", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args()
    for path, expected in EXPECTED_HASHES.items():
        actual = sha(path)
        if actual != expected:
            raise ValueError(f"Unexpected input hash for {path.relative_to(ROOT)}: {actual}")

    catalog = read_json(MISSIONS)
    spline_rows = read_json(SPLINES)
    by_group_guid: dict[tuple[str, int], list[dict]] = {}
    for spline in spline_rows:
        key = (str(spline.get("group", "")).casefold(), int(str(spline.get("guid", "0")), 16))
        by_group_guid.setdefault(key, []).append(spline)

    output: list[dict[str, str | int]] = []
    outcomes: Counter[str] = Counter()
    for mission_record in catalog:
        detail_rel = Path(mission_record["detail"])
        detail_path = CATALOG_ROOT / detail_rel
        detail = read_json(detail_path)
        local_data = next((item for item in detail.get("local_data", []) if item.get("class") == "challenge_local_data"), {})
        start_value = local_data.get("fields", {}).get("StartLocation", {}).get("value", {})
        start_locator = start_value.get("locator", "") if isinstance(start_value, dict) else ""
        start_group = re.sub(r"_(?:startlocator|challengelocator)(?:_\d+)?$", "", start_locator, flags=re.IGNORECASE)

        objective_index = 0
        for objective in detail.get("objectives", []):
            if objective.get("class") != "challenge_objective":
                continue
            indicators = objective.get("fields", {}).get("VisualIndicators", {}).get("value", [])
            for vi_index, indicator in enumerate(indicators):
                try:
                    raw = bytes.fromhex(indicator.get("raw_hex", ""))
                except ValueError:
                    continue
                if len(raw) != 80 or int.from_bytes(raw[:4], "big") != 1:
                    continue
                guid = int.from_bytes(raw[16:24], "big")
                exact_matches = by_group_guid.get((mission_record["id"].casefold(), guid), [])
                start_matches = by_group_guid.get((start_group.casefold(), guid), []) if start_group else []
                if guid == 0:
                    association = "ZERO_GUID_EMPTY_REF"
                    packer = "SILENTLY_SKIPPED_ZERO_GUID"
                    matched_group = ""
                    segment_count = 0
                elif len(exact_matches) == 1 and exact_matches[0].get("segments"):
                    association = "EXACT_MISSION_GROUP"
                    packer = "EMITTED_BY_CURRENT_EXACT_LOOKUP"
                    matched_group = exact_matches[0]["group"]
                    segment_count = len(exact_matches[0]["segments"])
                elif len(exact_matches) > 1:
                    raise ValueError(f"Ambiguous exact spline lookup: {mission_record['id']} {guid:016X}")
                elif len(start_matches) == 1 and start_matches[0].get("segments"):
                    association = "UNIQUE_STARTLOCATION_ARENA_GROUP"
                    packer = "CURRENT_PACKER_WARNINGS_AND_OMITS"
                    matched_group = start_matches[0]["group"]
                    segment_count = len(start_matches[0]["segments"])
                elif len(start_matches) > 1:
                    association = "AMBIGUOUS_STARTLOCATION_ARENA_GROUP"
                    packer = "CURRENT_PACKER_WARNINGS_AND_OMITS"
                    matched_group = ""
                    segment_count = 0
                else:
                    association = "NONZERO_GUID_UNRESOLVED"
                    packer = "CURRENT_PACKER_WARNINGS_AND_OMITS"
                    matched_group = ""
                    segment_count = 0

                outcomes[association] += 1
                output.append({
                    "mission_id": mission_record.get("id", ""),
                    "mission_title": mission_record.get("title", ""),
                    "definition_template": mission_record.get("template", ""),
                    "mission_world_stream": mission_record.get("world_stream", ""),
                    "mission_detail_path": (Path("private/mission-audit-regenerated-20261107") / detail_rel).as_posix(),
                    "mission_detail_sha256": sha(detail_path),
                    "objective_index_in_s3mis": objective_index,
                    "objective_name": objective.get("name", ""),
                    "visual_indicator_index": vi_index,
                    "spline_guid": f"{guid:016X}",
                    "start_location_locator": start_locator,
                    "start_location_arena_group_candidate": start_group,
                    "exact_mission_group_match_count": len(exact_matches),
                    "start_group_match_count": len(start_matches),
                    "association_status": association,
                    "resolved_spline_group": matched_group,
                    "resolved_spline_segment_count": segment_count,
                    "current_prepare_district_outcome": packer,
                })
            objective_index += 1

    expected = Counter({
        "EXACT_MISSION_GROUP": 155,
        "UNIQUE_STARTLOCATION_ARENA_GROUP": 25,
        "ZERO_GUID_EMPTY_REF": 2,
    })
    if len(output) != 182 or outcomes != expected:
        raise ValueError(f"Unexpected indicator census: rows={len(output)} outcomes={dict(outcomes)}")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(output[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(output)
    print(f"Wrote {len(output)} kind-1 indicator rows to {args.output}")
    print("Association counts: " + ", ".join(f"{key}={outcomes[key]}" for key in expected))
    print("Current packer: 155 emitted by exact lookup, 25 warns/omits, 2 zero-GUID refs silently skipped")
    for path, expected_hash in EXPECTED_HASHES.items():
        print(f"{path.relative_to(ROOT)} SHA-256 {expected_hash}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
