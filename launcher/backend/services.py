from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path

from . import bundled_game
from .activity import ActivityService
from .launcher import GameLauncher
from .logging_setup import configure_logging
from .mod_manager import ModManager
from .paths import AppPaths
from .play_time import PlayTimeService
from .profile_manager import ProfileManager
from .runtime import RuntimeManager
from .settings import SettingsService


@dataclass
class Services:
    paths: AppPaths
    settings: SettingsService
    activity: ActivityService
    profiles: ProfileManager
    mods: ModManager
    runtime: RuntimeManager
    launcher: GameLauncher
    play_time: PlayTimeService

    @classmethod
    def create(cls, root: Path | None = None, verbose: bool = False) -> "Services":
        paths = AppPaths.discover(root)
        configure_logging(paths, verbose)
        settings = SettingsService(paths)
        activity = ActivityService(paths)
        profiles = ProfileManager(paths, settings)
        mods = ModManager(paths, profiles, activity)
        runtime = RuntimeManager(paths, profiles, mods)
        play_time = PlayTimeService(paths)
        launcher = GameLauncher(settings, activity, runtime, play_time)
        bundled_game.restore(paths.root, paths.resources)  # a folder without gamedata\: its stamp and config.ini back
        launcher.adopt_bundled_game(paths.root)
        return cls(paths, settings, activity, profiles, mods, runtime, launcher, play_time)

    def launch_snapshot(self, profile_id: str | None = None) -> dict[str, object]:
        profile = self.profiles.get(profile_id or self.settings.get("active_profile"))
        installed = self.mods.list()
        return {"schema_version": 1, "profile": profile.id, "mods": [installed[mid].to_dict() for mid in profile.enabled_mods if mid in installed], "runtime_capabilities": ["memory-patch-cea-v1", "cosmetics-texture-v1"]}
