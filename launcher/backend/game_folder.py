"""The Community Edition game folder: `launcher.exe` and `skate 3.exe` side by side, with everything else in `gamedata\\` beside
them (config.ini, the build stamp, the cosmetics the launcher syncs, the launcher's own data and installed mods, the ISO, TU,
DLC, profile, input_configs and caches). A folder without `gamedata\\` keeps the older layout: those files beside the exe."""
from __future__ import annotations

from pathlib import Path

GAMEDATA = "gamedata"


def gamedata_of(game_dir: Path) -> Path | None:
    """`<game_dir>/gamedata` when the folder has one (the Community Edition layout), else None."""
    folder = game_dir / GAMEDATA
    return folder if folder.is_dir() else None


def game_file(game_dir: Path, name: str) -> Path:
    """Where the game folder keeps `name`: in gamedata\\ when there is one, unless only the older copy beside the exe exists."""
    data = gamedata_of(game_dir)
    if data is None:
        return game_dir / name
    if not (data / name).exists() and (game_dir / name).exists():
        return game_dir / name  # a folder from before gamedata\ held it (the game moves config.ini over at its next start)
    return data / name
