from __future__ import annotations

import logging
import os
import shlex
import subprocess
import sys
import threading
from contextlib import contextmanager
from ctypes import WinDLL, get_last_error
from ctypes.wintypes import BOOL, LPCWSTR
from pathlib import Path
from typing import Callable

from .activity import ActivityService
from .errors import LauncherError
from .settings import SettingsService
from .runtime import RuntimeManager
from .verification import VerificationResult, verify_executable

log = logging.getLogger(__name__)


def child_process_environment() -> dict[str, str]:
    """Return an environment that cannot leak PyInstaller's DLL path to the game."""
    environment = os.environ.copy()
    bundle_directory = getattr(sys, "_MEIPASS", None)
    if not bundle_directory:
        return environment

    bundle_path = os.path.normcase(os.path.abspath(os.fspath(bundle_directory)))
    executable_root = os.path.normcase(os.path.abspath(os.path.dirname(sys.executable)))
    clean_path: list[str] = []
    for entry in environment.get("PATH", "").split(os.pathsep):
        comparable = entry.strip().strip('"')
        if comparable:
            candidate = os.path.normcase(os.path.abspath(comparable))
            if candidate == bundle_path or candidate.startswith(bundle_path + os.sep):
                continue
            if candidate == executable_root or candidate.startswith(executable_root + os.sep):
                continue
        clean_path.append(entry)
    environment["PATH"] = os.pathsep.join(clean_path)
    return environment


def _set_windows_dll_directory(path: str | None) -> None:
    kernel32 = WinDLL("kernel32", use_last_error=True)
    function = kernel32.SetDllDirectoryW
    function.argtypes = [LPCWSTR]
    function.restype = BOOL
    if not function(path):
        raise OSError(get_last_error(), "SetDllDirectoryW failed")


@contextmanager
def external_process_dll_search():
    """Temporarily undo PyInstaller's process-wide DLL search override."""
    bundle_directory = getattr(sys, "_MEIPASS", None)
    if os.name != "nt" or not bundle_directory:
        yield
        return
    _set_windows_dll_directory(None)
    try:
        yield
    finally:
        _set_windows_dll_directory(os.fspath(bundle_directory))


class GameLauncher:
    def __init__(self, settings: SettingsService, activity: ActivityService, runtime: RuntimeManager):
        self.settings, self.activity, self.runtime = settings, activity, runtime
        self._process: subprocess.Popen[bytes] | None = None
        self._lock = threading.Lock()

    @property
    def running(self) -> bool:
        return self._process is not None and self._process.poll() is None

    def verify(self) -> VerificationResult:
        path = Path(str(self.settings.get("game.executable")))
        result = verify_executable(path)
        log.info("Executable verification: path=%s valid=%s hash=%s error=%s", path, result.valid, result.actual_hash, result.error)
        return result

    def launch(self, arguments: str | None = None, on_exit: Callable[[int], None] | None = None, profile_id: str | None = None) -> subprocess.Popen[bytes]:
        with self._lock:
            if self.running:
                raise LauncherError("Skate 3 is already running.")
            result = self.verify()
            if not result.valid:
                raise LauncherError(result.error or "Executable verification failed.")
            executable = Path(result.path)
            selected_profile = profile_id or str(self.settings.get("active_profile"))
            prepared = self.runtime.prepare(executable, selected_profile)
            log.info("Prepared native runtime: profile=%s mods=%s files=%s", prepared.profile, prepared.patch_mods, prepared.patch_files)
            raw_args = arguments if arguments is not None else str(self.settings.get("game.launch_arguments"))
            try:
                args = [str(executable), *shlex.split(raw_args, posix=False)]
                with external_process_dll_search():
                    self._process = subprocess.Popen(
                        args,
                        cwd=executable.parent,
                        shell=False,
                        env=child_process_environment(),
                    )
            except OSError as exc:
                raise LauncherError(f"Could not launch Skate 3: {exc}") from exc
            self.activity.add("game_launched", "Launched Skate 3", {"profile": selected_profile, "patch_files": prepared.patch_files})
            threading.Thread(target=self._wait, args=(self._process, on_exit), daemon=True, name="game-monitor").start()
            return self._process

    def _wait(self, process: subprocess.Popen[bytes], on_exit: Callable[[int], None] | None) -> None:
        code = process.wait()
        self.activity.add("game_exited", f"Skate 3 exited with code {code}")
        if on_exit:
            on_exit(code)

