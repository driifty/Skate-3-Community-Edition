from __future__ import annotations

from pathlib import Path

from PyQt5.QtGui import QColor, QPalette
from PyQt5.QtWidgets import QApplication, QStyleFactory


def configure_application_theme(app: QApplication, resources: Path) -> None:
    """Apply one dark palette and stylesheet to every application window."""
    fusion = QStyleFactory.create("Fusion")
    if fusion is not None:
        app.setStyle(fusion)

    palette = QPalette()
    colours = {
        QPalette.Window: "#101315",
        QPalette.WindowText: "#f4f5f6",
        QPalette.Base: "#181d1f",
        QPalette.AlternateBase: "#20262a",
        QPalette.ToolTipBase: "#242a2d",
        QPalette.ToolTipText: "#f4f5f6",
        QPalette.Text: "#f4f5f6",
        QPalette.Button: "#242a2d",
        QPalette.ButtonText: "#f4f5f6",
        QPalette.BrightText: "#ffffff",
        QPalette.Link: "#ff8a32",
        QPalette.Highlight: "#ff7400",
        QPalette.HighlightedText: "#101315",
    }
    for role, colour in colours.items():
        palette.setColor(QPalette.All, role, QColor(colour))
    palette.setColor(QPalette.Disabled, QPalette.WindowText, QColor("#70787e"))
    palette.setColor(QPalette.Disabled, QPalette.Text, QColor("#70787e"))
    palette.setColor(QPalette.Disabled, QPalette.ButtonText, QColor("#70787e"))
    if hasattr(QPalette, "PlaceholderText"):
        palette.setColor(QPalette.All, QPalette.PlaceholderText, QColor("#7f898f"))
    app.setPalette(palette)

    stylesheet = resources / "assets" / "styles" / "main.qss"
    if stylesheet.is_file():
        app.setStyleSheet(stylesheet.read_text(encoding="utf-8"))
