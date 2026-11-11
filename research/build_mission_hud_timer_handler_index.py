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
OUTPUT = ROOT / "research" / "MISSION_HUD_TIMER_HANDLER_INDEX.csv"
sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_mission_result_handler_index as parser

UI_MARKERS = ("HUD2.", "HUD.", "ChallengeTimer.", "VisualIndicators.", "Objectives.", "Indicator", "Ribbon", "Spline", "Leaderboard", "TrickDisplay")
COMPONENT_RE = re.compile(r"HUD2\.eHUDComponent\.([A-Za-z0-9_]+)")


def main() -> None:
    with SCOPE.open("r", encoding="utf-8-sig", newline="") as stream:
        roster = list(csv.DictReader(stream))
    graphs = json.loads((EXPORT / "stategraphs.json").read_text(encoding="utf-8"))
    by_prefix: dict[str, list[dict]] = defaultdict(list)
    for graph in graphs:
        name = str(graph.get("name", ""))
        for prefix in ("challenges/", "challenge_stategraph/"):
            if name.startswith(prefix):
                by_prefix[name[len(prefix):].split("/", 1)[0]].append(graph)
    cache: dict[str, tuple[list[str], bool]] = {}
    rows: list[dict[str, str]] = []
    for mission in roster:
        templates = [x.strip() for x in re.split(r"[;,|]", mission.get("stategraphs", "")) if x.strip()] or [""]
        for template in templates:
            matched = parser.graph_records_for_template(template, by_prefix, graphs)
            handler_names: list[str] = []
            ui_calls: list[str] = []
            timer_calls: list[str] = []
            indicator_calls: list[str] = []
            components: set[str] = set()
            chunk_count = 0
            missing = 0
            for graph in matched:
                if graph.get("class") != "challenge_messagehandlers":
                    continue
                name = str(graph.get("name", ""))
                for field in graph.get("fields", {}).values():
                    if not isinstance(field, dict):
                        continue
                    for logic_ref in field.get("logic", []):
                        if not isinstance(logic_ref, str):
                            continue
                        filename = Path(logic_ref).name
                        if filename not in cache:
                            luac = EXPORT / logic_ref
                            text = luac.with_suffix(".txt")
                            if not luac.exists() or not text.exists():
                                cache[filename] = ([], False)
                            else:
                                if hashlib.sha256(luac.read_bytes()).hexdigest() != luac.stem:
                                    raise SystemExit(f"Lua hash mismatch: {luac}")
                                cache[filename] = (parser.call_trace(text), True)
                        calls, valid = cache[filename]
                        if not valid:
                            missing += 1
                            continue
                        chunk_count += 1
                        local_ui = [call for call in calls if any(marker in call for marker in UI_MARKERS)]
                        if local_ui:
                            handler_names.append(name)
                        for call in local_ui:
                            for component in COMPONENT_RE.findall(call):
                                components.add(component)
                            if "HUD2." in call or "HUD." in call:
                                if call not in ui_calls:
                                    ui_calls.append(call)
                            if "ChallengeTimer." in call and call not in timer_calls:
                                timer_calls.append(call)
                            if any(x in call for x in ("VisualIndicators.", "Objectives.", "Indicator", "Ribbon", "Spline")):
                                if call not in indicator_calls:
                                    indicator_calls.append(call)
            rows.append({
                "mission_id": mission.get("mission_id", ""),
                "title": mission.get("title", ""),
                "scope_class": mission.get("scope_class", ""),
                "playability": mission.get("playability", "UNKNOWN"),
                "family": mission.get("family", ""),
                "challenge_type": mission.get("challenge_type", ""),
                "scope_stategraph_template": template,
                "matched_graph_record_count": str(len(matched)),
                "ui_call_handler_count": str(len(set(handler_names))),
                "ui_handler_names": "; ".join(sorted(set(handler_names))),
                "hud_components_referenced": "; ".join(sorted(components)),
                "hud_api_calls": " || ".join(ui_calls),
                "timer_api_calls": " || ".join(timer_calls),
                "objective_indicator_api_calls": " || ".join(indicator_calls),
                "hash_checked_lua_disassemblies": str(chunk_count),
                "missing_logic_disassemblies": str(missing),
                "join_status": "STATIC_TEMPLATE_AND_CHILD_STATE_JOIN" if matched else "NO_EXACT_GRAPH_PREFIX_MATCH",
                "runtime_status": "NOT_RUN",
            })
    with OUTPUT.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    print(f"Wrote {len(rows)} roster/template rows from {len(graphs)} stategraph records")
    print(f"Unique hash-checked logic chunks used: {sum(ok for _, ok in cache.values())}; missing: {sum(not ok for _, ok in cache.values())}")
    print(f"Rows with HUD calls: {sum(bool(r['hud_api_calls']) for r in rows)}")
    print(f"Rows with timer calls: {sum(bool(r['timer_api_calls']) for r in rows)}")
    print(f"Rows with objective/indicator calls: {sum(bool(r['objective_indicator_api_calls']) for r in rows)}")
    print(f"Distinct referenced HUD components: {len({c for r in rows for c in r['hud_components_referenced'].split('; ') if c})}")


if __name__ == "__main__":
    main()