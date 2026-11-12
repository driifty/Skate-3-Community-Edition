from __future__ import annotations

import csv
import hashlib
import json
import re
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EXPORT = ROOT / "private" / "mission-audit-regenerated-20261107"
SCOPE = ROOT / "private" / "missions" / "research" / "SINGLE_PLAYER_SWEEP_SCOPE.csv"
OUTPUT = ROOT / "research" / "MISSION_RESULT_HANDLER_INDEX.csv"

RESULT_STATE_PARTS = (
    "results", "end_options", "complete", "failure", "fail",
    "objectivefailed", "allobjectivecomplete", "challengefailed",
)
RESULT_APIS = (
    "Results_SetActiveResultsMenu", "Results_SetResultsMenuType",
    "Results_SetColTitle", "SetEndChallengeOption", "OpenContinueRetryDialog",
    "Results_SetNumPlayers", "Results_SetPlayerData",
    "Challenge.CompleteChallenge", "Challenge.FailChallenge",
)


def graph_records_for_template(template: str, by_prefix: dict[str, list[dict]], stategraphs: list[dict]) -> list[dict]:
    selected = list(by_prefix.get(template, [])) if template else []
    records_by_owner_class_key: dict[tuple[str, str, str], dict] = {}
    for graph in stategraphs:
        record_id = str(graph.get("id", ""))
        if "::" not in record_id:
            continue
        owner, suffix = record_id.split("::", 1)
        key = suffix.rsplit("/", 1)[-1]
        records_by_owner_class_key[(owner, str(graph.get("class", "")), key)] = graph

    for root in stategraphs:
        if root.get("class") != "challenge_stategraph" or root.get("name") != template:
            continue
        owner = str(root.get("id", "")).split("::", 1)[0]
        for field in root.get("fields", {}).values():
            if not isinstance(field, dict) or not isinstance(field.get("value"), list):
                continue
            for state_ref in field["value"]:
                if not isinstance(state_ref, dict) or not state_ref.get("key") or not state_ref.get("class"):
                    continue
                state = records_by_owner_class_key.get((owner, str(state_ref["class"]), str(state_ref["key"])))
                if state is None:
                    continue
                for state_field in state.get("fields", {}).values():
                    if not isinstance(state_field, dict) or not isinstance(state_field.get("value"), list):
                        continue
                    for handler_ref in state_field["value"]:
                        if not isinstance(handler_ref, dict) or not handler_ref.get("key") or not handler_ref.get("class"):
                            continue
                        handler = records_by_owner_class_key.get((owner, str(handler_ref["class"]), str(handler_ref["key"])))
                        if handler is not None:
                            selected.append(handler)

    unique: list[dict] = []
    seen: set[str] = set()
    for graph in selected:
        record_id = str(graph.get("id", ""))
        identity = record_id or f"{graph.get('class', '')}:{graph.get('name', '')}"
        if identity not in seen:
            seen.add(identity)
            unique.append(graph)
    return unique

def call_trace(path: Path) -> list[str]:
    output: list[str] = []
    constants: dict[int, str] = {}
    registers: dict[int, str] = {}
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        const_match = re.match(r"\s*K\[(\d+)\]\s*=\s*(.*)$", line)
        if const_match:
            constants[int(const_match.group(1))] = const_match.group(2).strip()
            continue
        if "PROTOTYPE" in line:
            constants = {}
            registers = {}
            continue
        insn = re.match(r"\s*\d+\s+(\w+)\s+A=(-?\d+)\s+B=(-?\d+)\s+C=(-?\d+)\s+Bx=(-?\d+)", line)
        if not insn:
            continue
        op, a, b, c, bx = insn.group(1), *map(int, insn.groups()[1:])

        def operand(index: int) -> str:
            if index >= 256:
                return constants.get(index - 256, "?").strip("'")
            return registers.get(index, f"r{index}")

        if op == "GETGLOBAL":
            registers[a] = constants.get(bx, "?").strip("'")
        elif op == "GETTABLE":
            registers[a] = registers.get(b, f"r{b}") + "." + operand(c)
        elif op == "LOADK":
            registers[a] = constants.get(bx, "?")
        elif op == "LOADBOOL":
            registers[a] = "true" if b else "false"
        elif op == "LOADNIL":
            registers[a] = "nil"
        elif op == "MOVE":
            registers[a] = registers.get(b, f"r{b}")
        elif op == "SELF":
            registers[a] = registers.get(b, f"r{b}") + ":" + operand(c)
        elif op == "CALL":
            fn = registers.get(a, f"r{a}")
            args = [registers.get(a + i, "?") for i in range(1, b)] if b > 0 else []
            output.append(f"{fn}({','.join(args)})")
            registers[a] = f"ret({fn})"
    return output


def main() -> None:
    with SCOPE.open("r", encoding="utf-8-sig", newline="") as stream:
        scope = list(csv.DictReader(stream))
    stategraphs = json.loads((EXPORT / "stategraphs.json").read_text(encoding="utf-8"))
    by_prefix: dict[str, list[dict]] = defaultdict(list)
    for graph in stategraphs:
        name = str(graph.get("name", ""))
        for prefix in ("challenges/", "challenge_stategraph/"):
            if name.startswith(prefix):
                template = name[len(prefix):].split("/", 1)[0]
                by_prefix[template].append(graph)

    trace_cache: dict[str, tuple[list[str], bool]] = {}
    rows: list[dict[str, str]] = []
    for mission in scope:
        templates = [x.strip() for x in re.split(r"[;,|]", mission.get("stategraphs", "")) if x.strip()]
        if not templates:
            templates = [""]
        for template in templates:
            graphs = graph_records_for_template(template, by_prefix, stategraphs)
            handler_names: list[str] = []
            api_calls: list[str] = []
            checked_chunks = 0
            missing_disassembly = 0
            for graph in graphs:
                if graph.get("class") != "challenge_messagehandlers":
                    continue
                name = str(graph.get("name", ""))
                if not any(part in name.lower() for part in RESULT_STATE_PARTS):
                    continue
                handler_names.append(name)
                for field in graph.get("fields", {}).values():
                    if not isinstance(field, dict):
                        continue
                    for logic_ref in field.get("logic", []):
                        if not isinstance(logic_ref, str):
                            continue
                        luac_name = Path(logic_ref).name
                        if luac_name not in trace_cache:
                            luac_path = EXPORT / logic_ref
                            txt_path = luac_path.with_suffix(".txt")
                            if not luac_path.exists() or not txt_path.exists():
                                trace_cache[luac_name] = ([], False)
                            else:
                                digest = hashlib.sha256(luac_path.read_bytes()).hexdigest()
                                if digest != luac_path.stem:
                                    raise SystemExit(f"Lua hash mismatch: {luac_path}")
                                trace_cache[luac_name] = (call_trace(txt_path), True)
                        calls, available = trace_cache[luac_name]
                        if available:
                            checked_chunks += 1
                            for call in calls:
                                if any(api in call for api in RESULT_APIS) and call not in api_calls:
                                    api_calls.append(call)
                        else:
                            missing_disassembly += 1
            rows.append({
                "mission_id": mission.get("mission_id", ""),
                "title": mission.get("title", ""),
                "scope_class": mission.get("scope_class", ""),
                "playability": mission.get("playability", "UNKNOWN"),
                "family": mission.get("family", ""),
                "challenge_type": mission.get("challenge_type", ""),
                "scope_stategraph_template": template,
                "matched_graph_record_count": str(len(graphs)),
                "result_related_handler_count": str(len(handler_names)),
                "result_related_handler_names": "; ".join(sorted(set(handler_names))),
                "observed_result_api_calls": " || ".join(api_calls),
                "hash_checked_lua_disassemblies": str(checked_chunks),
                "missing_logic_disassemblies": str(missing_disassembly),
                "join_status": "STATIC_TEMPLATE_AND_CHILD_STATE_JOIN" if graphs else "NO_EXACT_GRAPH_PREFIX_MATCH",
                "runtime_status": "NOT_RUN",
            })

    fields = list(rows[0])
    with OUTPUT.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=fields, lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    print(f"Wrote {len(rows)} roster/template rows from {len(stategraphs)} stategraph records")
    print(f"Unique template-prefix joins: {sum(bool(by_prefix.get(t)) for t in {r['scope_stategraph_template'] for r in rows})}")
    print(f"Hash-checked Lua disassembly files used: {sum(available for _, available in trace_cache.values())}; missing: {sum(not available for _, available in trace_cache.values())}")
    print(f"Rows with no exact graph-prefix match: {sum(r['join_status'] == 'NO_EXACT_GRAPH_PREFIX_MATCH' for r in rows)}")
    print(f"Rows with result selector/API calls: {sum(bool(r['observed_result_api_calls']) for r in rows)}")


if __name__ == "__main__":
    main()