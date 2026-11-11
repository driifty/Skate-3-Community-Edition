#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Export a mission-level audit roster of objective Lua API names absent from the host evaluator.

Consumes the current cached retail-derived mission detail JSON only. This is an
audit aid, not a runtime producer or installer step. Source scanning is lexical:
the ledger records named Module.Method calls and does not prove reachability.
"""
import argparse
import csv
import json
import re
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CALL = re.compile(r"\b([A-Za-z_]\w*)\.([A-Za-z_]\w*)\s*\(")
MODULE = re.compile(r'module\("([A-Za-z_]\w*)",\s*\{\{(.*?)\}\}\);', re.S)
MODULE_METHOD = re.compile(r'"([A-Za-z_]\w*)"\s*,')
GENERIC = re.compile(r'generic\("([A-Za-z_]\w*)"\s*,\s*"([A-Za-z_]\w*)"')
LONG_BRACKET = re.compile(r'\[(=*)\[')


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def registered_apis(path):
    source = path.read_text(encoding="utf-8")
    result = {f"{module}.{method}" for module, body in MODULE.findall(source)
              for method in MODULE_METHOD.findall(body)}
    result.update(f"{module}.{method}" for module, method in GENERIC.findall(source))
    result.add("ObjectiveGameInfo.SetFractionValue")
    return result


def mask_lua_comments_and_strings(source):
    """Replace Lua comments/string literals with spaces before API-token scanning."""
    chars = list(source)
    n = len(chars)

    def mask(start, end):
        for pos in range(start, min(end, n)):
            if chars[pos] not in "\r\n":
                chars[pos] = " "

    def long_end(start):
        opening = LONG_BRACKET.match(source, start)
        if not opening:
            return None
        closing = "]" + opening.group(1) + "]"
        end = source.find(closing, opening.end())
        return n if end < 0 else end + len(closing)

    i = 0
    while i < n:
        if source.startswith("--", i):
            block_end = long_end(i + 2)
            if block_end is not None:
                mask(i, block_end)
                i = block_end
            else:
                end = source.find("\n", i)
                end = n if end < 0 else end
                mask(i, end)
                i = end
        elif source[i] in "'\"":
            quote = source[i]
            end = i + 1
            while end < n:
                if source[end] == "\\":
                    end += 2
                elif source[end] == quote:
                    end += 1
                    break
                else:
                    end += 1
            mask(i, end)
            i = end
        elif source[i] == "[" and (end := long_end(i)) is not None:
            mask(i, end)
            i = end
        else:
            i += 1
    return "".join(chars)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--catalog", type=Path, default=ROOT / "private/mission-data")
    parser.add_argument("--runtime", type=Path, default=ROOT / "missions/src/objective_runtime.cpp")
    parser.add_argument("--out", type=Path, default=ROOT / "private/mission-data/audit-objective-api-gaps-20261107.csv")
    args = parser.parse_args()
    out = args.out.resolve()
    if not out.is_relative_to(ROOT / "private"):
        raise SystemExit("Audit output must stay under private/")
    if out.exists():
        raise SystemExit(f"Refusing to overwrite existing audit ledger: {out}")

    registered = registered_apis(args.runtime)
    missions = read(args.catalog / "missions.json")
    rows = []
    for mission in missions:
        detail_path = args.catalog / mission["detail"]
        if not detail_path.is_file():
            continue
        detail = read(detail_path)
        missing = defaultdict(lambda: {"calls": 0, "records": set(), "logic": set()})
        for record in detail.get("objectives", []):
            if record.get("class") not in ("challenge_objective", "challenge_failure_objective"):
                continue
            for field in record.get("fields", {}).values():
                logic = field.get("logic", [])
                value = field.get("value", {})
                source = value.get("source") if isinstance(value, dict) else None
                if not isinstance(source, str) or not logic:
                    continue
                code = mask_lua_comments_and_strings(source)
                for module, method in CALL.findall(code):
                    api = f"{module}.{method}"
                    if api in registered:
                        continue
                    item = missing[api]
                    item["calls"] += 1
                    item["records"].add(f"{record.get('class')}:{record.get('name')}")
                    item["logic"].update(logic)
        if not missing:
            continue
        rows.append({
            "template": mission.get("template", ""),
            "mission_id": mission.get("id", ""),
            "title": mission.get("title", ""),
            "world_stream": mission.get("world_stream", ""),
            "missing_api_names": "; ".join(sorted(missing)),
            "missing_api_call_occurrences": sum(v["calls"] for v in missing.values()),
            "objective_records": "; ".join(sorted({x for v in missing.values() for x in v["records"]})),
            "logic_fragments": "; ".join(sorted({x for v in missing.values() for x in v["logic"]})),
            "evidence": "RECOVERED lexical source/API-registration inventory; not reachability or runtime semantics",
        })

    args.out.parent.mkdir(parents=True, exist_ok=True)
    with args.out.open("w", newline="", encoding="utf-8-sig") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]) if rows else [])
        if rows:
            writer.writeheader()
            writer.writerows(rows)
    print(json.dumps({
        "catalog_definitions": len(missions),
        "registered_api_names": len(registered),
        "definitions_with_missing_names": len(rows),
        "missing_call_occurrences": sum(int(row["missing_api_call_occurrences"]) for row in rows),
        "output": str(args.out),
        "classification": "audit-only lexical scan; static authored exposure, not runtime reachability",
    }, indent=2))


if __name__ == "__main__":
    main()
