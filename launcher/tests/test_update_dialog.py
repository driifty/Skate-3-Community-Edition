"""The update prompt, its progress window and the Settings rows (gui/update_dialog.py, MainWindow ==== updates ====)."""
from __future__ import annotations

from PyQt5.QtCore import Qt
from PyQt5.QtWidgets import QLabel, QTextBrowser

from backend.release_signing import GAME_NAME, LAUNCHER_NAME
from backend.updater import CheckResult, parse_releases
from gui.main_window import MainWindow
from gui.update_dialog import UpdateProgressDialog, UpdatePromptDialog
from tests.test_updater import api_release


def result(status: str = "update") -> CheckResult:
    old, _ = api_release("v.0.1.9", "111111", "2026-12-01T00:00:00Z", b"L1", b"G1")
    new, _ = api_release("v.0.2.0", "222222", "2026-12-08T00:00:00Z", b"L2", b"G2", signed="notes")
    releases = parse_releases([old, new])
    return CheckResult(status, releases[0], (LAUNCHER_NAME, GAME_NAME), releases[1] if status == "update" else None)


def test_prompt_buttons_and_notes(qtbot):
    for button, choice in (("update_button", "update"), ("later_button", "later"), ("skip_button", "skip")):
        dialog = UpdatePromptDialog(result()); qtbot.addWidget(dialog)
        qtbot.mouseClick(getattr(dialog, button), Qt.LeftButton)
        assert dialog.choice == choice
    dialog = UpdatePromptDialog(result()); qtbot.addWidget(dialog)
    notes = dialog.findChild(QTextBrowser).toPlainText()
    assert "playtest build 222222" in notes and "sce-release-signature" not in notes
    head = dialog.findChild(QLabel).text()
    assert "build 222222 (v.0.2.0) is out" in head and "You have build 111111" in head
    unknown = UpdatePromptDialog(result("unknown")); qtbot.addWidget(unknown)
    assert "not a GitHub release" in unknown.findChild(QLabel).text()


def test_progress_cancel(qtbot):
    dialog = UpdateProgressDialog(result()); qtbot.addWidget(dialog)
    dialog.set_progress("skate 3.exe", 41_000_000, 82_000_000)
    assert dialog.bar.value() == 500 and "41 / 82 MB" in dialog.label.text()
    dialog.reject()  # Esc
    assert dialog.is_cancelled() and not dialog.cancel_button.isEnabled()
    dialog.set_progress("", 0, 0)
    assert dialog.label.text() == "Installing ..."


def test_settings_rows(qtbot, services):
    window = MainWindow(services); qtbot.addWidget(window)
    assert window.auto_update_box.isChecked() and window.rollback_row.isHidden()
    window.auto_update_box.setChecked(False)
    assert services.settings.get("updates.check_on_launch") is False
    assert not window.updater.check_on_launch()  # also: python main.py is never a built launcher
