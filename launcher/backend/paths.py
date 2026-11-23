from __future__ import annotations

import sys
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class AppPaths:
    root: Path
    resources: Path
    data: Path
    profiles: Path
    logs: Path
    mods: Path

    @classmethod
    def discover(cls, root: Path | None = None) -> "AppPaths":
        if root is None:
            root = Path(sys.executable).resolve().parent if getattr(sys, "frozen", False) else Path(__file__).resolve().parent.parent
        root = root.resolve()
        resources = Path(getattr(sys, "_MEIPASS", root)).resolve()
        obj = cls(root, resources, root / "data", root / "data" / "profiles", root / "data" / "logs", root / "mods")
        for folder in (obj.data, obj.profiles, obj.logs, obj.mods):
            folder.mkdir(parents=True, exist_ok=True)
        return obj

