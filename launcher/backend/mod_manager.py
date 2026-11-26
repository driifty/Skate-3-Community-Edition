from __future__ import annotations

import json
import os
import shutil
import tempfile
import uuid
import zipfile
from pathlib import Path
from typing import Any

from packaging.version import Version

from .activity import ActivityService
from .dependency_resolver import DependencyResolver, ResolutionPlan
from .errors import ConfirmationRequired, ValidationError
from .locking import data_lock
from .mod_validator import inspect_package, safe_extract, validate_metadata
from .models import ModMetadata
from .paths import AppPaths
from .profile_manager import ProfileManager
from .storage import atomic_write_json, read_json


class ModManager:
    def __init__(self, paths: AppPaths, profiles: ProfileManager, activity: ActivityService):
        self.paths, self.profiles, self.activity = paths, profiles, activity
        self.registry_path = paths.data / "mods.json"

    def _registry(self) -> dict[str, Any]:
        return read_json(self.registry_path, {"schema_version": 1, "mods": {}})

    def list(self) -> dict[str, ModMetadata]:
        result: dict[str, ModMetadata] = {}
        for mod_id, raw in self._registry().get("mods", {}).items():
            try:
                result[mod_id] = validate_metadata(raw)
            except ValidationError:
                continue
        return result

    def get(self, mod_id: str) -> ModMetadata:
        try:
            return self.list()[mod_id]
        except KeyError as exc:
            raise ValidationError(f"Mod is not installed: {mod_id}") from exc

    def install(self, package: Path, replace: bool = False) -> ModMetadata:
        inspection = inspect_package(package)
        metadata = inspection.metadata
        existing = self.list().get(metadata.id)
        if existing and not replace:
            relation = "upgrade" if Version(metadata.version) > Version(existing.version) else "downgrade" if Version(metadata.version) < Version(existing.version) else "same-version replacement"
            raise ConfirmationRequired(f"{metadata.id} is already installed; {relation} requires --yes.")
        with data_lock(self.registry_path, 60):
            staging_root = Path(tempfile.mkdtemp(prefix="sce-", dir=self.paths.data))  # beside the mods (same drive), not in the game folder
            staged = staging_root / metadata.id
            target = self.paths.mods / metadata.id
            backup = self.paths.mods / f".{metadata.id}.backup-{uuid.uuid4().hex}"
            try:
                safe_extract(package, staged)
                validate_metadata(json.loads((staged / "info.json").read_text(encoding="utf-8")))
                if target.exists():
                    os.replace(target, backup)
                os.replace(staged, target)
                registry = self._registry()
                registry.setdefault("mods", {})[metadata.id] = metadata.to_dict()
                atomic_write_json(self.registry_path, registry)
                if backup.exists():
                    shutil.rmtree(backup)
            except Exception:
                if target.exists() and backup.exists():
                    shutil.rmtree(target, ignore_errors=True)
                    os.replace(backup, target)
                raise
            finally:
                shutil.rmtree(staging_root, ignore_errors=True)
        self.activity.add("mod_replaced" if existing else "mod_installed", f"{'Replaced' if existing else 'Installed'} {metadata.name}", {"id": metadata.id, "version": metadata.version})
        return metadata

    def install_folder(self, folder: Path, replace: bool = False) -> ModMetadata:
        """A mod folder as a modder has it before packing (info.json, thumb.png, mod/): packed into a temporary .sce and installed
        like one (the same checks)."""
        if not folder.is_dir() or not (folder / "info.json").is_file():
            raise ValidationError("A mod folder needs an info.json (with thumb.png and mod/ beside it).")
        staging = Path(tempfile.mkdtemp(prefix="sce-pack-", dir=self.paths.data))
        try:
            package = staging / f"{folder.name}.sce"
            with zipfile.ZipFile(package, "w", zipfile.ZIP_DEFLATED) as archive:
                for path in sorted(folder.rglob("*")):
                    if path.is_file() and not path.name.startswith(".sce-"):
                        archive.write(path, path.relative_to(folder).as_posix())
            return self.install(package, replace)
        finally:
            shutil.rmtree(staging, ignore_errors=True)

    def install_path(self, path: Path, replace: bool = False) -> ModMetadata:
        """An .sce / .zip package or a mod folder."""
        return self.install_folder(path, replace) if path.is_dir() else self.install(path, replace)

    def removal_impact(self, mod_id: str) -> dict[str, list[str]]:
        self.get(mod_id)
        resolver, impact = DependencyResolver(self.list()), {}
        for profile in self.profiles.list():
            if mod_id in profile.enabled_mods:
                affected = sorted(resolver.plan_disable(mod_id, set(profile.enabled_mods)).disable)
                impact[profile.id] = affected
        return impact

    def remove(self, mod_id: str, confirmed: bool = False) -> None:
        metadata = self.get(mod_id)
        impact = self.removal_impact(mod_id)
        if impact and not confirmed:
            raise ConfirmationRequired(f"Removing {mod_id} affects profiles: {', '.join(impact)}. Use --yes to proceed.")
        with data_lock(self.registry_path):
            for profile in self.profiles.list():
                profile.enabled_mods = [v for v in profile.enabled_mods if v not in set(impact.get(profile.id, [])) | {mod_id}]
                self.profiles.save(profile)
            target = self.paths.mods / mod_id
            trash = self.paths.mods / f".{mod_id}.remove-{uuid.uuid4().hex}"
            if target.exists():
                os.replace(target, trash)
            try:
                registry = self._registry()
                registry.get("mods", {}).pop(mod_id, None)
                atomic_write_json(self.registry_path, registry)
                shutil.rmtree(trash, ignore_errors=True)
            except Exception:
                if trash.exists():
                    os.replace(trash, target)
                raise
        self.activity.add("mod_removed", f"Removed {metadata.name}", {"id": mod_id})

    def plan_enable(self, mod_id: str, profile_id: str) -> ResolutionPlan:
        profile = self.profiles.get(profile_id)
        return DependencyResolver(self.list()).plan_enable(mod_id, set(profile.enabled_mods))

    def set_enabled(self, mod_id: str, profile_id: str, enabled: bool, confirmed: bool = False) -> ResolutionPlan:
        profile = self.profiles.get(profile_id)
        current = set(profile.enabled_mods)
        resolver = DependencyResolver(self.list())
        plan = resolver.plan_enable(mod_id, current) if enabled else resolver.plan_disable(mod_id, current)
        if plan.missing:
            raise ValidationError("Missing dependencies: " + ", ".join(plan.missing))
        secondary = (plan.enable - {mod_id}) | (plan.disable - {mod_id})
        if secondary and not confirmed:
            raise ConfirmationRequired(f"Operation also changes: {', '.join(sorted(secondary))}. Use --yes to proceed.")
        current |= plan.enable
        current -= plan.disable
        profile.enabled_mods = sorted(current)
        self.profiles.save(profile)
        self.activity.add("mod_enabled" if enabled else "mod_disabled", f"{'Enabled' if enabled else 'Disabled'} {mod_id} in {profile.name}")
        return plan

