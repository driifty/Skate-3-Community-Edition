# The testing folder

One command builds the game the way players get it, builds the launcher, and puts both in one folder you can play from:

```
MAKE_TEST_FOLDER.cmd
```

(or `python tools/make_test_folder.py [OUT] [options]`). The folder is `.TESTING BUILDS\Skate 3 Community Edition` in the
repository (git-ignored). Run it again after any change to refresh the folder in place; your `config.ini` and the launcher's
settings, profiles and installed mods are kept.

## What is in it

Two exes and `gamedata\` (user, 2026-11-26: "build/playtest should have a launcher.exe and skate 3.exe all other shi is stored
in the exe par gamedata, that should be a folder alongside the exe like the skate cpp exe"):

| | |
|---|---|
| `launcher.exe` | the launcher, one file (built from `launcher/`: `build.bat onefile`); it finds `skate 3.exe` beside it by itself |
| `skate 3.exe` | the game (`cmake --preset playtest`), its data files packed onto its end (tools/make_playtest.py, tools/playtest_files.txt: today the controller settings window and Drifty's painted lights, `modding\data\glow-paint`) |
| `gamedata\` | everything else: |
| `gamedata\config.ini` | the game's settings (`[mods]` turns the built-in mods on and off) |
| `gamedata\sce-build.json` | the build stamp: the exe's SHA-256 and build id. The launcher plays only the exe that matches it |
| `gamedata\<iso>`, `<TU3>`, `DLC\` | your ISO, Title Update 3 and DLC, hard-linked from "skate 3 files" (no copies on the same drive) |
| `gamedata\launcher\` | the launcher's settings, profiles, logs (`data\`) and installed mods (`mods\`) |
| `gamedata\maps\` | the repository's example custom map (`maps\ExamplePlaza\ExamplePlaza.blend`; your other maps there are kept): pause > Challenge Map > Locations |
| `gamedata\demos\`, `videos\` | appear with your first recording (F9 in the game) and render: demo files to play back, verify or render to video (docs/DEMOS.md); left out of the testers' zip |
| `gamedata\cosmetics\` | the launcher's enabled cosmetics mods (docs/MODDING.md "Custom cosmetics") |
| `gamedata\profile\`, `input_configs\`, `cache\`, `last_run.log` | the save, the controller settings, the game's caches (its working folder is `cache\files`), the last run's log |

The testers' zip (the old `pak.bat`): `python tools/make_playtest.py "<folder>" --zip-only`, written next to the folder (the
default config.ini, none of this PC's saves, demos, videos or launcher state). The controller settings on their own (the old
`controller config.bat`): the launcher's **Controllers** page, or `skate 3.exe -controller`. A folder made before this
layout (config.ini, maps, `launcher\`, `Launcher.bat`, `pak.bat` ... beside the exe) is moved into it at the next refresh:
nothing already in `gamedata\` is replaced.

In the launcher: **Mods** switches the game's built-in mods (and installed ones) on their cards, **Settings > Game**
switches the game's other `config.ini` settings (online, maps, controllers, ...; the `[dev]` testing ones are under
Settings > Developer), **Controllers** sets up the pads (the game's F8 window, now in the launcher). If the launcher is open while you refresh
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
3. **The launcher**: `launcher/build.bat onefile` (its patch-runtime DLL, the UI, its tests, PyInstaller with
   `launcher_onefile.spec`) into `launcher/dist/launcher.exe`, then copied to `OUT\launcher.exe`. (`build.bat` alone still
   makes the portable two-exe launcher folder, `launcher.spec`.)
4. **The stamp**: `OUT\gamedata\sce-build.json`.
5. **Updates off, and the signature**: the folder's launcher gets Settings > Launch > Automatic updates OFF
   (`gamedata\launcher\data\settings.json`; every test build, user 2026-12-07). The testers' zip leaves `gamedata\launcher` out,
   so testers get updates on. With the release signing key on this PC (`local\release-signing\sce-release-signing-key.txt`,
   or `SCE_RELEASE_SIGNING_KEY`), `tools/sign_release.py` writes `sce-release-<build>.sig` beside OUT: when the build goes on
   GitHub, upload it with `launcher.exe` and `skate 3.exe` (or put `tools/sign_release.py OUT --notes`'s comment in the
   release notes). An unsigned release is never installed by the launcher (`launcher/README.md` "Updates").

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

`launcher/README.md` "Supported executables": a Community Edition build is verified against `gamedata\sce-build.json` (or
an older folder's `sce-build.json` beside the exe); nothing is staged into its folder (the game's mods are built in and
switched in `gamedata\config.ini`); the recomp build's `.cea` patch mods are reported as not applied. The launcher's
paths: `launcher/backend/game_folder.py`, `paths.py` (its own state in `gamedata\launcher` when the folder has `gamedata\`).
