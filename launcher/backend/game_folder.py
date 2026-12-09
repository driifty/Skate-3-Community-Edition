"""The Community Edition game folder: `launcher.exe` and `skate 3.exe` side by side, with everything else in `gamedata\\` beside
them (config.ini, the build stamp, the cosmetics the launcher syncs, the launcher's own data and installed mods, the ISO, TU,
DLC, profile, input_configs and caches). A folder without `gamedata\\` keeps the older layout: those files beside the exe."""
from __future__ import annotations

import logging
import os
from pathlib import Path

GAMEDATA = "gamedata"
GAME_EXE = "skate 3.exe"
GITHUB_GAME_EXE = "skate.3.exe"  # GitHub turns the space in a release file's name into a dot

log = logging.getLogger(__name__)


def take_github_game_name(root: Path) -> str:
    """A release's `skate 3.exe` downloads from GitHub as `skate.3.exe` (user, 2026-12-09: "should also search for skate.3.exe in
    the root folder as github changes that to that"). Beside launcher.exe it becomes the folder's skate 3.exe, as the download would
    have been had GitHub kept the name: renamed when there is no skate 3.exe, and put over skate 3.exe when it is newer than that one
    and a Community Edition playtest exe (a manual update from the release page, which GitHub's name kept from overwriting the
    old exe). An older skate.3.exe, or one that is not the game, is left alone. Returns what was done ("" = nothing)."""
    dotted, game = Path(root) / GITHUB_GAME_EXE, Path(root) / GAME_EXE
    if not dotted.is_file():
        return ""
    try:
        if game.exists():
            from .verification import read_pack_build  # (verification imports this module)
            if dotted.stat().st_mtime <= game.stat().st_mtime or read_pack_build(dotted) is None:
                log.info("%s is older than %s or not a Community Edition playtest exe: left alone", dotted, game)
                return ""
            os.replace(dotted, game)
            log.info("The downloaded %s replaced %s", GITHUB_GAME_EXE, game)
            return "replaced"
        os.replace(dotted, game)
        log.info("Renamed GitHub's %s to %s", dotted, game)
        return "renamed"
    except OSError as error:  # skate 3.exe running, or skate.3.exe started by hand: the next launcher start tries again
        log.warning("Could not make %s the folder's %s: %s", dotted, GAME_EXE, error)
        return ""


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
