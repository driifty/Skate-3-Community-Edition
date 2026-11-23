from __future__ import annotations

from pathlib import Path

from PyQt5.QtGui import QPalette
from PyQt5.QtWidgets import QFileDialog, QInputDialog, QMenu, QMessageBox

from gui.theme import configure_application_theme


def test_dark_theme_covers_every_popup_family(qapp) -> None:
    resources = Path(__file__).resolve().parents[1]
    configure_application_theme(qapp, resources)

    stylesheet = qapp.styleSheet()
    for selector in ("QDialog", "QMessageBox", "QInputDialog", "QFileDialog", "QMenu", "QToolTip"):
        assert selector in stylesheet

    for popup in (QMessageBox(), QInputDialog(), QFileDialog(), QMenu()):
        assert popup.palette().color(QPalette.Window).name() == "#101315"
        assert popup.palette().color(QPalette.WindowText).name() == "#f4f5f6"
