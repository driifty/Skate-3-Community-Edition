"""Plugin mods: `plugin` packs (docs/MODDING.md "Plugin mods", research/modding/PLUGINS.md; user, 2026-12-08: "make it a sce mod file so
it doesnt show up for people if they dont got the sce file", "pack as much code into the sce ... so were not wasting compile time on fun
code").

A plain package (no encryption) whose code is a DLL: mod/plugin.dll (x64) and its signature mod/plugin.dll.sig (backend/plugin_signing.py),
plus whatever files the plugin reads from its own mod/ folder. The game loads every plugin in `gamedata\\plugins\\<mod>` (the game's
tools/deck_viewer/plugin_host.cpp; the playtest layout passes the folder as --plugins-dir) and lists each one on Game Settings > Mods with
its own rows; without the pack the mod is not in the game at all. Code from a .sce runs with the player's rights, so a plugin must be
signed with the Community Edition release key: the launcher refuses to import or copy one that is not (the env
SCE_ALLOW_UNSIGNED_PLUGINS=1 lets a developer try an unsigned build of their own). At every launch the launcher makes the packs it manages
there equal to the active profile's enabled plugin mods (backend/cosmetics.py sync_pack_folder): a folder there without the launcher's
marker is the player's own and is left alone.
"""
from __future__ import annotations

import os
from dataclasses import dataclass
from pathlib import Path, PurePosixPath
from typing import Any, Callable, Iterable

from .cosmetics import CosmeticsSync, sync_pack_folder
from .errors import ValidationError
from .game_folder import gamedata_of
from .plugin_signing import check_plugin_signature

PLUGIN_TYPE = "plugin"
PLUGINS_FOLDER = "plugins"  # in gamedata\ (plugins_folder), beside skate 3.exe in an older folder
DLL = "mod/plugin.dll"
SIGNATURE = "mod/plugin.dll.sig"
MAX_DLL = 16 << 20
ALLOW_UNSIGNED_ENV = "SCE_ALLOW_UNSIGNED_PLUGINS"


@dataclass(frozen=True)
class PluginCheck:
    signed: bool
    warnings: tuple[str, ...] = ()


def unsigned_allowed() -> bool:
    return os.environ.get(ALLOW_UNSIGNED_ENV, "") == "1"


def check_dll(dll: bytes, signature: bytes | None) -> PluginCheck:
    """A plugin's DLL bytes and signature: refused when it is not a 64-bit Windows DLL, or not signed (unless unsigned_allowed())."""
    if len(dll) > MAX_DLL:
        raise ValidationError("mod/plugin.dll is larger than 16 MiB.")
    if len(dll) < 0x200 or not dll.startswith(b"MZ"):
        raise ValidationError("mod/plugin.dll is not a Windows DLL.")
    pe = int.from_bytes(dll[0x3C:0x40], "little")
    if pe + 6 > len(dll) or dll[pe:pe + 4] != b"PE\0\0" or int.from_bytes(dll[pe + 4:pe + 6], "little") != 0x8664:
        raise ValidationError("mod/plugin.dll is not a 64-bit (x64) DLL.")
    why = check_plugin_signature(dll, signature)
    if why is None:
        return PluginCheck(True)
    if unsigned_allowed():
        return PluginCheck(False, (f"The plugin's code is not trusted: {why}. Allowed only because {ALLOW_UNSIGNED_ENV}=1.",))
    raise ValidationError(f"Plugin refused: {why}. A plugin runs code on your PC, so only plugins signed by the Community Edition "
                          "are installed.")


def check_plugin(raw: dict[str, Any], names: Iterable[str], read: Callable[[str], bytes]) -> PluginCheck:
    """A `plugin` package: mod/plugin.dll, an x64 DLL, signed (mod/plugin.dll.sig)."""
    del raw  # (nothing in info.json is specific to the type)
    files = {n.casefold(): n for n in names if ".." not in PurePosixPath(n).parts}
    dll = files.get(DLL)
    if dll is None:
        raise ValidationError(f"A plugin mod needs its code: {DLL}.")
    sig = files.get(SIGNATURE)
    return check_dll(read(dll), read(sig) if sig else None)


def check_installed(folder: Path) -> str | None:
    """None when an installed plugin's folder holds a DLL with a good signature (or unsigned ones are allowed), else why not."""
    try:
        dll = (folder / "mod" / "plugin.dll").read_bytes()
        sig_path = folder / "mod" / "plugin.dll.sig"
        check_dll(dll, sig_path.read_bytes() if sig_path.is_file() else None)
    except (OSError, ValidationError) as exc:
        return str(exc)
    return None


def plugins_folder(game_dir: Path) -> Path:
    """The folder the game reads plugins from: gamedata\\plugins in a Community Edition game folder, else `plugins` beside skate 3.exe."""
    data = gamedata_of(game_dir)
    return (data if data is not None else game_dir) / PLUGINS_FOLDER


def sync_plugins(game_dir: Path, mods_root: Path, enabled: Iterable[tuple[str, str]]) -> tuple[CosmeticsSync, tuple[str, ...]]:
    """Makes the game's plugins folder hold exactly the launcher's enabled plugin mods whose code checks out (as sync_cosmetics does for
    cosmetics). Returns the sync and the mods left out (their code failed the check: changed or unsigned)."""
    good, refused = [], []
    for mod_id, version in enabled:
        (good if check_installed(mods_root / mod_id) is None else refused).append((mod_id, version))
    return sync_pack_folder(plugins_folder(game_dir), mods_root, good), tuple(m for m, _ in refused)
