"""The Weather pack: `weather` mods (research/modding/WEATHER.md "The Weather pack"; user, 2026-12-05: "add this as a sce pack where it
stores the resources and shaders so that the exe doesnt grow too much" / "doesnt need to be encrypted like tas just dont wanna share the
files with the exe").

A plain package (no encryption): the falling rain / snow and lightning bolt shaders as SPIR-V under mod/shaders and the thunder / rain
recordings under mod/sounds. The game reads it from `gamedata\\weather\\<mod>` (tools/deck_viewer/weather_pack.hpp; the game's playtest
layout passes the folder as --weather-dir). At every launch the launcher makes the packs it manages there equal to the active profile's
enabled `weather` mods, as it does for cosmetics, Replay Editor FX packs and the TAS tools (backend/cosmetics.py sync_pack_folder): a
folder there without the launcher's marker is the player's own and is left alone. The game uses the first pack there (by folder name).
"""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path, PurePosixPath
from typing import Any, Callable, Iterable

from .cosmetics import CosmeticsSync, sync_pack_folder
from .errors import ValidationError
from .game_folder import gamedata_of

WEATHER_TYPE = "weather"
WEATHER_FOLDER = "weather"  # in gamedata\ (weather_folder), beside skate 3.exe in an older folder
SHADERS = ("weather_fall.vert.spv", "weather_fall.frag.spv", "weather_bolt.vert.spv", "weather_bolt.frag.spv")
SPLASH_SHADERS = ("weather_splash.vert.spv", "weather_splash.frag.spv")  # the spray off the wheels (packs 1.1.0 on; optional)
SPIRV_MAGIC = b"\x03\x02\x23\x07"  # 0x07230203, little-endian
MAX_SHADER = 4 << 20
SOUND_SUFFIX = ".ogg"


@dataclass(frozen=True)
class WeatherCheck:
    shaders: tuple[str, ...]  # the shader files present (archive names)
    sounds: tuple[str, ...]   # the recordings (archive names)
    warnings: tuple[str, ...] = ()


def _inside(name: str) -> bool:
    return ".." not in PurePosixPath(name).parts


def check_weather(raw: dict[str, Any], names: Iterable[str], read: Callable[[str], bytes]) -> WeatherCheck:
    """A `weather` package: the four shaders under mod/shaders (SPIR-V), recordings under mod/sounds. Without shaders nothing falls and no
    bolt is drawn, without recordings it is silent: both are warnings, since the game still runs with what is there; a pack with
    neither is refused."""
    del raw  # (nothing in info.json is specific to the type)
    files = {n.casefold(): n for n in names if _inside(n)}
    shaders, warnings = [], []
    for shader in SHADERS + SPLASH_SHADERS:
        name = files.get(f"mod/shaders/{shader}")
        if name is None:
            continue
        data = read(name)
        if len(data) > MAX_SHADER or len(data) < 20 or len(data) % 4 or not data.startswith(SPIRV_MAGIC):
            raise ValidationError(f"{name}: not a SPIR-V shader")
        shaders.append(name)
    sounds = sorted(n for k, n in files.items() if k.startswith("mod/sounds/") and k.endswith(SOUND_SUFFIX))
    if not shaders and not sounds:
        raise ValidationError(f"A weather pack needs its shaders (mod/shaders/{', '.join(SHADERS)}) or its sounds (mod/sounds/*.ogg).")
    missing = [s for s in SHADERS if f"mod/shaders/{s}" not in files]
    if missing:
        warnings.append(f"Missing shaders ({', '.join(missing)}): no falling rain / snow or lightning bolt in the game.")
    elif any(f"mod/shaders/{s}" not in files for s in SPLASH_SHADERS):
        warnings.append("No spray shaders (weather_splash.*): no splashes off the wheels on wet ground.")
    if not sounds:
        warnings.append("No recordings under mod/sounds: the weather is silent.")
    return WeatherCheck(tuple(shaders), tuple(sounds), tuple(warnings))


def weather_folder(game_dir: Path) -> Path:
    """The folder the game reads the Weather pack from: gamedata\\weather in a Community Edition game folder, else `weather` beside
    skate 3.exe (the game's own default)."""
    data = gamedata_of(game_dir)
    return (data if data is not None else game_dir) / WEATHER_FOLDER


def sync_weather(game_dir: Path, mods_root: Path, enabled: Iterable[tuple[str, str]]) -> CosmeticsSync:
    """Makes the game's weather folder hold exactly the launcher's enabled `weather` mods (as sync_cosmetics does for cosmetics)."""
    return sync_pack_folder(weather_folder(game_dir), mods_root, enabled)
