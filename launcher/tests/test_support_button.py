"""The launch page's Support us button (user, 2026-12-09): orange, bottom right, opens the Ko-fi page."""
from __future__ import annotations

from PyQt5.QtCore import Qt

import gui.main_window as main_window_module
from gui.main_window import SUPPORT_URL, MainWindow


def test_support_button_opens_the_ko_fi_page(qtbot, services, monkeypatch) -> None:
    opened: list[str] = []
    monkeypatch.setattr(main_window_module.QDesktopServices, "openUrl", lambda url: opened.append(url.toString()) or True)
    window = MainWindow(services)
    qtbot.addWidget(window)
    button = window.ui.supportButton
    assert button.text() == "Support us" and button.objectName() == "supportButton"  # main.qss: the orange look
    qtbot.mouseClick(button, Qt.LeftButton)
    assert opened == [SUPPORT_URL] == ["https://ko-fi.com/skate3community"]
