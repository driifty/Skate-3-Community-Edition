# The testing folder

One command builds the game the way players get it, builds the launcher, and puts both in one folder you can play from:

```
MAKE_TEST_FOLDER.cmd
```

(or `python tools/make_test_folder.py [OUT] [options]`). The folder is `.TESTING BUILDS\Skate 3 Community Edition` in the
repository (git-ignored). Run it again after any change to refresh the folder in place; your `config.ini` and the launcher's
settings, profiles and installed mods are kept.

## What is in it

| | |
|---|---|
| `Launcher.bat` | starts `launcher\Skate3CommunityEdition.exe` |
| `launcher\` | the launcher (built from `launcher/`); it finds `skate 3.exe` in the folder above by itself |
| `skate 3.exe` | the game (`cmake --preset playtest`), its data files packed onto its end (tools/make_playtest.py) |
| `sce-build.json` | the build stamp: the exe's SHA-256 and build id. The launcher plays only the exe that matches it |
| `config.ini` | the game's settings (`[mods]` turns the built-in mods on and off) |
| `gamedata\` | your ISO, Title Update 3 and DLC, hard-linked from "skate 3 files" (no copies on the same drive) |
| `controller config.bat` | the controller settings window on its own |
| `pak.bat` | zips the folder for testers (the default config.ini, none of this PC's saves or launcher state) |
| `maps\` | the repository's example custom map (`maps\ExamplePlaza\ExamplePlaza.blend`; your other maps there are kept): pause > Challenge Map > Locations |
| `demos\` | appears with your first recording (F9 in the game): demo files to play back, verify or render to video (docs/DEMOS.md); left out of pak.bat's zip |

In the launcher: **Game Settings > Game** switches the game's `config.ini` settings (mods, online, controllers, ...),
**Controllers** sets up the pads (the game's F8 window, now in the launcher). If the launcher is open while you refresh
the folder, the game part is refreshed and the launcher is left as it is (close it and run again to update it).

The game reads only this folder: nothing in it uses the repository, so it plays the same as a tester's copy.

## Steps it runs

1. **The game**: `cmake --preset playtest`, then `cmake --build --preset playtest` (`build/playtest`). The online key folder
   of your normal game build is reused (`--online-key-dir`, else `SKATE3_ONLINE_KEY_DIR`, else `build/game`'s
   `SKATE3_ONLINE_KEY_DIR`); only the folder's path goes to CMake, the key never leaves it.
2. **The folder**: `tools/make_playtest.py OUT --build-id N`. The exe packs the converted files the game still needs
   (research/DEV_SETUP.md Tier 3: `private/`, `work/`); a clean clone has none, so they are read from the local checkout it
   was cloned from (a git remote that is a folder on this PC with a `private/` folder: here `skate 3 cpp`, remote `cpp`),
   or from `--source-root CHECKOUT`.
3. **The launcher**: `launcher/build.bat` (its patch-runtime DLL, the UI, its tests, PyInstaller) into `launcher/dist`, then
   copied to `OUT\launcher`.
4. **The stamp**: `OUT\sce-build.json`.

The launcher needs a Python 3.10+ with `launcher/requirements.txt`. Once:

```
py -3 -m venv launcher\.venv
launcher\.venv\Scripts\python -m pip install -r launcher\requirements.txt
```

(or point `--launcher-python` / `SCE_PYTHON` at one you have).

## Options

- `--skip-game-build`: use `build/playtest`'s exe as it is (only the folder, launcher and stamp are refreshed).
- `--skip-launcher-build`: use `launcher/dist` as it is.
- `--no-game-files`: leave the ISO, title update and DLC out; `--copy`: copy them instead of hard-linking.
- `--source-root CHECKOUT`: where the converted files come from (see step 2).
- `--build-id N`: the build id (default: a random 6-digit one; the launcher shows it when it verifies the game).

## How the launcher and the game fit together

`launcher/README.md` "Supported executables": a Community Edition build is verified against `sce-build.json`; nothing is
staged into its folder (the game's mods are built in and switched in `config.ini`); the recomp build's `.cea` patch mods
are reported as not applied.
