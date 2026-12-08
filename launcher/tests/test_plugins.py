"""Plugin mods (`plugin` packs, backend/plugins.py, backend/plugin_signing.py; docs/MODDING.md "Plugin mods"): a package whose x64 DLL is
signed with the trusted key installs; an unsigned one, one signed by another key, one whose DLL changed after signing, or one that is
not an x64 DLL is refused; a launch copies only signed enabled plugins into the game's plugins folder."""
from __future__ import annotations

import json
import zipfile
from pathlib import Path

import pytest

from backend import ed25519, plugin_signing
from backend.cosmetics import MANAGED_MARKER
from backend.errors import ValidationError
from backend.mod_validator import inspect_package
from backend.plugin_signing import check_plugin_signature, format_plugin_signature
from backend.plugins import ALLOW_UNSIGNED_ENV, PLUGIN_TYPE, plugins_folder, sync_plugins
from backend.services import Services

from conftest import PNG

SEED = bytes(range(32))           # a throwaway key for the tests (never the release key)
OTHER_SEED = bytes(range(1, 33))


def fake_dll(machine: int = 0x8664, body: bytes = b"code") -> bytes:
    """An x64 PE header (MZ, e_lfanew 0x80, PE\\0\\0, machine) and some bytes: what the checks read."""
    image = bytearray(0x200)
    image[0:2] = b"MZ"
    image[0x3C:0x40] = (0x80).to_bytes(4, "little")
    image[0x80:0x84] = b"PE\0\0"
    image[0x84:0x86] = machine.to_bytes(2, "little")
    return bytes(image) + body


@pytest.fixture(autouse=True)
def trusted_test_key(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(plugin_signing, "TRUSTED_KEY", ed25519.public_key(SEED).hex())
    monkeypatch.delenv(ALLOW_UNSIGNED_ENV, raising=False)


def make_plugin_sce(path: Path, dll: bytes | None = None, signature: str | None = "sign", seed: bytes = SEED) -> Path:
    dll = fake_dll() if dll is None else dll
    info = {"id": "first-person-bhop", "name": "First Person Bhop", "version": "1.0.0", "type": PLUGIN_TYPE, "author": "test",
            "description": "a plugin"}
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("info.json", json.dumps(info))
        archive.writestr("thumb.png", PNG)
        archive.writestr("mod/plugin.dll", dll)
        archive.writestr("mod/styles/csgo.cfg", "sv_airaccelerate 12\n")
        if signature == "sign":
            archive.writestr("mod/plugin.dll.sig", format_plugin_signature(dll, seed))
        elif signature is not None:
            archive.writestr("mod/plugin.dll.sig", signature)
    return path


def test_a_signed_plugin_installs(services: Services, tmp_path: Path) -> None:
    package = make_plugin_sce(tmp_path / "Bhop.sce")
    inspection = inspect_package(package)
    assert inspection.metadata.type == PLUGIN_TYPE and inspection.warnings == []
    metadata = services.mods.install(package)
    assert metadata.id == "first-person-bhop"
    assert (services.paths.mods / "first-person-bhop" / "mod" / "plugin.dll").read_bytes() == fake_dll()


@pytest.mark.parametrize("dll, signature, seed, message", [
    (None, None, SEED, "not signed"),
    (None, "sign", OTHER_SEED, "not the Community Edition release key"),
    (None, "sce-plugin-signature 1\nplugin.dll " + "0" * 64 + "\nsig " + "A" * 88 + "\n", SEED, "changed after signing"),
    (None, "hello", SEED, "not a plugin signature"),
    (b"not a dll", "sign", SEED, "not a Windows DLL"),
    (fake_dll(machine=0x014C), "sign", SEED, "not a 64-bit"),
])
def test_a_plugin_that_is_not_signed_code_is_refused(tmp_path: Path, dll, signature, seed, message: str) -> None:
    with pytest.raises(ValidationError, match=message):
        inspect_package(make_plugin_sce(tmp_path / "bad.sce", dll=dll, signature=signature, seed=seed))


def test_a_plugin_without_its_dll_is_refused(tmp_path: Path) -> None:
    path = tmp_path / "nodll.sce"
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("info.json", json.dumps({"id": "nodll", "name": "P", "version": "1.0.0", "type": PLUGIN_TYPE}))
        archive.writestr("thumb.png", PNG)
        archive.writestr("mod/readme.txt", "no code")
    with pytest.raises(ValidationError, match="needs its code"):
        inspect_package(path)


def test_a_developer_may_allow_unsigned_plugins(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setenv(ALLOW_UNSIGNED_ENV, "1")
    inspection = inspect_package(make_plugin_sce(tmp_path / "dev.sce", signature=None))
    assert any("not trusted" in w for w in inspection.warnings)


def test_the_signature_covers_the_exact_bytes() -> None:
    dll = fake_dll()
    text = format_plugin_signature(dll, SEED)
    assert check_plugin_signature(dll, text) is None
    assert check_plugin_signature(dll + b"x", text) is not None
    assert check_plugin_signature(dll, text, name="other.dll") is not None
    assert check_plugin_signature(dll, text, public_hex=ed25519.public_key(OTHER_SEED).hex()) is not None


def test_a_launch_copies_only_signed_enabled_plugins(tmp_path: Path) -> None:
    game = tmp_path / "game"
    (game / "gamedata").mkdir(parents=True)
    (game / "skate 3.exe").write_bytes(b"MZ")
    mods = tmp_path / "mods"
    for mod_id, signed in (("good", True), ("bad", False)):
        folder = mods / mod_id / "mod"
        folder.mkdir(parents=True)
        (mods / mod_id / "info.json").write_text(json.dumps({"id": mod_id, "type": PLUGIN_TYPE, "version": "1.0.0"}), encoding="utf-8")
        (folder / "plugin.dll").write_bytes(fake_dll())
        if signed:
            (folder / "plugin.dll.sig").write_text(format_plugin_signature(fake_dll(), SEED), encoding="utf-8")
    assert plugins_folder(game) == game / "gamedata" / "plugins"
    synced, refused = sync_plugins(game, mods, [("good", "1.0.0"), ("bad", "1.0.0")])
    assert synced.staged == ("good",) and refused == ("bad",)
    copied = game / "gamedata" / "plugins" / "good"
    assert (copied / "mod" / "plugin.dll").is_file() and (copied / MANAGED_MARKER).is_file()
    assert not (game / "gamedata" / "plugins" / "bad").exists()
    # disabled again: the launcher's copy goes
    synced, refused = sync_plugins(game, mods, [])
    assert synced.staged == () and not copied.exists()
