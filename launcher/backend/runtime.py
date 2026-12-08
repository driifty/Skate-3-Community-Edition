from __future__ import annotations

import hashlib
import json
import os
import shutil
import uuid
from dataclasses import dataclass
from pathlib import Path

from .cosmetics import COSMETICS_TYPE, sync_cosmetics
from .replay_fx import REPLAY_FX_TYPE, sync_replay_fx
from .tas import TAS_TYPE, sync_tas
from .weather import WEATHER_TYPE, sync_weather
from .christmas import CHRISTMAS_TYPE, sync_christmas
from .plugins import PLUGIN_TYPE, sync_plugins
from .errors import LauncherError
from .mod_manager import ModManager
from .patch_format import validate_patch_file
from .paths import AppPaths
from .profile_manager import ProfileManager


@dataclass(frozen=True)
class RuntimePreparation:
    profile: str
    patch_mods: tuple[str, ...]
    patch_files: int
    proxy_installed: bool
    not_applied: tuple[str, ...] = ()  # enabled patch mods left out (a Community Edition build: they target the recomp exe)
    # ==== custom cosmetics ==== (backend/cosmetics.py) the enabled cosmetics mods now in the Community Edition game's cosmetics
    # folder, those copied this launch, and enabled ones whose folder there is the player's own (not replaced). A recomp build has
    # no Edit Skater items: its enabled cosmetics mods are listed in cosmetics_not_applied.
    cosmetic_mods: tuple[str, ...] = ()
    cosmetics_copied: tuple[str, ...] = ()
    cosmetics_blocked: tuple[str, ...] = ()
    cosmetics_not_applied: tuple[str, ...] = ()
    # ==== replay studio ==== (backend/replay_fx.py) the enabled FX packs now in the game's replay_fx folder, those copied this launch,
    # and enabled ones whose folder there is the player's own.
    replay_fx_mods: tuple[str, ...] = ()
    replay_fx_copied: tuple[str, ...] = ()
    replay_fx_blocked: tuple[str, ...] = ()
    # ==== TAS ==== (backend/tas.py) the enabled TAS mods (their keys) now in the game's tas folder, those copied this launch, and enabled
    # ones whose folder there is the player's own.
    tas_mods: tuple[str, ...] = ()
    tas_copied: tuple[str, ...] = ()
    tas_blocked: tuple[str, ...] = ()
    # ==== weather ==== (backend/weather.py) the enabled Weather packs now in the game's weather folder, those copied this launch, and
    # enabled ones whose folder there is the player's own.
    weather_mods: tuple[str, ...] = ()
    weather_copied: tuple[str, ...] = ()
    weather_blocked: tuple[str, ...] = ()
    # ==== christmas ==== (backend/christmas.py) the enabled Christmas packs now in the game's christmas folder, those copied this launch,
    # and enabled ones whose folder there is the player's own.
    christmas_mods: tuple[str, ...] = ()
    christmas_copied: tuple[str, ...] = ()
    christmas_blocked: tuple[str, ...] = ()
    # ==== plugins ==== (backend/plugins.py) the enabled plugin mods now in the game's plugins folder, those copied this launch, enabled
    # ones whose folder there is the player's own, and enabled ones left out because their code failed the signature check.
    plugin_mods: tuple[str, ...] = ()
    plugins_copied: tuple[str, ...] = ()
    plugins_blocked: tuple[str, ...] = ()
    plugins_refused: tuple[str, ...] = ()


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        while chunk := stream.read(1024 * 1024):
            digest.update(chunk)
    return digest.hexdigest().upper()


def _atomic_copy(source: Path, destination: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    temporary = destination.with_name(f".{destination.name}.{uuid.uuid4().hex}.tmp")
    try:
        shutil.copy2(source, temporary)
        os.replace(temporary, destination)
    finally:
        temporary.unlink(missing_ok=True)


class RuntimeManager:
    def __init__(self, paths: AppPaths, profiles: ProfileManager, mods: ModManager):
        self.paths, self.profiles, self.mods = paths, profiles, mods

    @property
    def runtime_assets(self) -> Path:
        return self.paths.resources / "assets" / "runtime"

    def prepare(self, executable: Path, profile_id: str, kind: str = "recomp") -> RuntimePreparation:
        if kind == "community":
            # A Community Edition build carries its own mods (config.ini [mods]) and is not the recomp exe the .cea patches
            # are written for: nothing is staged and no XInput proxy goes into its folder.
            profile = self.profiles.get(profile_id)
            installed = self.mods.list()
            skipped = tuple(m for m in profile.enabled_mods if m in installed and installed[m].type == "patch")
            # its Edit Skater items: the enabled cosmetics mods copied into the cosmetics folder beside the exe
            cosmetics = [(m, installed[m].version) for m in profile.enabled_mods if m in installed and installed[m].type == COSMETICS_TYPE]
            synced = sync_cosmetics(executable.resolve().parent, self.paths.mods, cosmetics)
            # its Replay Editor FX packs: the enabled replay_fx mods copied into the replay_fx folder beside the exe
            packs = [(m, installed[m].version) for m in profile.enabled_mods if m in installed and installed[m].type == REPLAY_FX_TYPE]
            fx = sync_replay_fx(executable.resolve().parent, self.paths.mods, packs)
            # its TAS tools: the enabled tas mods' keys copied into the tas folder beside the exe (the game opens its TAS core with one)
            keys = [(m, installed[m].version) for m in profile.enabled_mods if m in installed and installed[m].type == TAS_TYPE]
            tas = sync_tas(executable.resolve().parent, self.paths.mods, keys)
            # its weather: the enabled weather mods (the drops' / bolt's shaders, the recordings) copied into the weather folder
            weather_packs = [(m, installed[m].version) for m in profile.enabled_mods if m in installed and installed[m].type == WEATHER_TYPE]
            weather = sync_weather(executable.resolve().parent, self.paths.mods, weather_packs)
            # its decorations: the enabled christmas mods (the trees' and bulbs' models, where they stand) copied into the christmas folder
            christmas_packs = [(m, installed[m].version) for m in profile.enabled_mods if m in installed and installed[m].type == CHRISTMAS_TYPE]
            christmas = sync_christmas(executable.resolve().parent, self.paths.mods, christmas_packs)
            # its plugin mods: the enabled plugin packs (signed code) copied into the plugins folder beside the exe
            plugin_packs = [(m, installed[m].version) for m in profile.enabled_mods if m in installed and installed[m].type == PLUGIN_TYPE]
            plugins, refused = sync_plugins(executable.resolve().parent, self.paths.mods, plugin_packs)
            return RuntimePreparation(profile.id, (), 0, False, skipped, synced.staged, synced.copied, synced.blocked,
                                      replay_fx_mods=fx.staged, replay_fx_copied=fx.copied, replay_fx_blocked=fx.blocked,
                                      tas_mods=tas.staged, tas_copied=tas.copied, tas_blocked=tas.blocked,
                                      weather_mods=weather.staged, weather_copied=weather.copied, weather_blocked=weather.blocked,
                                      christmas_mods=christmas.staged, christmas_copied=christmas.copied, christmas_blocked=christmas.blocked,
                                      plugin_mods=plugins.staged, plugins_copied=plugins.copied, plugins_blocked=plugins.blocked,
                                      plugins_refused=refused)
        game_dir = executable.resolve().parent
        proxy_source = self.runtime_assets / "XInput1_4.dll"
        runtime_source = self.runtime_assets / "SCEPatchRuntime.dll"
        if not proxy_source.is_file() or not runtime_source.is_file():
            raise LauncherError("Community Edition native runtime files are missing. Rebuild the launcher.")

        proxy_installed = self._ensure_proxy(game_dir, proxy_source)
        profile = self.profiles.get(profile_id)
        installed = self.mods.list()
        ordered_ids = [mod_id for mod_id in profile.load_order if mod_id in profile.enabled_mods]
        ordered_ids.extend(sorted(set(profile.enabled_mods) - set(ordered_ids)))

        mods_root = game_dir / "Mods"
        target = mods_root / "SCE"
        stage = mods_root / f".sce-stage-{uuid.uuid4().hex}"
        backup = mods_root / f".sce-backup-{uuid.uuid4().hex}"
        patch_mods: list[str] = []
        patch_count = 0
        try:
            (stage / "runtime").mkdir(parents=True, exist_ok=False)
            shutil.copy2(runtime_source, stage / "runtime" / "SCEPatchRuntime.dll")
            for mod_id in ordered_ids:
                metadata = installed.get(mod_id)
                if metadata is None or metadata.type != "patch":
                    continue
                source_root = (self.paths.mods / mod_id / "mod").resolve()
                patch_paths = (
                    sorted(
                        path
                        for path in source_root.rglob("*")
                        if path.is_file() and path.suffix.casefold() == ".cea"
                    )
                    if source_root.is_dir()
                    else []
                )
                if not patch_paths:
                    raise LauncherError(f"Enabled patch mod {mod_id!r} contains no .cea patch files.")
                for patch_path in patch_paths:
                    resolved = patch_path.resolve()
                    if source_root not in resolved.parents:
                        raise LauncherError(f"Patch file escaped its installed mod directory: {patch_path}")
                    validate_patch_file(resolved)
                    relative = resolved.relative_to(source_root)
                    destination = stage / "patches" / mod_id / relative
                    destination.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(resolved, destination)
                    patch_count += 1
                patch_mods.append(mod_id)
            manifest = {
                "schema_version": 1,
                "profile": profile.id,
                "patch_mods": patch_mods,
                "patch_files": patch_count,
            }
            (stage / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
            if target.exists():
                os.replace(target, backup)
            os.replace(stage, target)
            if backup.exists():
                shutil.rmtree(backup)
        except Exception:
            if target.exists() and backup.exists():
                shutil.rmtree(target, ignore_errors=True)
                os.replace(backup, target)
            raise
        finally:
            shutil.rmtree(stage, ignore_errors=True)
            shutil.rmtree(backup, ignore_errors=True)
        cosmetics_skipped = tuple(m for m in ordered_ids if m in installed and installed[m].type == COSMETICS_TYPE)
        return RuntimePreparation(profile.id, tuple(patch_mods), patch_count, proxy_installed, cosmetics_not_applied=cosmetics_skipped)

    def _ensure_proxy(self, game_dir: Path, source: Path) -> bool:
        destination = game_dir / "XInput1_4.dll"
        marker = game_dir / ".sce-community-edition.json"
        bundled_hash = _sha256(source)
        if destination.exists():
            current_hash = _sha256(destination)
            if current_hash == bundled_hash:
                marker.write_text(json.dumps({"schema_version": 1, "managed_xinput_sha256": bundled_hash}, indent=2) + "\n", encoding="utf-8")
                return False
            managed_hash = ""
            try:
                managed_hash = str(json.loads(marker.read_text(encoding="utf-8")).get("managed_xinput_sha256", ""))
            except (OSError, json.JSONDecodeError, AttributeError):
                pass
            if current_hash != managed_hash:
                raise LauncherError(
                    "The game folder already contains an unmanaged XInput1_4.dll. "
                    "Remove it or confirm it is the Community Edition proxy before launching."
                )
        _atomic_copy(source, destination)
        marker.write_text(json.dumps({"schema_version": 1, "managed_xinput_sha256": bundled_hash}, indent=2) + "\n", encoding="utf-8")
        return True
