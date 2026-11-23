from __future__ import annotations

import zipfile
from pathlib import Path

import pytest

from backend.errors import ConfirmationRequired, ValidationError
from backend.mod_validator import inspect_package, validate_metadata
from conftest import make_sce


def test_metadata_and_malformed_archive(tmp_path: Path) -> None:
    with pytest.raises(ValidationError): validate_metadata({"id": "Bad ID", "name": "x", "version": "1", "type": "wasm"})
    bad = tmp_path / "bad.sce"; bad.write_bytes(b"not zip")
    with pytest.raises(ValidationError): inspect_package(bad)


@pytest.mark.parametrize("name", ["../escape", "/absolute", "C:/absolute"])
def test_zip_traversal(tmp_path: Path, name: str) -> None:
    package = make_sce(tmp_path / "unsafe.sce", unsafe=name)
    with pytest.raises(ValidationError): inspect_package(package)


def test_install_replace_remove(services, tmp_path: Path) -> None:
    one = make_sce(tmp_path / "one.sce", version="1.0.0")
    two = make_sce(tmp_path / "two.sce", version="2.0.0")
    services.mods.install(one)
    with pytest.raises(ConfirmationRequired): services.mods.install(two)
    services.mods.install(two, replace=True)
    assert services.mods.get("test_mod").version == "2.0.0"
    services.mods.remove("test_mod")
    assert "test_mod" not in services.mods.list()


def test_failed_replacement_preserves_old(services, tmp_path: Path, monkeypatch) -> None:
    one = make_sce(tmp_path / "one.sce")
    two = make_sce(tmp_path / "two.sce", version="2.0.0")
    services.mods.install(one)
    import backend.mod_manager as module
    real = module.atomic_write_json
    def fail(path, value):
        if path == services.mods.registry_path: raise OSError("simulated")
        real(path, value)
    monkeypatch.setattr(module, "atomic_write_json", fail)
    with pytest.raises(OSError): services.mods.install(two, replace=True)
    assert (services.paths.mods / "test_mod" / "info.json").exists()


def test_dependencies_conflicts_and_cycle(services, tmp_path: Path) -> None:
    for file, mod_id, deps, conflicts in [
        ("base.sce", "base_mod", [], []), ("addon.sce", "addon_mod", ["base_mod>=1"], []), ("other.sce", "other_mod", [], ["base_mod"]),
    ]: services.mods.install(make_sce(tmp_path / file, mod_id, dependencies=deps, conflicts=conflicts))
    plan = services.mods.plan_enable("addon_mod", "default")
    assert plan.enable == {"addon_mod", "base_mod"}
    with pytest.raises(ConfirmationRequired): services.mods.set_enabled("addon_mod", "default", True)
    services.mods.set_enabled("addon_mod", "default", True, confirmed=True)
    services.mods.set_enabled("other_mod", "default", True, confirmed=True)
    assert "base_mod" not in services.profiles.get("default").enabled_mods
    a = make_sce(tmp_path / "a.sce", "cycle_a", dependencies=["cycle_b"]); b = make_sce(tmp_path / "b.sce", "cycle_b", dependencies=["cycle_a"])
    services.mods.install(a); services.mods.install(b)
    with pytest.raises(ValidationError): services.mods.plan_enable("cycle_a", "default")


def test_removal_impact_all_profiles(services, tmp_path: Path) -> None:
    services.mods.install(make_sce(tmp_path / "base.sce", "base_mod")); services.mods.install(make_sce(tmp_path / "addon.sce", "addon_mod", dependencies=["base_mod"]))
    second = services.profiles.create("Second")
    for pid in ("default", second.id): services.mods.set_enabled("addon_mod", pid, True, confirmed=True)
    impact = services.mods.removal_impact("base_mod")
    assert set(impact) == {"default", second.id}
    with pytest.raises(ConfirmationRequired): services.mods.remove("base_mod")
    services.mods.remove("base_mod", confirmed=True)
    assert all("addon_mod" not in p.enabled_mods for p in services.profiles.list())

