"""The TAS tools mod (`tas` mods; docs/TAS.md "The lock"; user, 2026-12-02: "make some part of the code rely on a crucial like rsa key
or summit that is only distrubted in the mod").

The Community Edition game carries the TAS core only encrypted (AES-256-GCM, tas/sealed/tas_core.sealed in the game's repository). A `tas`
mod carries the key that opens it: `mod/<name>.s3taskey`, the text "S3TASKEY 1", a newline, 64 hex digits, a newline. The game reads keys
from `gamedata\\tas\\<mod>\\mod\\*.s3taskey` (tas/core_loader.hpp). At every launch the launcher makes the packs it manages there equal to
the active profile's enabled `tas` mods, as it does for cosmetics and Replay Editor FX packs (backend/cosmetics.py sync_pack_folder): a
folder there without the launcher's marker is the player's own and is left alone. The launcher never shows a key, only its id (the first
16 hex digits of SHA-256("s3tas key id\\0" + key), as the game's seal.hpp key_id).
"""
from __future__ import annotations

import hashlib
import re
from dataclasses import dataclass
from pathlib import Path, PurePosixPath
from typing import Any, Callable, Iterable

from .cosmetics import CosmeticsSync, sync_pack_folder
from .errors import ValidationError
from .game_folder import gamedata_of

TAS_TYPE = "tas"
TAS_FOLDER = "tas"  # in gamedata\ (tas_folder), beside skate 3.exe in an older folder
KEY_SUFFIX = ".s3taskey"
MAX_KEY_FILE = 4096
_KEY_RE = re.compile(r"^S3TASKEY 1[ \t]*\r?\n[ \t]*([0-9a-fA-F]{64})[ \t]*(\r?\n)?[ \t\r\n]*$")


@dataclass(frozen=True)
class TasCheck:
    keys: tuple[str, ...]      # the key files (archive names)
    key_ids: tuple[str, ...]   # their ids (16 hex digits each)
    warnings: tuple[str, ...] = ()


def parse_key(text: bytes) -> bytes:
    """The 32-byte key of a key file's text (the game's seal.hpp parse_key_file); ValidationError when it is not one."""
    if len(text) > MAX_KEY_FILE:
        raise ValidationError("A TAS key file is a few lines of text, not this large.")
    try:
        decoded = text.decode("utf-8-sig")
    except UnicodeDecodeError as exc:
        raise ValidationError("A TAS key file must be text.") from exc
    match = _KEY_RE.match(decoded)
    if not match:
        raise ValidationError("A TAS key file holds \"S3TASKEY 1\" and the key as 64 hex digits.")
    return bytes.fromhex(match.group(1))


def key_id(key: bytes) -> str:
    """The key's id as the game shows it (seal.hpp key_id_text): it says which key it is, nothing of the key."""
    return hashlib.sha256(b"s3tas key id\x00" + key).hexdigest()[:16]


def check_tas(raw: dict[str, Any], names: Iterable[str], read: Callable[[str], bytes]) -> TasCheck:
    """A `tas` package: at least one key file under mod/, each a valid key."""
    del raw  # (nothing in info.json is specific to the type)
    keys = sorted(n for n in names if n.casefold().startswith("mod/") and n.casefold().endswith(KEY_SUFFIX))
    if not keys:
        raise ValidationError(f"A TAS mod needs its key: a {KEY_SUFFIX} file under mod/.")
    for name in keys:
        if ".." in PurePosixPath(name).parts:
            raise ValidationError(f"{name}: a key file must be inside the mod.")
    ids = tuple(key_id(parse_key(read(name))) for name in keys)
    return TasCheck(tuple(keys), ids)


def tas_folder(game_dir: Path) -> Path:
    """The folder the game reads TAS keys from: gamedata\\tas in a Community Edition game folder, else `tas` beside skate 3.exe."""
    data = gamedata_of(game_dir)
    return (data if data is not None else game_dir) / TAS_FOLDER


def sync_tas(game_dir: Path, mods_root: Path, enabled: Iterable[tuple[str, str]]) -> CosmeticsSync:
    """Makes the game's TAS folder hold exactly the launcher's enabled `tas` mods (as sync_cosmetics does for cosmetics)."""
    return sync_pack_folder(tas_folder(game_dir), mods_root, enabled)


def summary_of(folder: Path) -> list[str]:
    """The ids of an installed TAS mod's keys (for its details), or nothing if they cannot be read."""
    out: list[str] = []
    for path in sorted((folder / "mod").glob(f"*{KEY_SUFFIX}")) if (folder / "mod").is_dir() else []:
        try:
            out.append(key_id(parse_key(path.read_bytes())))
        except (OSError, ValidationError):
            continue
    return out
