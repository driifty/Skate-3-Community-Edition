"""Replay FX packs: `replay_fx` mods, presets (a look: lens, colour, film, a LUT, an overlay picture) and cameras for the Community
Edition Replay Editor (replay/studio in the game; user, 2026-11-30: "custom camera support like the mod for skater xl has where you can
add custom effects loaded from fx packs as a mod").

The game reads unpacked packs (info.json + mod/) from `gamedata\\replay_fx` (replay/studio/fx.hpp load_fx_packs). At every launch the
launcher makes the packs it manages there equal to the active profile's enabled replay_fx mods, as it does for cosmetics packs
(backend/cosmetics.py sync_pack_folder): a folder there without the launcher's marker is the player's own and is left alone. Format:
docs/MODDING.md "Replay FX packs".
"""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path, PurePosixPath
from typing import Any, Iterable

from .cosmetics import CosmeticsSync, sync_pack_folder
from .errors import ValidationError
from .game_folder import gamedata_of

REPLAY_FX_TYPE = "replay_fx"
REPLAY_FX_FOLDER = "replay_fx"  # in gamedata\ (replay_fx_folder), beside skate 3.exe in an older folder

# The look values a preset may set (replay/studio fx.hpp kLookFields: id -> (min, max)).
LOOK_FIELDS: dict[str, tuple[float, float]] = {
    "exposure": (-3.0, 3.0), "contrast": (0.5, 2.0), "saturation": (0.0, 2.0), "temperature": (-1.0, 1.0), "tint": (-1.0, 1.0),
    "vignette": (0.0, 1.0), "grain": (0.0, 1.0), "chromatic": (0.0, 1.0), "fisheye": (0.0, 1.0), "letterbox": (0.0, 3.0),
    "sharpen": (0.0, 1.0), "scanlines": (0.0, 1.0), "bloom": (0.0, 3.0), "lut_strength": (0.0, 1.0), "overlay_opacity": (0.0, 1.0),
}
CAMERA_MODES = ("free", "orbit", "follow", "tripod", "game", "head")
LUT_SUFFIXES = (".cube", ".png", ".jpg", ".jpeg")
PICTURE_SUFFIXES = (".png", ".jpg", ".jpeg")
MAX_PRESETS = 256


@dataclass(frozen=True)
class ReplayFxCheck:
    presets: tuple[str, ...]
    cameras: tuple[str, ...]
    warnings: tuple[str, ...] = ()


def _pack_file(name: Any, names: set[str], where: str, what: str, suffixes: tuple[str, ...]) -> None:
    if not isinstance(name, str) or not name.strip():
        raise ValidationError(f"{where}: \"{what}\" must be a file name")
    path = PurePosixPath(name.replace("\\", "/"))
    if path.is_absolute() or ".." in path.parts:
        raise ValidationError(f"{where}: \"{what}\" must be a file inside the pack, not {name!r}")
    if path.suffix.casefold() not in suffixes:
        raise ValidationError(f"{where}: \"{what}\" must be one of {', '.join(suffixes)} ({name!r})")
    lowered = {n.casefold() for n in names}
    if f"mod/{path.as_posix()}".casefold() not in lowered and path.as_posix().casefold() not in lowered:
        raise ValidationError(f"{where}: \"{what}\" names {name!r}, which is not in the pack (put it under mod/)")


def check_replay_fx(raw: dict[str, Any], names: Iterable[str]) -> ReplayFxCheck:
    """The pack's presets and cameras as the game reads them (replay/studio fx.cpp load_fx_pack). Raises ValidationError for what
    the game would refuse."""
    files = set(names)
    presets, cameras, warnings = raw.get("presets", []), raw.get("cameras", []), []
    if not isinstance(presets, list) or not isinstance(cameras, list):
        raise ValidationError("info.json: \"presets\" and \"cameras\" must be lists")
    if not presets and not cameras:
        raise ValidationError("info.json: a replay_fx pack needs at least one preset or camera")
    if len(presets) + len(cameras) > MAX_PRESETS:
        raise ValidationError(f"info.json: at most {MAX_PRESETS} presets and cameras")
    preset_ids: list[str] = []
    for i, p in enumerate(presets):
        where = f"preset {i + 1}"
        if not isinstance(p, dict):
            raise ValidationError(f"{where} must be a JSON object")
        pid = str(p.get("id") or p.get("name") or "").strip()
        if not pid:
            raise ValidationError(f"{where}: needs an \"id\" or a \"name\"")
        where = f"preset {pid!r}"
        if pid.casefold() in (x.casefold() for x in preset_ids):
            raise ValidationError(f"{where}: two presets have this id")
        preset_ids.append(pid)
        look = p.get("look", {})
        if not isinstance(look, dict):
            raise ValidationError(f"{where}: \"look\" must be an object")
        for key, value in look.items():
            if key not in LOOK_FIELDS:
                raise ValidationError(f"{where}: unknown look value {key!r} (known: {', '.join(LOOK_FIELDS)})")
            if not isinstance(value, (int, float)) or isinstance(value, bool):
                raise ValidationError(f"{where}: {key!r} must be a number")
            lo, hi = LOOK_FIELDS[key]
            if not lo <= value <= hi:
                warnings.append(f"{where}: {key} {value} is outside {lo}..{hi} (the game clamps it)")
        if "lut" in p:
            _pack_file(p["lut"], files, where, "lut", LUT_SUFFIXES)
        if "overlay" in p:
            _pack_file(p["overlay"], files, where, "overlay", PICTURE_SUFFIXES)
        if not look and "lut" not in p and "overlay" not in p:
            warnings.append(f"{where}: changes nothing (no look values, LUT or overlay)")
    camera_ids: list[str] = []
    for i, c in enumerate(cameras):
        where = f"camera {i + 1}"
        if not isinstance(c, dict):
            raise ValidationError(f"{where} must be a JSON object")
        cid = str(c.get("id") or c.get("name") or "").strip()
        if not cid:
            raise ValidationError(f"{where}: needs an \"id\" or a \"name\"")
        where = f"camera {cid!r}"
        camera_ids.append(cid)
        mode = c.get("mode", "orbit")
        if mode not in CAMERA_MODES:
            raise ValidationError(f"{where}: mode must be one of {', '.join(CAMERA_MODES)}, not {mode!r}")
        for key in ("offset", "aim"):
            if key in c and (not isinstance(c[key], list) or len(c[key]) != 3 or
                             any(not isinstance(v, (int, float)) or isinstance(v, bool) for v in c[key])):
                raise ValidationError(f"{where}: \"{key}\" must be three numbers [x, y, z]")
        fx = c.get("fx", "")
        if fx and "/" not in str(fx) and str(fx).casefold() not in (x.casefold() for x in preset_ids):
            raise ValidationError(f"{where}: \"fx\" names {fx!r}, which is not a preset of this pack")
    return ReplayFxCheck(tuple(preset_ids), tuple(camera_ids), tuple(warnings))


def replay_fx_folder(game_dir: Path) -> Path:
    """The folder the game reads FX packs from: gamedata\\replay_fx in a Community Edition game folder (the game's playtest layout
    passes it as --replay-fx-dir), else `replay_fx` beside skate 3.exe (the game's own default)."""
    data = gamedata_of(game_dir)
    return (data if data is not None else game_dir) / REPLAY_FX_FOLDER


def sync_replay_fx(game_dir: Path, mods_root: Path, enabled: Iterable[tuple[str, str]]) -> CosmeticsSync:
    """Makes the game's FX pack folder hold exactly the launcher's enabled replay_fx mods (as sync_cosmetics does for cosmetics)."""
    return sync_pack_folder(replay_fx_folder(game_dir), mods_root, enabled)


def summary_of(metadata_extra: dict[str, Any]) -> tuple[list[str], list[str]]:
    """The names of a pack's presets and cameras, for the launcher's mod details."""
    def names(entries: Any) -> list[str]:
        if not isinstance(entries, list):
            return []
        return [str(e.get("name") or e.get("id") or "?") for e in entries if isinstance(e, dict)]
    return names(metadata_extra.get("presets")), names(metadata_extra.get("cameras"))
