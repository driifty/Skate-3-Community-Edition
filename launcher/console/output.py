from __future__ import annotations

import json
from dataclasses import asdict, is_dataclass
from typing import Any


def serialise(value: Any) -> Any:
    if is_dataclass(value):
        return {k: serialise(v) for k, v in asdict(value).items()}
    if isinstance(value, dict):
        return {str(k): serialise(v) for k, v in value.items()}
    if isinstance(value, (list, tuple, set)):
        return [serialise(v) for v in value]
    return value


def emit(value: Any, json_mode: bool = False) -> None:
    value = serialise(value)
    if json_mode:
        print(json.dumps({"ok": True, "result": value}, indent=2, ensure_ascii=False))
    elif isinstance(value, str):
        print(value)
    elif isinstance(value, list):
        for item in value:
            print(item if isinstance(item, str) else json.dumps(item, ensure_ascii=False))
    else:
        print(json.dumps(value, indent=2, ensure_ascii=False))


def emit_error(message: str, json_mode: bool = False) -> None:
    print(json.dumps({"ok": False, "error": message}, ensure_ascii=False) if json_mode else f"Error: {message}")

