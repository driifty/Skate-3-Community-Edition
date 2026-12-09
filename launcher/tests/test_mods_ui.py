from __future__ import annotations

from PyQt5.QtCore import Qt

from conftest import make_sce
from gui.main_window import MainWindow


def _installed_window(qtbot, services, tmp_path) -> MainWindow:
    services.mods.install(make_sce(tmp_path / "quick-toggle.sce", mod_id="quick_toggle"))
    window = MainWindow(services)
    qtbot.addWidget(window)
    return window


def test_mod_card_checkbox_toggles_the_mod(qtbot, services, tmp_path) -> None:
    window = _installed_window(qtbot, services, tmp_path)
    item = window.ui.modList.item(0)

    assert item.flags() & Qt.ItemIsUserCheckable
    assert item.checkState() == Qt.Unchecked

    item.setCheckState(Qt.Checked)
    profile = services.profiles.get(services.settings.get("active_profile"))
    assert "quick_toggle" in profile.enabled_mods
    assert window.ui.modList.item(0).checkState() == Qt.Checked

    window.ui.modList.item(0).setCheckState(Qt.Unchecked)
    profile = services.profiles.get(services.settings.get("active_profile"))
    assert "quick_toggle" not in profile.enabled_mods
    assert window.ui.modList.item(0).checkState() == Qt.Unchecked


def test_uninstall_clears_and_collapses_mod_details(qtbot, services, tmp_path) -> None:
    window = _installed_window(qtbot, services, tmp_path)
    item = window.ui.modList.item(0)
    window.ui.modList.setCurrentItem(item)
    window.ui.modDetails.setMaximumWidth(360)

    assert window.selected_mod == "quick_toggle"
    assert window.ui.removeModButton.isEnabled()

    window.remove_mod()

    assert window.ui.modList.count() == 0
    assert window.selected_mod == ""
    assert window.ui.modDetails.maximumWidth() == 0
    assert window.ui.detailTitle.text() == "Select a mod to inspect it"
    assert not window.ui.toggleModButton.isEnabled()
    assert not window.ui.removeModButton.isEnabled()


# ---------------------------------------------------------------------------------------------------- the cards (2026-11-28)
CONFIG = """max_fps = 300
[mods]
# Graphics Overhaul: dynamic lighting and shadows.
graphics_overhaul = on
# Media Controls: the game's music controls play your own music.
media_controls = off
# Clean Replays: unlisted in the game, so no card (UNLISTED_BUILTIN_MODS).
clean_replays = on
# Skater Trail: taken out of the game; an older config.ini still has it until the game's next start.
skater_trail = off
"""


def _game_window(qtbot, services, tmp_path, monkeypatch) -> MainWindow:
    """A window on a game folder whose config.ini has two built-in mods, plus one installed mod; shown off screen, no pads."""
    from backend.controllers import devices
    monkeypatch.setattr(devices, "WINDOWS", False)
    game = tmp_path / "game"
    (game / "gamedata").mkdir(parents=True)
    (game / "skate 3.exe").write_bytes(b"MZ")
    (game / "gamedata" / "config.ini").write_text(CONFIG, encoding="utf-8")
    settings = services.settings.load(); settings["game"]["executable"] = str(game / "skate 3.exe"); services.settings.save(settings)
    window = _installed_window(qtbot, services, tmp_path)
    window.setAttribute(Qt.WA_DontShowOnScreen, True)
    window.resize(1300, 800); window.show(); window.navigate(1)
    qtbot.wait(50)
    return window


def _ids(window) -> list[str]:
    return [window.ui.modList.item(i).data(Qt.UserRole) for i in range(window.ui.modList.count())]


def test_cards_name_the_game_s_own_mods_and_the_filters_pick_them(qtbot, services, tmp_path, monkeypatch) -> None:
    from gui.mod_cards import ROLE_BADGE, ROLE_SUMMARY
    window = _game_window(qtbot, services, tmp_path, monkeypatch)
    assert _ids(window) == ["builtin:graphics_overhaul", "builtin:media_controls", "quick_toggle"]
    first = window.ui.modList.item(0)
    assert first.text() == "Graphics Overhaul" and first.data(ROLE_BADGE) == "BUILT IN"
    assert first.data(ROLE_SUMMARY) == "Dynamic lighting and shadows."
    assert window.ui.modsPageCount.text() == "1 of 3 on"
    window.ui.modFilterBuiltin.click(); assert _ids(window) == ["builtin:graphics_overhaul", "builtin:media_controls"]
    window.ui.modFilterInstalled.click(); assert _ids(window) == ["quick_toggle"]
    window.ui.modFilterEnabled.click(); assert _ids(window) == ["builtin:graphics_overhaul"]
    window.ui.modFilterAll.click(); window.ui.modSearch.setText("music"); assert _ids(window) == ["builtin:media_controls"]


def test_the_card_switch_turns_a_mod_on_without_opening_it(qtbot, services, tmp_path, monkeypatch) -> None:
    window = _game_window(qtbot, services, tmp_path, monkeypatch)
    view = window.ui.modList

    def click_switch(row: int) -> None:
        rect = view.visualRect(view.model().index(row, 0))
        switch = window.mod_delegate.switch_rect(window.mod_delegate._card(type("O", (), {"rect": rect})()))
        qtbot.mouseClick(view.viewport(), Qt.LeftButton, pos=switch.center().toPoint())

    click_switch(2)  # the installed mod: on in the profile
    assert "quick_toggle" in services.profiles.get(services.settings.get("active_profile")).enabled_mods
    assert window.selected_mod == "" and window.ui.modDetails.maximumWidth() == 0  # the details stay shut
    click_switch(1)  # a built-in mod: on in config.ini [mods]
    assert "media_controls = on" in (tmp_path / "game" / "gamedata" / "config.ini").read_text(encoding="utf-8")
    assert window.ui.modsPageCount.text() == "3 of 3 on"


def test_weather_is_greyed_out_without_the_graphics_overhaul(qtbot, services, tmp_path, monkeypatch) -> None:
    from gui.mod_cards import ROLE_SUBTITLE
    monkeypatch.setitem(globals(), "CONFIG", "[mods]\n# Graphics Overhaul: lighting.\ngraphics_overhaul = off\n# Weather: snow and rain.\nweather = on\n")
    window = _game_window(qtbot, services, tmp_path, monkeypatch)
    view = window.ui.modList
    assert _ids(window)[:2] == ["builtin:graphics_overhaul", "builtin:weather"]
    assert view.item(1).data(ROLE_SUBTITLE) == "Needs Graphics Overhaul"
    qtbot.mouseClick(view.viewport(), Qt.LeftButton, pos=view.visualRect(view.model().index(1, 0)).center())
    assert window.selected_mod == "builtin:weather" and not window.ui.toggleModButton.isEnabled()
    assert window.ui.detailMeta.text().startswith("Needs the Graphics Overhaul on")
    window._set_mod_enabled("builtin:weather", False)
    assert "weather = on" in (tmp_path / "game" / "gamedata" / "config.ini").read_text(encoding="utf-8")
    window._set_mod_enabled("builtin:graphics_overhaul", True)
    assert view.item(1).data(ROLE_SUBTITLE) == "Part of the game"


def test_details_show_the_mod_and_close(qtbot, services, tmp_path, monkeypatch) -> None:
    window = _game_window(qtbot, services, tmp_path, monkeypatch)
    view = window.ui.modList
    qtbot.mouseClick(view.viewport(), Qt.LeftButton, pos=view.visualRect(view.model().index(0, 0)).center())
    assert window.selected_mod == "builtin:graphics_overhaul"
    assert window.ui.detailTitle.text() == "Graphics Overhaul" and window.ui.detailMeta.text() == "Built into the game"
    assert window.ui.toggleModButton.text() == "Disable" and window.ui.removeModButton.isHidden()
    qtbot.mouseClick(view.viewport(), Qt.LeftButton, pos=view.visualRect(view.model().index(2, 0)).center())
    assert window.selected_mod == "quick_toggle" and not window.ui.removeModButton.isHidden()
    assert window.ui.toggleModButton.text() == "Enable" and window.ui.toggleModButton.property("primary")
    window.ui.closeDetailsButton.click()
    assert window.selected_mod == "" and window.ui.modDetails.maximumWidth() == 0 and view.currentRow() == -1


def test_grid_cards_share_out_the_row_and_list_rows_fill_it(qtbot, services, tmp_path, monkeypatch) -> None:
    from gui.mod_cards import CARD_MIN_WIDTH
    window = _game_window(qtbot, services, tmp_path, monkeypatch)
    view = window.ui.modList
    rects = [view.visualRect(view.model().index(i, 0)) for i in range(3)]
    assert rects[0].top() == rects[1].top() == rects[2].top()  # one row: all three fit side by side
    assert rects[0].width() >= CARD_MIN_WIDTH and rects[0].right() < rects[1].left() + 1
    window.set_mod_view("list", save=False); qtbot.wait(20)
    rects = [view.visualRect(view.model().index(i, 0)) for i in range(3)]
    assert rects[0].left() == rects[1].left() and rects[0].bottom() < rects[1].top() + 1
    assert rects[0].width() > view.viewport().width() * 0.9
