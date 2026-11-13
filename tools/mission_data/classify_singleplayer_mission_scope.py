#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Create a cautious single-player audit roster from the private retail index.

This is a research aid only. Family/type classification does not prove that a
record is career-playable; every candidate remains PLAYABILITY_UNKNOWN until
its retail availability and selector path are resolved.
"""
import argparse
import csv
import hashlib
import json
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
DEFAULT_SOURCE = ROOT / "private/missions/research/availability.json"
DEFAULT_OUT = ROOT / "private/missions/research/SINGLE_PLAYER_SWEEP_SCOPE.csv"
DEFAULT_MANIFEST = ROOT / "private/missions/research/SINGLE_PLAYER_SWEEP_SCOPE.json"

# Categories corroborated by research/CHALLENGE_TYPES_AND_PROGRESSION.md.
# They identify candidate mission families, not an evaluated career schedule.
SINGLE_PLAYER_TYPES = {0, 2, 4, 7, 8, 9, 15, 19, 23, 31, 32, 37, 38, 39, 42, 52}
MULTIPLAYER_TYPES = {33, 51, 53}
SUPPORT_TYPES = {30, 44, 45, 54}
ROOT_RECORD_FAMILIES = {
    "main", "default", "contests", "freeskate_activities", "flow",
    "gotos", "unlocks", "teleports",
}


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def classify(row: dict) -> tuple[str, str]:
    family = str(row.get("family") or "")
    identifier = str(row.get("id") or "")
    value = row.get("type_value")
    if family in ROOT_RECORD_FAMILIES or (family and identifier == family):
        return "ROOT_TEMPLATE_OR_SUPPORT", "template/root-shaped catalog record; do not count as an individual playable mission"
    if value in MULTIPLAYER_TYPES:
        return "MULTIPLAYER_OUT_OF_IMPLEMENTATION_SCOPE", "challenge type is classified as multiplayer in CHALLENGE_TYPES_AND_PROGRESSION.md"
    if value == 22:
        return "RELATED_FREE_SKATE_LOCATION", "free-skate location record; mission/challenge status is not established by this catalog row"
    if value in SUPPORT_TYPES:
        return "SUPPORT_RECORD", "teleport/goto/unlock/support type; not an individual challenge candidate"
    if value in SINGLE_PLAYER_TYPES:
        return "SINGLE_PLAYER_FAMILY_CANDIDATE", "recognized single-player challenge family/type; career availability and playability remain UNKNOWN"
    if value is None:
        return "UNKNOWN_NO_CHALLENGE_TYPE", "no decoded ChallengeType value"
    return "UNKNOWN_TYPE_REVIEW", f"ChallengeType {value} is not classified by this roster"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--availability", type=Path, default=DEFAULT_SOURCE)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    args = parser.parse_args()
    source = args.availability.resolve()
    output = args.out.resolve()
    manifest_path = args.manifest.resolve()
    for path in (source, output, manifest_path):
        if not path.is_relative_to(ROOT / "private"):
            parser.error(f"all inputs and outputs must stay below private/: {path}")
    if output.exists() or manifest_path.exists():
        parser.error("refusing to overwrite an existing scope roster or manifest")

    records = json.loads(source.read_text(encoding="utf-8"))
    output.parent.mkdir(parents=True, exist_ok=True)
    columns = [
        "scope_class", "playability", "scope_reason", "mission_id", "title",
        "family", "challenge_type", "district", "progression_groups",
        "stategraphs", "activation_or_deactivation_candidates",
        "availability_note",
    ]
    counts: dict[str, int] = {}
    with output.open("x", newline="", encoding="utf-8-sig") as stream:
        writer = csv.DictWriter(stream, fieldnames=columns)
        writer.writeheader()
        for row in records:
            category, reason = classify(row)
            counts[category] = counts.get(category, 0) + 1
            calls = []
            for call in row.get("activations", []):
                calls.append(
                    f"{call.get('call', '')} @ {call.get('handler', '')} pc={call.get('pc', '')}"
                )
            graphs = [
                item.get("name", "") if isinstance(item, dict) else str(item)
                for item in row.get("stategraphs", [])
            ]
            writer.writerow({
                "scope_class": category,
                "playability": "UNKNOWN",
                "scope_reason": reason,
                "mission_id": row.get("id", ""),
                "title": row.get("title", ""),
                "family": row.get("family", ""),
                "challenge_type": "" if row.get("type_value") is None else row.get("type_value"),
                "district": row.get("district", ""),
                "progression_groups": "; ".join(row.get("groups", [])),
                "stategraphs": "; ".join(graphs),
                "activation_or_deactivation_candidates": " | ".join(calls),
                "availability_note": row.get("availability", ""),
            })

    manifest = {
        "status": "INFERRED family/type scope only; playability remains UNKNOWN for every record",
        "source": str(source.relative_to(ROOT)),
        "source_sha256": sha256(source),
        "classifier": "tools/mission_data/classify_singleplayer_mission_scope.py",
        "evidence_map": "research/CHALLENGE_TYPES_AND_PROGRESSION.md",
        "record_count": len(records),
        "counts": counts,
        "runtime_input": False,
        "outputs": [str(output.relative_to(ROOT)), str(manifest_path.relative_to(ROOT))],
    }
    manifest_path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps({"records": len(records), "counts": counts, "out": str(output)}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
