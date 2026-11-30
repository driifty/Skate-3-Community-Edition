"""Replay Editor FX packs (`replay_fx` mods, backend/replay_fx.py; user, 2026-11-30: "custom effects loaded from fx packs as a mod"):
the example pack installs, the checks refuse what the game would refuse, and a launch puts the enabled packs in the game's replay_fx
folder (and takes them out again), as cosmetics packs are."""
from __future__ import annotations

import json
import zipfile
from pathlib import Path

import pytest

from backend.cosmetics import MANAGED_MARKER
from backend.errors import ValidationError
from backend.replay_fx import REPLAY_FX_TYPE, check_replay_fx, replay_fx_folder, summary_of, sync_replay_fx
from backend.services import Services

EXAMPLE = Path(__file__).resolve().parents[1] / "examples" / "example_replay_fx"


def pack_sce(folder: Path, out: Path, info: dict | None = None) -> Path:
    with zipfile.ZipFile(out, "w") as archive:
        for path in sorted(p for p in folder.rglob("*") if p.is_file()):
            name = path.relative_to(folder).as_posix()
            if name == "info.json" and info is not None:
                archive.writestr(name, json.dumps(info))
            else:
                archive.write(path, name)
    return out


def example_info() -> dict:
    return json.loads((EXAMPLE / "info.json").read_text(encoding="utf-8"))


def names_of(folder: Path) -> list[str]:
    return [p.relative_to(folder).as_posix() for p in folder.rglob("*") if p.is_file()]


def test_the_example_pack_passes_and_installs(services: Services, tmp_path: Path) -> None:
    result = check_replay_fx(example_info(), names_of(EXAMPLE))
    assert result.presets == ("teal-orange", "camcorder-rec", "night-out") and result.cameras == ("vx-low", "long-side")
    assert result.warnings == ()
    metadata = services.mods.install(pack_sce(EXAMPLE, tmp_path / "fx.sce"))
    assert metadata.id == "example-replay-fx" and metadata.type == REPLAY_FX_TYPE
    presets, cameras = summary_of(metadata.extra)
    assert presets == ["Teal Orange", "Camcorder REC", "Night Out"] and cameras == ["VX Low Follow", "Long Lens Side"]


@pytest.mark.parametrize("change, message", [
    (lambda i: i["presets"][0]["look"].update(wobble=1), "unknown look value 'wobble'"),
    (lambda i: i["presets"][0].update(lut="luts/missing.cube"), "not in the pack"),
    (lambda i: i["presets"][0].update(lut="../../secret.cube"), "inside the pack"),
    (lambda i: i["presets"][0].update(overlay="overlays/rec.gif"), "must be one of"),
    (lambda i: i["presets"][1].update(id="teal-orange"), "two presets"),
    (lambda i: i["cameras"][0].update(mode="drone"), "mode must be one of"),
    (lambda i: i["cameras"][0].update(offset=[1, 2]), "three numbers"),
    (lambda i: i["cameras"][0].update(fx="no-such-preset"), "not a preset of this pack"),
    (lambda i: (i.update(presets=[]), i.update(cameras=[])), "at least one preset or camera"),
])
def test_what_the_game_would_refuse_is_refused(change, message: str) -> None:
    info = example_info()
    change(info)
    with pytest.raises(ValidationError, match=message):
        check_replay_fx(info, names_of(EXAMPLE))


def test_out_of_range_values_are_warned_not_refused() -> None:
    info = example_info()
    info["presets"][2]["look"]["grain"] = 5
    assert any("grain 5" in w for w in check_replay_fx(info, names_of(EXAMPLE)).warnings)


def test_a_launch_puts_enabled_packs_in_the_games_folder(services: Services, tmp_path: Path) -> None:
    game = tmp_path / "game"
    (game / "gamedata").mkdir(parents=True)
    services.mods.install(pack_sce(EXAMPLE, tmp_path / "fx.sce"))
    target = replay_fx_folder(game)
    assert target == game / "gamedata" / "replay_fx"
    synced = sync_replay_fx(game, services.paths.mods, [("example-replay-fx", "1.0.0")])
    assert synced.staged == ("example-replay-fx",) and synced.copied == ("example-replay-fx",)
    pack = target / "example-replay-fx"
    assert (pack / "info.json").is_file() and (pack / "mod" / "luts" / "teal_orange.cube").is_file() and (pack / MANAGED_MARKER).is_file()
    # unchanged: not copied again; the player's own pack beside it is left alone; disabled: taken out
    (target / "my-own").mkdir()
    (target / "my-own" / "info.json").write_text("{}", encoding="utf-8")
    assert sync_replay_fx(game, services.paths.mods, [("example-replay-fx", "1.0.0")]).copied == ()
    assert sync_replay_fx(game, services.paths.mods, []).removed == ("example-replay-fx",)
    assert not pack.exists() and (target / "my-own" / "info.json").is_file()


def test_the_runtime_stages_enabled_packs_for_the_community_game(services: Services, tmp_path: Path) -> None:
    game = tmp_path / "game"
    (game / "gamedata").mkdir(parents=True)
    exe = game / "skate 3.exe"
    exe.write_bytes(b"MZ")
    services.mods.install(pack_sce(EXAMPLE, tmp_path / "fx.sce"))
    profile = services.settings.get("active_profile")
    services.mods.set_enabled("example-replay-fx", profile, True, confirmed=True)
    prepared = services.runtime.prepare(exe, profile, "community")
    assert prepared.replay_fx_mods == ("example-replay-fx",) and prepared.replay_fx_copied == ("example-replay-fx",)
    assert (game / "gamedata" / "replay_fx" / "example-replay-fx" / "info.json").is_file()
