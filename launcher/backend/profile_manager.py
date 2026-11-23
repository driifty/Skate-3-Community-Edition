from __future__ import annotations

import json
import re
import shutil
from pathlib import Path

from .errors import ValidationError
from .models import Profile
from .paths import AppPaths
from .settings import SettingsService
from .storage import atomic_write_json, data_lock, read_json


def slugify(value: str) -> str:
    slug = re.sub(r"[^a-z0-9]+", "-", value.lower()).strip("-")
    if not slug:
        raise ValidationError("Profile name must contain letters or digits.")
    return slug[:64]


class ProfileManager:
    def __init__(self, paths: AppPaths, settings: SettingsService):
        self.paths, self.settings = paths, settings
        self.ensure_default()

    def _path(self, profile_id: str) -> Path:
        return self.paths.profiles / f"{profile_id}.json"

    def ensure_default(self) -> None:
        path = self._path("default")
        if not path.exists():
            atomic_write_json(path, Profile("default", "Default").to_dict())

    def list(self) -> list[Profile]:
        return [self.get(path.stem) for path in sorted(self.paths.profiles.glob("*.json"))]

    def get(self, profile_id: str) -> Profile:
        raw = read_json(self._path(profile_id), None)
        if not isinstance(raw, dict):
            raise ValidationError(f"Profile not found: {profile_id}")
        return Profile(str(raw.get("id", profile_id)), str(raw.get("name", profile_id)), list(raw.get("enabled_mods", [])), list(raw.get("load_order", [])), int(raw.get("schema_version", 1)))

    def save(self, profile: Profile) -> None:
        with data_lock(self._path(profile.id)):
            atomic_write_json(self._path(profile.id), profile.to_dict())

    def create(self, name: str) -> Profile:
        base, profile_id, counter = slugify(name), slugify(name), 2
        while self._path(profile_id).exists():
            profile_id, counter = f"{base}-{counter}", counter + 1
        profile = Profile(profile_id, name.strip())
        self.save(profile)
        return profile

    def rename(self, profile_id: str, name: str) -> Profile:
        profile = self.get(profile_id)
        profile.name = name.strip() or profile.name
        self.save(profile)
        return profile

    def duplicate(self, profile_id: str, name: str) -> Profile:
        source, result = self.get(profile_id), self.create(name)
        result.enabled_mods, result.load_order = list(source.enabled_mods), list(source.load_order)
        self.save(result)
        return result

    def delete(self, profile_id: str) -> None:
        if profile_id == "default":
            raise ValidationError("The default profile cannot be deleted.")
        self.get(profile_id)
        self._path(profile_id).unlink()
        if self.settings.get("active_profile") == profile_id:
            self.settings.set("active_profile", "default")

    def select(self, profile_id: str) -> Profile:
        profile = self.get(profile_id)
        self.settings.set("active_profile", profile_id)
        return profile

    def export_profile(self, profile_id: str, destination: Path) -> None:
        atomic_write_json(destination, self.get(profile_id).to_dict())

    def import_profile(self, source: Path) -> Profile:
        try:
            raw = json.loads(source.read_text(encoding="utf-8"))
        except (OSError, json.JSONDecodeError) as exc:
            raise ValidationError(f"Invalid profile JSON: {exc}") from exc
        if not isinstance(raw, dict) or not isinstance(raw.get("name"), str) or not isinstance(raw.get("enabled_mods", []), list):
            raise ValidationError("Profile JSON requires a name and enabled_mods array.")
        profile = self.create(raw["name"])
        profile.enabled_mods = [str(v) for v in raw.get("enabled_mods", [])]
        self.save(profile)
        return profile
