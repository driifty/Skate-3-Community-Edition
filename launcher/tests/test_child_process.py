"""The game's process: started without the frozen launcher's DLL folder in its search path (moved here from
test_patch_runtime.py when the .cea patch runtime was removed, 2026-12-09)."""
from __future__ import annotations

import os
import sys
from pathlib import Path

import backend.launcher as launcher_module
from backend.launcher import child_process_environment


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
