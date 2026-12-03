"""The TAS tools mod (`tas` mods, backend/tas.py; docs/TAS.md "The lock"): a package with a key installs, one without a valid key is
refused, and a launch puts the enabled TAS mods' keys in the game's tas folder (and takes them out again), as cosmetics packs are. The
keys here are made up for the test (random): the real one never enters the repository."""
from __future__ import annotations

import hashlib
import json
import os
import zipfile
from pathlib import Path

import pytest

from backend.cosmetics import MANAGED_MARKER
from backend.errors import ValidationError
from backend.mod_validator import inspect_package
from backend.tas import TAS_TYPE, check_tas, key_id, parse_key, summary_of, sync_tas, tas_folder
from backend.services import Services

from conftest import PNG


def key_text(key: bytes) -> bytes:
    return b"S3TASKEY 1\n" + key.hex().encode() + b"\n"


def make_tas_sce(path: Path, key: bytes | None, mod_id: str = "tas-tools", extra: dict[str, bytes] | None = None) -> Path:
    info = {"id": mod_id, "name": "TAS Tools", "version": "1.0.0", "type": TAS_TYPE, "author": "test", "description": "the TAS tools"}
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("info.json", json.dumps(info))
        archive.writestr("thumb.png", PNG)
        if key is not None:
            archive.writestr("mod/tas.s3taskey", key_text(key))
        for name, data in (extra or {}).items():
            archive.writestr(name, data)
    return path


def test_a_key_file_reads_and_its_id_is_the_games() -> None:
    key = os.urandom(32)
    assert parse_key(key_text(key)) == key
    assert parse_key(b"\xef\xbb\xbf" + key_text(key).replace(b"\n", b"\r\n")) == key  # a text editor's BOM and line ends
    assert key_id(key) == hashlib.sha256(b"s3tas key id\x00" + key).hexdigest()[:16]
    for bad in (b"S3TASKEY 1\n1234\n", b"S3TASKEY 2\n" + key.hex().encode(), b"hello", b"S3TASKEY 1\n" + b"zz" * 32):
        with pytest.raises(ValidationError):
            parse_key(bad)


def test_a_tas_package_installs(services: Services, tmp_path: Path) -> None:
    key = os.urandom(32)
    package = make_tas_sce(tmp_path / "tas.sce", key)
    inspection = inspect_package(package)
    assert inspection.metadata.type == TAS_TYPE and inspection.warnings == []
    metadata = services.mods.install(package)
    assert metadata.id == "tas-tools" and metadata.type == TAS_TYPE
    assert summary_of(services.paths.mods / "tas-tools") == [key_id(key)]


@pytest.mark.parametrize("key, extra, message", [
    (None, {"mod/readme.txt": b"no key here"}, "needs its key"),
    (None, {"mod/tas.s3taskey": b"not a key"}, "64 hex digits"),
    (None, {"mod/tas.s3taskey": b"S3TASKEY 1\n" + b"ab" * 31 + b"\n"}, "64 hex digits"),
])
def test_a_package_without_a_valid_key_is_refused(tmp_path: Path, key, extra, message: str) -> None:
    with pytest.raises(ValidationError, match=message):
        inspect_package(make_tas_sce(tmp_path / "bad.sce", key, extra=extra))


def test_check_tas_lists_every_key() -> None:
    a, b = os.urandom(32), os.urandom(32)
    files = {"mod/a.s3taskey": key_text(a), "mod/b.s3taskey": key_text(b), "mod/readme.txt": b"x"}
    result = check_tas({}, list(files), files.__getitem__)
    assert result.keys == ("mod/a.s3taskey", "mod/b.s3taskey") and result.key_ids == (key_id(a), key_id(b))


def test_a_launch_puts_the_enabled_keys_in_the_games_tas_folder(tmp_path: Path) -> None:
    game = tmp_path / "game"
    (game / "gamedata").mkdir(parents=True)
    (game / "skate 3.exe").write_bytes(b"MZ")
    mods = tmp_path / "mods"
    key = os.urandom(32)
    (mods / "tas-tools" / "mod").mkdir(parents=True)
    (mods / "tas-tools" / "info.json").write_text(json.dumps({"id": "tas-tools", "type": TAS_TYPE, "version": "1.0.0"}), encoding="utf-8")
    (mods / "tas-tools" / "mod" / "tas.s3taskey").write_bytes(key_text(key))
    folder = tas_folder(game)
    # the player's own key folder there is never touched
    (folder / "my-own" / "mod").mkdir(parents=True)
    (folder / "my-own" / "mod" / "mine.s3taskey").write_bytes(key_text(os.urandom(32)))
    synced = sync_tas(game, mods, [("tas-tools", "1.0.0")])
    assert synced.staged == ("tas-tools",) or list(synced.staged) == ["tas-tools"]
    assert (folder / "tas-tools" / "mod" / "tas.s3taskey").read_bytes() == key_text(key)
    assert (folder / "tas-tools" / MANAGED_MARKER).is_file()
    # disabled: the launcher's copy goes, the player's stays
    sync_tas(game, mods, [])
    assert not (folder / "tas-tools").exists()
    assert (folder / "my-own" / "mod" / "mine.s3taskey").is_file()
