from __future__ import annotations

from datetime import datetime, timezone
from typing import Any

from .paths import AppPaths
from .storage import atomic_write_json, data_lock, read_json


class ActivityService:
    def __init__(self, paths: AppPaths, limit: int = 200):
        self.path = paths.data / "activity.json"
        self.limit = limit

    def add(self, kind: str, message: str, details: dict[str, Any] | None = None) -> None:
        with data_lock(self.path):
            data = read_json(self.path, {"schema_version": 1, "items": []})
            data["items"].insert(0, {"timestamp": datetime.now(timezone.utc).isoformat(), "kind": kind, "message": message, "details": details or {}})
            data["items"] = data["items"][: self.limit]
            atomic_write_json(self.path, data)

    def list(self, limit: int = 20) -> list[dict[str, Any]]:
        return read_json(self.path, {"items": []}).get("items", [])[:limit]

