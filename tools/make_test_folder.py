#!/usr/bin/env python3
"""Make (or refresh) a testing folder of Skate 3 Community Edition: the game as players get it plus its launcher.

User, 2026-11-23: "merge the launcher into the code too as they are pretty linked tbf and make a workflow that puts a testing
folder together for this". Double-click MAKE_TEST_FOLDER.cmd in the repo root, or:

    python tools/make_test_folder.py [OUT] [--skip-game-build] [--skip-launcher-build] [--launcher-python PATH]
                                           [--online-key-dir DIR] [--build-id N] [--no-game-files] [--copy]
                                           [--source-root CHECKOUT] [--launcher-only]

OUT (default: .TESTING BUILDS\\Skate 3 Community Edition, git-ignored) gets two exes and gamedata\\ (user, 2026-11-26: "build/
playtest should have a launcher.exe and skate 3.exe all other shi is stored in the exe par gamedata"):

    skate 3.exe             the game, its files packed onto its end (tools/make_playtest.py, research/ISO_PLAYTEST.md)
    launcher.exe            the launcher, one file (launcher/build.bat onefile, launcher_onefile.spec); it finds the game
                            beside it by itself and keeps its settings, profiles, logs and installed mods in gamedata\\launcher
                            (kept across refreshes, left out of the testers' zip). It carries skate 3.exe's stamp and the
                            default config.ini (launcher\\dist-game, bundle_game_files): a folder left with only the two exes
                            gets gamedata\\ back when the launcher starts (launcher/backend/bundled_game.py)
    gamedata\\               ISO, TU3, DLC, profile, input_configs, caches (make_playtest.py) and:
      config.ini            the game's settings; kept when OUT already has one, so your settings survive a refresh
      sce-build.json        the build stamp: skate 3.exe's SHA-256 and build id. The launcher verifies the game against it
                            before every launch (launcher/backend/verification.py)
      maps\\                 the repository's example custom maps (maps/: ExamplePlaza.blend), copied over the folder's own
                            (your other .blend maps there are kept); the game lists them under Challenge Map > Locations
      demos\\, videos\\, cosmetics\\   made by the game / the launcher
An older folder (config.ini, maps\\, launcher\\, Launcher.bat, pak.bat ... beside the exe) is moved into this layout.

Updates (launcher/backend/updater.py): every folder made here has the launcher's Automatic updates OFF (gamedata\\launcher\\data\\
settings.json; user, 2026-12-07: "all test builds have that off"); the testers' zip leaves that folder out, so testers get them on.
With the release signing key on this PC (tools/sign_release.py), the folder is signed: OUT's parent gets sce-release-<build>.sig,
the file to upload with the two exes when the build goes on GitHub.

The playtest packs converted files (research/DEV_SETUP.md Tier 3, private/ and work/): a clean clone takes them from the
local checkout it was cloned from (its git remote, e.g. skate 3 cpp) or --source-root. Steps: 1. the game (cmake --preset playtest + build; the online key folder of your game build is reused: --online-key-dir,
else SKATE3_ONLINE_KEY_DIR, else build/game's), 2. the folder (make_playtest.py), 3. the launcher (launcher/build.bat with
--launcher-python, else SCE_PYTHON, else launcher\\.venv: Python 3.10+ with launcher/requirements.txt), 4. the stamp.
The game runs from the folder alone: nothing in it reads the repository.
"""
from __future__ import annotations

import argparse
import json
import os
import random
import re
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
LAUNCHER = REPO / "launcher"
DEFAULT_OUT = REPO / ".TESTING BUILDS" / "Skate 3 Community Edition"
ADDON = REPO / "tools" / "blender" / "skate3_map_tools"  # the Blender add-on for custom maps (docs/CUSTOM_MAPS.md)
sys.path.insert(0, str(REPO / "tools" / "setup"))
sys.path.insert(0, str(LAUNCHER))
from setup import find_cmake  # noqa: E402  (tools/setup/setup.py: on PATH, else Visual Studio's own copy)
from backend.verification import sha256_file, write_build_stamp  # noqa: E402  (the launcher's own stamp format)
sys.path.insert(0, str(REPO / "tools"))
from make_playtest import default_config, merge_move  # noqa: E402  (an older folder's files into gamedata\, nothing there replaced)

LAUNCHER_EXE = "launcher.exe"  # the launcher, one file, beside skate 3.exe
OLD_LAUNCHER_EXES = ("Skate3CommunityEdition.exe", "Skate3CommunityEditionConsole.exe")  # the older launcher\ folder's


def say(text: str) -> None:
    print(text, flush=True)


def run(cmd: list[str], **kw) -> None:
    say("> " + " ".join(f'"{c}"' if " " in c else c for c in cmd))
    if subprocess.run(cmd, cwd=kw.pop("cwd", REPO), **kw).returncode != 0:
        raise SystemExit(f"failed: {' '.join(cmd[:3])} ... (output above)")


def online_key_dir(given: Path | None) -> Path | None:
    """Where the online release key is (never copied or printed: only its folder goes to CMake)."""
    if given:
        return given
    if os.environ.get("SKATE3_ONLINE_KEY_DIR"):
        return Path(os.environ["SKATE3_ONLINE_KEY_DIR"])
    cache = REPO / "build" / "game" / "CMakeCache.txt"
    if cache.is_file():
        m = re.search(r"^SKATE3_ONLINE_KEY_DIR:PATH=(.*)$", cache.read_text(encoding="utf-8", errors="replace"), re.M)
        if m and (Path(m.group(1)) / "release-secret.txt").is_file():
            return Path(m.group(1))
    return None  # CMake's own default (local/online, private/online); none = online play cannot sign in


def build_game(cmake: Path, key_dir: Path | None) -> None:
    configure = [str(cmake), "--preset", "playtest"]
    if key_dir:
        configure.append(f"-DSKATE3_ONLINE_KEY_DIR={key_dir.as_posix()}")
        say(f"online key folder: {key_dir}")
    else:
        say("online key folder: CMake's default (local/online, else private/online)")
    run(configure)
    run([str(cmake), "--build", "--preset", "playtest"])


def launcher_python(given: Path | None) -> Path:
    for candidate in (given, Path(os.environ["SCE_PYTHON"]) if os.environ.get("SCE_PYTHON") else None,
                      LAUNCHER / ".venv" / "Scripts" / "python.exe"):
        if candidate and candidate.is_file():
            return candidate
    raise SystemExit("no Python for the launcher build. Make one (once):\n"
                     "    py -3 -m venv launcher\\.venv\n"
                     "    launcher\\.venv\\Scripts\\python -m pip install -r launcher\\requirements.txt\n"
                     "or pass --launcher-python PATH / set SCE_PYTHON (Python 3.10+ with launcher/requirements.txt)")


def build_launcher(python: Path) -> Path:
    env = dict(os.environ, SCE_PYTHON=str(python))
    run(["cmd", "/c", str(LAUNCHER / "build.bat"), "onefile"], cwd=LAUNCHER, env=env)
    built = LAUNCHER / "dist" / LAUNCHER_EXE
    if not built.is_file():
        raise SystemExit(f"the launcher build left no {built}")
    return built


BUNDLE = LAUNCHER / "dist-game"  # git-ignored (dist*/); launcher_onefile.spec bakes it into launcher.exe as bundled_game\


def bundle_game_files(out: Path, build_id: str | None) -> None:
    """What launcher.exe carries for its folder's game (launcher/backend/bundled_game.py): skate 3.exe's build stamp and the
    game's default config.ini, so a folder left with only the two exes (gamedata\\ deleted) still starts from the launcher
    (user, 2026-11-27: the old "Select and verify" wizard said "Unsupported executable build." there). The stamp is the
    folder's gamedata\\sce-build.json; with none, the skate 3.exe there under `build_id` (--launcher-only --build-id N)."""
    BUNDLE.mkdir(exist_ok=True)
    (BUNDLE / "config.ini").write_bytes(default_config())
    stamp, exe = out / "gamedata" / "sce-build.json", out / "skate 3.exe"
    target = BUNDLE / "sce-build.json"
    if stamp.is_file():
        shutil.copyfile(stamp, target)
    elif build_id and exe.is_file():
        target.write_text(json.dumps({"schema_version": 1, "game": "Skate 3 Community Edition", "executable": exe.name,
                                      "sha256": sha256_file(exe), "build_id": build_id}, indent=2) + "\n", encoding="utf-8")
    else:
        target.unlink(missing_ok=True)
        say("  launcher: no build stamp to carry (the folder has none): a folder without gamedata\\ will not know its game")
        return
    say(f"  launcher: carries the stamp of build {json.loads(target.read_text(encoding='utf-8')).get('build_id', '')} and the default config.ini")


def in_use(path: Path) -> bool:
    """A running exe cannot be opened for writing: it cannot be replaced now."""
    if not path.is_file():
        return False
    try:
        with path.open("r+b"):
            pass
    except PermissionError:
        return True
    return False


def launcher_running(out: Path) -> bool:
    """The folder's launcher is open: its files cannot be replaced now."""
    return in_use(out / LAUNCHER_EXE) or any(in_use(out / "launcher" / exe) for exe in OLD_LAUNCHER_EXES)


def place_launcher(built: Path, out: Path) -> None:
    """The new launcher.exe beside skate 3.exe. Its state (settings, profiles, logs, installed mods) lives in gamedata\\launcher:
    an older folder's launcher\\data and launcher\\mods move there, then the older launcher\\ (its program) and Launcher.bat go."""
    old = out / "launcher"
    home = out / "gamedata" / "launcher"
    for name in ("data", "mods"):
        if (old / name).exists():
            merge_move(old / name, home / name)
    if old.is_dir():
        left = [p for p in old.rglob("*") if p.is_file() and p.relative_to(old).parts[0] in ("data", "mods")]
        if left:  # something of its state was already in gamedata\launcher: the older copy stays for the player to look at
            say(f"  launcher: {len(left)} file(s) of the old launcher\\data / mods were already in gamedata\\launcher; left in {old}")
            for p in old.iterdir():
                if p.name not in ("data", "mods"):
                    shutil.rmtree(p) if p.is_dir() else p.unlink()
        else:
            shutil.rmtree(old)
    (out / "Launcher.bat").unlink(missing_ok=True)
    home.mkdir(parents=True, exist_ok=True)
    shutil.copy2(built, out / LAUNCHER_EXE)


def disable_launcher_updates(out: Path) -> Path:
    """Test folders never ask GitHub for updates (user, 2026-12-07: "make auto updating disablable and all test builds have that
    off"): Settings > Launch > Automatic updates off in the folder's launcher settings, the rest of them kept. The testers' zip
    leaves gamedata\\launcher out (make_playtest.py make_zip), so a tester's launcher starts with updates on."""
    path = out / "gamedata" / "launcher" / "data" / "settings.json"
    try:
        settings = json.loads(path.read_text(encoding="utf-8")) if path.is_file() else {}
    except (OSError, ValueError):
        settings = {}
    if not isinstance(settings, dict):
        settings = {}
    if not isinstance(settings.get("updates"), dict):
        settings["updates"] = {}
    settings["updates"]["check_on_launch"] = False
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(settings, indent=2) + "\n", encoding="utf-8")
    return path


def sign_test_folder(out: Path) -> None:
    """The folder's release signature beside it (tools/sign_release.py), when this PC has the signing key."""
    from sign_release import find_key, sign_folder
    key = find_key()
    if key is None:
        say("  signature: not signed (no release signing key: local\\release-signing\\sce-release-signing-key.txt)")
        return
    path, _ = sign_folder(out, key)
    say(f"  signature: {path} (upload it with the two exes when this build goes on GitHub)")


def addon_zip(folder: Path) -> Path:
    """The Blender add-on as an extension package (its files at the zip's root, no caches): Blender's Install from Disk and
    `--command extension install-file` take it. Written to FOLDER/skate3_map_tools.zip."""
    folder.mkdir(parents=True, exist_ok=True)
    target = folder / "skate3_map_tools.zip"
    temp = folder / "skate3_map_tools.zip.tmp"
    with zipfile.ZipFile(temp, "w", zipfile.ZIP_DEFLATED) as z:
        for f in sorted(ADDON.rglob("*")):
            if f.is_file() and "__pycache__" not in f.parts and f.suffix != ".pyc":
                z.write(f, f.relative_to(ADDON).as_posix())
    os.replace(temp, target)
    return target


def find_blender(given: Path | None) -> Path | None:
    """blender.exe: the one given, else the newest "Blender x.y" (4.2 or later) under Program Files\\Blender Foundation."""
    if given:
        exe = given / "blender.exe" if given.is_dir() else given
        return exe if exe.is_file() else None
    found = []
    for base in {os.environ.get("ProgramFiles", r"C:\Program Files"), r"C:\Program Files"}:
        root = Path(base) / "Blender Foundation"
        for d in root.glob("Blender *") if root.is_dir() else []:
            m = re.match(r"Blender (\d+)\.(\d+)", d.name)
            if m and (int(m.group(1)), int(m.group(2))) >= (4, 2) and (d / "blender.exe").is_file():
                found.append(((int(m.group(1)), int(m.group(2))), d / "blender.exe"))
    return max(found)[1] if found else None


def install_addon(package: Path, blender: Path) -> bool:
    """Installs (or updates) the add-on in the user's Blender and enables it: Blender's own `--command extension install-file -r
    user_default -e`. A running Blender keeps the version it loaded until it is restarted."""
    result = subprocess.run([str(blender), "--command", "extension", "install-file", "-r", "user_default", "-e", str(package)],
                            capture_output=True, text=True, timeout=300)
    if result.returncode != 0:
        tail = (result.stderr or result.stdout or "").strip().splitlines()[-3:]
        say("  add-on: Blender could not install it (" + " | ".join(tail) + ")")
        return False
    return True


def copy_maps(out: Path) -> int:
    """The repository's example maps into OUT/gamedata/maps (one already there is replaced; other maps are left alone)."""
    count = 0
    for blend in sorted((REPO / "maps").rglob("*.blend")):
        target = out / "gamedata" / "maps" / blend.relative_to(REPO / "maps")
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(blend, target)
        count += 1
    return count


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out", type=Path, nargs="?", default=DEFAULT_OUT)
    ap.add_argument("--skip-game-build", action="store_true", help="use build/playtest's exe as it is")
    ap.add_argument("--skip-launcher-build", action="store_true", help="use launcher/dist as it is")
    ap.add_argument("--launcher-only", action="store_true", help="only build and place launcher.exe (the game, the folder's files "
                    "and the stamp stay as they are; with no gamedata\\sce-build.json, --build-id names the skate 3.exe there)")
    ap.add_argument("--launcher-python", type=Path, default=None)
    ap.add_argument("--online-key-dir", type=Path, default=None)
    ap.add_argument("--build-id", default=None)
    ap.add_argument("--blender", type=Path, default=None, help="blender.exe (or its folder) to install the map add-on into (default: "
                    "the newest Blender 4.2+ under Program Files)")
    ap.add_argument("--no-addon-install", action="store_true", help="only write the add-on zip, do not install it into Blender")
    ap.add_argument("--no-game-files", action="store_true", help="leave the ISO, title update and DLC out")
    ap.add_argument("--copy", action="store_true", help="copy the ISO, title update and DLC instead of hard-linking them")
    ap.add_argument("--source-root", type=Path, action="append", default=[],
                    help="a checkout with the converted files (private/, work/) the playtest packs (default: make_playtest.py's, a local "
                         "checkout this one is cloned from)")
    a = ap.parse_args()
    out = a.out.resolve()
    build_id = a.build_id or str(random.randint(100000, 999999))
    if a.launcher_only:
        a.skip_game_build = True

    python = None if a.skip_launcher_build else launcher_python(a.launcher_python)  # fail before the long game build
    if not a.skip_game_build:
        cmake = find_cmake()
        if not cmake:
            raise SystemExit("CMake not found (Visual Studio 2022's C++ workload has one; research/DEV_SETUP.md)")
        say("== 1/4 the game (cmake --preset playtest)")
        build_game(cmake, online_key_dir(a.online_key_dir))

    say(f"== 2/4 the folder: {out}")
    if a.launcher_only:
        say("  --launcher-only: the game and the folder's files stay as they are")
    elif in_use(out / "skate 3.exe"):  # the game is being played: its exe, stamp and maps stay as they are
        say("  game: NOT replaced, skate 3.exe is running. Close the game and run this again.")
    else:
        playtest = [sys.executable, "-B", str(REPO / "tools" / "make_playtest.py"), str(out), "--build-id", build_id]
        if a.no_game_files:
            playtest.append("--no-game-files")
        if a.copy:
            playtest.append("--copy")
        for root in a.source_root:
            playtest += ["--source-root", str(root)]
        run(playtest)

        say(f"  maps: {copy_maps(out)} example map(s) from the repository's maps folder")
        say("== 3/4 the build stamp")  # before the launcher step: the launcher accepts the new game even if that step stops
        stamp = write_build_stamp(out / "skate 3.exe", build_id)
        say(f"  gamedata\\sce-build.json: build {build_id}, SHA-256 {stamp['sha256'][:16]}...")

    say("== 4/4 the launcher")
    built = LAUNCHER / "dist" / LAUNCHER_EXE
    if python is not None:
        bundle_game_files(out, a.build_id if a.launcher_only else None)
        built = build_launcher(python)
    elif not built.is_file():
        raise SystemExit(f"--skip-launcher-build, but there is no built launcher at {built} (launcher\\build.bat onefile)")
    if launcher_running(out):
        say("  launcher: NOT replaced, it is open. Close it and run this again (--skip-game-build is enough).")
    else:
        place_launcher(built, out)
        say(f"  launcher.exe: from {built}")
    say(f"  launcher: automatic updates off in this test folder ({disable_launcher_updates(out)})")
    sign_test_folder(out)
    say("== the Blender add-on")
    package = addon_zip(out.parent)
    say(f"  add-on: {package}")
    if not a.no_addon_install:
        blender = find_blender(a.blender)
        if blender is None:
            say("  add-on: no Blender 4.2 or later found to install it into (Install from Disk the zip above)")
        elif install_addon(package, blender):
            say(f"  add-on: installed and enabled in {blender.parent.name} (restart Blender if it is open)")
    say(f"done: {out}\n  play: launcher.exe (or skate 3.exe directly); refresh: run this again (gamedata\\config.ini and the "
        f"launcher's settings are kept)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
