from __future__ import annotations

from PyQt5.QtCore import QRectF, Qt
from PyQt5.QtGui import QPainter, QPainterPath, QPixmap
from PyQt5.QtWidgets import QLabel


class CoverImageLabel(QLabel):
    """Aspect-fill image label with clipped six-pixel corners."""

    def __init__(self, parent: object = None):
        super().__init__(parent)
        self._source = QPixmap()
        self.setAttribute(Qt.WA_OpaquePaintEvent, False)

    def set_source(self, path: str) -> None:
        self._source = QPixmap(path)
        self.update()

    def paintEvent(self, event: object) -> None:
        if self._source.isNull():
            super().paintEvent(event)
            return
        painter = QPainter(self)
        painter.setRenderHint(QPainter.Antialiasing, True)
        clip = QPainterPath()
        clip.addRoundedRect(QRectF(self.rect()), 6.0, 6.0)
        painter.setClipPath(clip)
        scaled = self._source.scaled(self.size(), Qt.KeepAspectRatioByExpanding, Qt.SmoothTransformation)
        x = (self.width() - scaled.width()) // 2
        y = (self.height() - scaled.height()) // 2
        painter.drawPixmap(x, y, scaled)

