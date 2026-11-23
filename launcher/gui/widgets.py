from __future__ import annotations

from PyQt5.QtCore import QEvent, QObject, QRectF, Qt
from PyQt5.QtGui import QPainter, QPainterPath, QPixmap
from PyQt5.QtWidgets import QAbstractSlider, QAbstractSpinBox, QApplication, QComboBox, QLabel


class WheelGuard(QObject):
    """App-wide event filter: a number box, drop-down or slider takes the mouse wheel only while it has the keyboard focus (it was
    clicked into). Otherwise the wheel goes to the page under it, so scrolling a settings page never changes a setting on the way
    (it set the game's exposure_ev to +3: user report, 2026-11-23)."""

    def eventFilter(self, obj: QObject, event: QEvent) -> bool:  # noqa: N802 (Qt)
        if event.type() == QEvent.Wheel and isinstance(obj, (QAbstractSpinBox, QComboBox, QAbstractSlider)) and not obj.hasFocus():
            parent = obj.parentWidget()
            if parent is not None:
                QApplication.sendEvent(parent, event)  # scrolls the page (the event goes on up from the parent)
            return True
        return False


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

