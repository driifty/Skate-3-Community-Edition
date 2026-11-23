from __future__ import annotations

import base64
import json
import zipfile
from pathlib import Path

import pytest

from backend.services import Services

PNG = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk+A8AAQUBAScY42YAAAAASUVORK5CYII=")


@pytest.fixture
def services(tmp_path: Path) -> Services:
    return Services.create(tmp_path)


def make_sce(path: Path, mod_id: str = "test_mod", version: str = "1.0.0", dependencies: list[str] | None = None, conflicts: list[str] | None = None, unsafe: str | None = None) -> Path:
    info = {"id": mod_id, "name": mod_id.replace("_", " ").title(), "version": version, "type": "wasm", "dependencies": dependencies or [], "conflicts": conflicts or []}
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("info.json", json.dumps(info)); archive.writestr("thumb.png", PNG); archive.writestr("mod/payload.bin", b"safe")
        if unsafe: archive.writestr(unsafe, b"bad")
    return path

