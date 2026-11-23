from __future__ import annotations

import json
import os
import sys
import zipfile
from pathlib import Path

import pytest

from backend.errors import LauncherError, ValidationError
import backend.launcher as launcher_module
from backend.launcher import child_process_environment
from backend.mod_validator import inspect_package
from backend.patch_format import parse_patch_text
from conftest import PNG


VALID_PATCH = """
[ENABLE]
assert(skate3.exe+0x100, 11 22 33 44)
assert(skate3.exe+250, AA BB)

skate3.exe+100:
    db FF FF
    db FF FF
skate3.exe+0x250:
    db 90 90

[DISABLE]
skate3.exe+0x100:
    db 11 22 33 44
skate3.exe+250:
    db AA BB
"""


def make_patch_sce(path: Path, patch: str = VALID_PATCH) -> Path:
    metadata = {
        "id": "patch_mod",
        "name": "Patch Mod",
        "version": "1.0.0",
        "type": "patch",
        "dependencies": [],
        "conflicts": [],
    }
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("info.json", json.dumps(metadata))
        archive.writestr("thumb.png", PNG)
        archive.writestr("mod/patches/gameplay.cea", patch)
    return path


def test_patch_parser_supports_multiple_assertions_and_writes() -> None:
    parsed = parse_patch_text(VALID_PATCH, "gameplay.cea")
    assert len(parsed.enable.assertions) == 2
    assert len(parsed.enable.writes) == 2
    assert parsed.enable.writes[0].data == b"\xff\xff\xff\xff"


@pytest.mark.parametrize(
    "patch",
    [
        "[ENABLE]\nskate3.exe+100:\ndb 90\n[DISABLE]\nskate3.exe+100:\ndb 74",
        "[ENABLE]\nalloc(code, 100)\n[DISABLE]",
        "[ENABLE]\nassert(skate3.exe+100, 74)\nskate3.exe+100:\ndb 90\n[DISABLE]\nskate3.exe+100:\ndb 75",
        "[ENABLE]\nassert(skate3.exe+100, 74)\nskate3.exe+100:\ndb 90\n[DISABLE]\nassert(skate3.exe+100, 90)\nskate3.exe+100:\ndb 74",
    ],
)
def test_patch_parser_rejects_unsafe_or_non_reversible_scripts(patch: str) -> None:
    with pytest.raises(ValidationError):
        parse_patch_text(patch, "bad.cea")


def test_patch_package_is_validated_during_import(tmp_path: Path) -> None:
    package = make_patch_sce(tmp_path / "patch.sce")
    inspection = inspect_package(package)
    assert inspection.metadata.type == "patch"
    assert not inspection.warnings
    with pytest.raises(ValidationError):
        inspect_package(make_patch_sce(tmp_path / "bad.sce", "[ENABLE]\nalloc(code, 100)"))


def test_runtime_stages_only_enabled_patch_files(services, tmp_path: Path) -> None:
    runtime_assets = services.paths.resources / "assets" / "runtime"
    runtime_assets.mkdir(parents=True)
    (runtime_assets / "XInput1_4.dll").write_bytes(b"proxy")
    (runtime_assets / "SCEPatchRuntime.dll").write_bytes(b"runtime")
    services.mods.install(make_patch_sce(tmp_path / "patch.sce"))
    services.mods.set_enabled("patch_mod", "default", True)
    game = tmp_path / "game" / "skate3.exe"
    game.parent.mkdir()
    game.write_bytes(b"not-the-real-game")

    result = services.runtime.prepare(game, "default")

    assert result.patch_mods == ("patch_mod",)
    assert result.patch_files == 1
    assert (game.parent / "XInput1_4.dll").read_bytes() == b"proxy"
    assert (game.parent / "Mods" / "SCE" / "runtime" / "SCEPatchRuntime.dll").read_bytes() == b"runtime"
    assert (game.parent / "Mods" / "SCE" / "patches" / "patch_mod" / "patches" / "gameplay.cea").is_file()


def test_runtime_refuses_to_replace_an_unmanaged_proxy(services, tmp_path: Path) -> None:
    runtime_assets = services.paths.resources / "assets" / "runtime"
    runtime_assets.mkdir(parents=True)
    (runtime_assets / "XInput1_4.dll").write_bytes(b"community-proxy")
    (runtime_assets / "SCEPatchRuntime.dll").write_bytes(b"runtime")
    game = tmp_path / "game" / "skate3.exe"
    game.parent.mkdir()
    game.write_bytes(b"game")
    (game.parent / "XInput1_4.dll").write_bytes(b"someone-elses-proxy")

    with pytest.raises(LauncherError, match="unmanaged"):
        services.runtime.prepare(game, "default")


def test_child_environment_removes_pyinstaller_dll_directory(monkeypatch, tmp_path: Path) -> None:
    bundle = tmp_path / "launcher" / "_internal"
    system = tmp_path / "Windows" / "System32"
    user = tmp_path / "tools"
    monkeypatch.setattr(sys, "_MEIPASS", str(bundle), raising=False)
    monkeypatch.setenv("PATH", os.pathsep.join((str(bundle), str(system), str(user))))

    environment = child_process_environment()

    assert environment["PATH"].split(os.pathsep) == [str(system), str(user)]
    assert os.environ["PATH"].split(os.pathsep)[0] == str(bundle)


def test_external_process_resets_and_restores_dll_search(monkeypatch, tmp_path: Path) -> None:
    bundle = tmp_path / "launcher" / "_internal"
    calls: list[str | None] = []
    monkeypatch.setattr(sys, "_MEIPASS", str(bundle), raising=False)
    monkeypatch.setattr(launcher_module, "_set_windows_dll_directory", calls.append)

    with launcher_module.external_process_dll_search():
        calls.append("spawn")

    assert calls == [None, "spawn", str(bundle)]
