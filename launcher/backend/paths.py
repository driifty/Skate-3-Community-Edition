from __future__ import annotations

import sys
from dataclasses import dataclass
from pathlib import Path

from .game_folder import take_github_game_name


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
        take_github_game_name(root)  # a release downloaded from GitHub: its skate.3.exe is the folder's skate 3.exe
        # The Community Edition game folder (launcher.exe beside skate 3.exe and gamedata\): the launcher's settings, profiles,
        # logs and installed mods live in gamedata\launcher, so the folder itself holds only the two exes and gamedata.
        gamedata = root / "gamedata"
        # A folder with only launcher.exe and skate 3.exe (gamedata\ deleted or never there): the launcher carries that game's
        # stamp (backend/bundled_game.py), so it is a game folder all the same and gets its gamedata\ back.
        if not gamedata.is_dir() and (root / "skate 3.exe").is_file() and (resources / "bundled_game" / "sce-build.json").is_file():
            gamedata.mkdir()
        home = gamedata / "launcher" if gamedata.is_dir() else root
        obj = cls(root, resources, home / "data", home / "data" / "profiles", home / "data" / "logs", home / "mods")
        for folder in (obj.data, obj.profiles, obj.logs, obj.mods):
            folder.mkdir(parents=True, exist_ok=True)
        return obj

