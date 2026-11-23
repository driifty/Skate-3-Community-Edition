from __future__ import annotations

from pathlib import Path

from PyQt5.QtCore import QPoint, QSize, Qt
from PyQt5.QtGui import QIcon, QMouseEvent, QPixmap
from PyQt5.QtWidgets import QHBoxLayout, QLabel, QToolButton, QWidget


class TitleBar(QWidget):
    def __init__(self, window: QWidget, resources: Path):
        super().__init__(window)
        self.window_ref = window
        self._drag_offset: QPoint | None = None
        layout = QHBoxLayout(self)
        layout.setContentsMargins(14, 0, 8, 0)
        layout.setSpacing(10)
        self.logo = QLabel()
        self.logo.setObjectName("titleLogo")
        self.logo.setFixedSize(24, 24)
        self.logo.setPixmap(
            QPixmap(str(resources / "assets" / "branding" / "logo_white.png")).scaled(
                22, 22, Qt.KeepAspectRatio, Qt.SmoothTransformation
            )
        )
        self.logo.setAlignment(Qt.AlignCenter)
        layout.addWidget(self.logo)
        layout.addSpacing(9)
        self.title = QLabel("SKATE 3  /  COMMUNITY EDITION")
        self.title.setObjectName("windowTitleLabel")
        self.title.hide()
        layout.addWidget(self.title)
        layout.addStretch()
        icons = resources / "assets" / "icons"
        self.minimise = self._button(icons / "minimize.png", "Minimise")
        self.maximise = self._button(icons / "maximize.png", "Maximise or restore")
        self.close = self._button(icons / "close.png", "Close", "closeButton")
        layout.addWidget(self.minimise); layout.addWidget(self.maximise); layout.addWidget(self.close)
        self.minimise.clicked.connect(window.showMinimized)
        self.maximise.clicked.connect(self.toggle_maximise)
        self.close.clicked.connect(window.close)

    def _button(self, icon_path: Path, tooltip: str, name: str = "titleButton") -> QToolButton:
        button = QToolButton()
        button.setObjectName(name)
        button.setToolTip(tooltip)
        button.setIcon(QIcon(str(icon_path)))
        button.setIconSize(QSize(12, 12))
        button.setToolButtonStyle(Qt.ToolButtonIconOnly)
        button.setFixedSize(32, 30)
        return button

    def toggle_maximise(self) -> None:
        self.window_ref.showNormal() if self.window_ref.isMaximized() else self.window_ref.showMaximized()

    def mouseDoubleClickEvent(self, event: QMouseEvent) -> None:
        if event.button() == Qt.LeftButton: self.toggle_maximise()

    def mousePressEvent(self, event: QMouseEvent) -> None:
        if event.button() == Qt.LeftButton:
            if hasattr(self.window_ref.windowHandle(), "startSystemMove") and self.window_ref.windowHandle().startSystemMove():
                return
            self._drag_offset = event.globalPos() - self.window_ref.frameGeometry().topLeft()

    def mouseMoveEvent(self, event: QMouseEvent) -> None:
        if self._drag_offset and event.buttons() & Qt.LeftButton and not self.window_ref.isMaximized():
            self.window_ref.move(event.globalPos() - self._drag_offset)

    def mouseReleaseEvent(self, event: QMouseEvent) -> None:
        self._drag_offset = None

