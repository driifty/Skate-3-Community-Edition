"""Community Edition builds: verified by their build stamp, no recomp runtime staged, the game beside the launcher adopted."""
from __future__ import annotations

import hashlib
import json
import struct
import zipfile
from pathlib import Path

import pytest

from backend.errors import ValidationError
from backend.services import Services
from backend.verification import (BUILD_STAMP_NAME, BUNDLED_GAME_NAME, KIND_COMMUNITY, PACK_TRAILER_MAGIC, read_build_stamp,
                                  read_pack_build, verify_executable, write_build_stamp)
from conftest import PNG


def make_game(folder: Path, payload: bytes = b"community-build") -> Path:
    folder.mkdir(parents=True, exist_ok=True)
    game = folder / BUNDLED_GAME_NAME
    game.write_bytes(payload)
    return game


def make_packed_game(folder: Path, build_id: str, payload: bytes = b"playtest-exe") -> Path:
    """A playtest skate 3.exe as tools/make_playtest.py write_exe makes it: the exe, its packed files, the S3PACK 2 index and
    the trailer (S3PLYPK1, index offset, index size, 0)."""
    folder.mkdir(parents=True, exist_ok=True)
    game = folder / BUNDLED_GAME_NAME
    files = b"packed-file-bytes"
    lines = [f"{len(payload)} {len(files)} {len(files)} 0123456789abcdef gamedata/cache/files/a.txt"]
    pack_id = hashlib.blake2b(("\n".join(lines) + build_id).encode("utf-8"), digest_size=8).hexdigest()
    index = (f"S3PACK 2 {build_id} {pack_id}\n" + "\n".join(lines) + "\n").encode("utf-8")
    index_offset = len(payload) + len(files)
    game.write_bytes(payload + files + index + PACK_TRAILER_MAGIC + struct.pack("<QQQ", index_offset, len(index), 0))
    return game


def test_stamped_build_verifies(tmp_path: Path) -> None:
    game = make_game(tmp_path / "game")
    assert not verify_executable(game).valid  # no stamp: not a supported build
    write_build_stamp(game, "123456")
    result = verify_executable(game)
    assert result.valid and result.kind == KIND_COMMUNITY and result.build_id == "123456"


def test_stamp_must_match_the_exe(tmp_path: Path) -> None:
    game = make_game(tmp_path / "game")
    write_build_stamp(game, "1")
    game.write_bytes(b"rebuilt")  # the exe changed after the stamp was written
    result = verify_executable(game)
    assert not result.valid and "build stamp" in result.error


def test_stamp_names_its_exe(tmp_path: Path) -> None:
    game = make_game(tmp_path / "game")
    write_build_stamp(game)
    stamp = json.loads((game.parent / BUILD_STAMP_NAME).read_text(encoding="utf-8"))
    stamp["executable"] = "other.exe"
    (game.parent / BUILD_STAMP_NAME).write_text(json.dumps(stamp), encoding="utf-8")
    assert read_build_stamp(game) is None and not verify_executable(game).valid


def test_new_exes_in_an_older_folder(tmp_path: Path) -> None:
    """User, 2026-12-01: the new skate 3.exe / launcher.exe dropped into an older game folder said "Unsupported executable
    build." A playtest exe names its own build: it verifies against a stamp of another exe, or none, and the stamp follows it."""
    folder = tmp_path / "old folder"
    (folder / "gamedata").mkdir(parents=True)
    old = make_packed_game(folder, "598832", b"old exe")
    write_build_stamp(old, "598832")
    new = make_packed_game(folder, "644296", b"new exe")  # dropped in over the old one: the stamp still names the old exe
    result = verify_executable(new)
    assert result.valid and result.kind == KIND_COMMUNITY and result.build_id == "644296" and result.restamp
    (folder / "gamedata" / BUILD_STAMP_NAME).unlink()  # no stamp at all (the user's folder)
    assert verify_executable(new).valid
    services = Services.create(folder / "launcher")  # the launcher beside it adopts it and writes the stamp
    assert services.settings.get("game.executable") == str(new)
    stamp = read_build_stamp(new)
    assert stamp is not None and stamp["build_id"] == "644296"
    again = services.launcher.verify()
    assert again.valid and not again.restamp and again.build_id == "644296"


def test_a_damaged_pack_does_not_verify(tmp_path: Path) -> None:
    game = make_packed_game(tmp_path / "game", "644296")
    assert read_pack_build(game) == "644296"
    data = bytearray(game.read_bytes())
    data[data.index(b"644296")] ^= 1  # the index's build id changed: its pack id no longer matches
    game.write_bytes(bytes(data))
    assert read_pack_build(game) is None and not verify_executable(game).valid
    plain = make_game(tmp_path / "plain", b"MZ just an exe")
    assert read_pack_build(plain) is None and verify_executable(plain).error == "Unsupported executable build."


def test_community_build_stages_nothing(services: Services, tmp_path: Path) -> None:
    game = make_game(tmp_path / "game")
    result = services.runtime.prepare(game, "default", KIND_COMMUNITY)
    assert result.cosmetic_mods == () and result.plugin_mods == ()
    assert not (game.parent / "XInput1_4.dll").exists() and not (game.parent / "Mods").exists()


def test_patch_mods_are_refused(services: Services, tmp_path: Path) -> None:
    # .cea memory patches were for the old recomp exe; their runtime was removed 2026-12-09
    package = tmp_path / "patch.sce"
    with zipfile.ZipFile(package, "w") as archive:
        archive.writestr("info.json", json.dumps({"id": "patch_mod", "name": "Patch Mod", "version": "1.0.0", "type": "patch",
                                                  "dependencies": [], "conflicts": []}))
        archive.writestr("thumb.png", PNG)
        archive.writestr("mod/patches/gameplay.cea", "[ENABLE]\n[DISABLE]\n")
    with pytest.raises(ValidationError, match="no longer supported"):
        services.mods.install(package)


def test_launcher_adopts_the_game_beside_it(tmp_path: Path) -> None:
    folder = tmp_path / "Skate 3 Community Edition"
    game = make_game(folder)
    write_build_stamp(game, "42")
    services = Services.create(folder / "launcher")
    assert services.settings.get("game.executable") == str(game)
    assert services.settings.get("setup_complete") is True
    assert services.launcher.verify().valid


def test_a_chosen_game_is_kept(tmp_path: Path) -> None:
    folder = tmp_path / "folder"
    write_build_stamp(make_game(folder), "1")
    chosen = make_game(tmp_path / "elsewhere", b"other")
    root = folder / "launcher"
    Services.create(root).settings.set("game.executable", str(chosen))
    assert Services.create(root).settings.get("game.executable") == str(chosen)
