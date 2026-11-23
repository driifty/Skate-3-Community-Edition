from __future__ import annotations

from pathlib import Path

from PyQt5.QtGui import QIcon
from PyQt5.QtWidgets import QAction, QApplication, QMenu, QSystemTrayIcon


def _tray_logo(resources: Path) -> Path:
    """Use a contrasting monochrome mark for the current Windows taskbar theme."""
    light_system_theme = False
    try:
        import winreg

        key_path = r"Software\Microsoft\Windows\CurrentVersion\Themes\Personalize"
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, key_path) as key:
            light_system_theme = bool(winreg.QueryValueEx(key, "SystemUsesLightTheme")[0])
    except (ImportError, OSError):
        pass
    variant = "logo_black.png" if light_system_theme else "logo_white.png"
    return resources / "assets" / "branding" / variant


class TrayController:
    def __init__(self, window: object, launch_callback: object, resources: Path):
        self.tray: QSystemTrayIcon | None = None
        if not QSystemTrayIcon.isSystemTrayAvailable(): return
        tray = QSystemTrayIcon(QIcon(str(_tray_logo(resources))), window)
        tray.setToolTip("Skate 3 Community Edition")
        menu = QMenu()
        show_action = QAction("Show Community Edition", menu); show_action.triggered.connect(window.show_and_raise)
        launch_action = QAction("Launch Skate 3", menu); launch_action.triggered.connect(launch_callback)
        exit_action = QAction("Exit", menu); exit_action.triggered.connect(QApplication.quit)
        menu.addAction(show_action); menu.addAction(launch_action); menu.addSeparator(); menu.addAction(exit_action)
        tray.setContextMenu(menu); tray.activated.connect(lambda reason: window.show_and_raise() if reason == QSystemTrayIcon.DoubleClick else None)
        tray.show(); self.tray = tray

    def hide_for_game(self, window: object) -> None:
        if self.tray: window.hide(); self.tray.showMessage("Skate 3", "Game launched. The launcher will return when it exits.")

