from __future__ import annotations

import json
from pathlib import Path

import pytest

from backend.errors import ValidationError


def test_profile_lifecycle(services, tmp_path: Path) -> None:
    profile = services.profiles.create("Vanilla")
    renamed = services.profiles.rename(profile.id, "Clean")
    duplicate = services.profiles.duplicate(profile.id, "Testing")
    services.profiles.select(duplicate.id)
    export = tmp_path / "export.json"; services.profiles.export_profile(duplicate.id, export)
    imported = services.profiles.import_profile(export)
    assert renamed.name == "Clean" and imported.id != duplicate.id
    services.profiles.delete(profile.id)
    with pytest.raises(ValidationError): services.profiles.delete("default")


def test_import_validation(services, tmp_path: Path) -> None:
    bad = tmp_path / "bad.json"; bad.write_text(json.dumps({"name": 4}))
    with pytest.raises(ValidationError): services.profiles.import_profile(bad)

