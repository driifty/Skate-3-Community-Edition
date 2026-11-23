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
