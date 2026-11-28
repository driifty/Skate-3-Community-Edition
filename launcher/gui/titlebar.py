"""The window's own title bar: a slim strip above the page with minimise, maximise / restore and close (user, 2026-11-28:
"clean up the top bar as i think style wise it looks a bit off"). The sidebar runs the window's full height with the logo,
so the strip has no logo or title of its own; it drags the window and double-clicks maximise. The buttons draw their own
thin icons (crisp at any scale) and show a soft square on hover, red for close."""
from __future__ import annotations

from pathlib import Path

from PyQt5.QtCore import QPoint, QPointF, QRectF, QSize, Qt
from PyQt5.QtGui import QColor, QMouseEvent, QPainter, QPen
from PyQt5.QtWidgets import QHBoxLayout, QToolButton, QWidget


class TitleButton(QToolButton):
    def __init__(self, glyph: str, tooltip: str, window: QWidget, name: str = "titleButton"):
        super().__init__()
        self.glyph, self.window_ref = glyph, window
        self.setObjectName(name)
        self.setToolTip(tooltip)
        self.setFixedSize(QSize(40, 30))
        self.setCursor(Qt.ArrowCursor)
        self.setFocusPolicy(Qt.NoFocus)
        self.setAttribute(Qt.WA_Hover, True)  # repaint on mouse in / out (the hover square)

    def paintEvent(self, _event: object) -> None:  # noqa: N802 (Qt)
        p = QPainter(self)
        p.setRenderHint(QPainter.Antialiasing, True)
        hot, down = self.underMouse(), self.isDown()
        if hot or down:
            back = QColor("#c42b35" if self.glyph == "close" else "#2a3135")
            if down:
                back = back.darker(115)
            p.setPen(Qt.NoPen)
            p.setBrush(back)
            p.drawRoundedRect(QRectF(self.rect()), 6, 6)
        pen = QPen(QColor("#ffffff" if hot else "#aab3b9"), 1.2)
        pen.setCapStyle(Qt.RoundCap)
        p.setPen(pen)
        p.setBrush(Qt.NoBrush)
        c = QPointF(self.width() / 2, self.height() / 2)
        s = 5.0  # half the icon's size
        if self.glyph == "minimise":
            p.drawLine(QPointF(c.x() - s, c.y()), QPointF(c.x() + s, c.y()))
        elif self.glyph == "maximise":
            if self.window_ref.isMaximized():  # restore: two overlapping squares
                p.drawRoundedRect(QRectF(c.x() - s, c.y() - s + 2, 2 * s - 2, 2 * s - 2), 1.5, 1.5)
                p.drawPolyline(QPointF(c.x() - s + 2, c.y() - s), QPointF(c.x() + s - 1, c.y() - s),
                               QPointF(c.x() + s, c.y() - s + 1), QPointF(c.x() + s, c.y() + s - 2))
            else:
                p.drawRoundedRect(QRectF(c.x() - s, c.y() - s, 2 * s, 2 * s), 1.5, 1.5)
        else:
            p.drawLine(QPointF(c.x() - s, c.y() - s), QPointF(c.x() + s, c.y() + s))
            p.drawLine(QPointF(c.x() - s, c.y() + s), QPointF(c.x() + s, c.y() - s))
        p.end()


class TitleBar(QWidget):
    def __init__(self, window: QWidget, resources: Path):
        super().__init__(window)
        self.window_ref = window
        self._drag_offset: QPoint | None = None
        self.setObjectName("titleBar")
        layout = QHBoxLayout(self)
        layout.setContentsMargins(0, 8, 8, 0)
        layout.setSpacing(4)
        layout.addStretch()
        self.minimise = TitleButton("minimise", "Minimise", window)
        self.maximise = TitleButton("maximise", "Maximise or restore", window)
        self.close = TitleButton("close", "Close", window, "closeButton")
        for button in (self.minimise, self.maximise, self.close):
            layout.addWidget(button, 0, Qt.AlignTop)
        self.minimise.clicked.connect(window.showMinimized)
        self.maximise.clicked.connect(self.toggle_maximise)
        self.close.clicked.connect(window.close)

    def toggle_maximise(self) -> None:
        self.window_ref.showNormal() if self.window_ref.isMaximized() else self.window_ref.showMaximized()

    def mouseDoubleClickEvent(self, event: QMouseEvent) -> None:  # noqa: N802 (Qt)
        if event.button() == Qt.LeftButton: self.toggle_maximise()

    def mousePressEvent(self, event: QMouseEvent) -> None:  # noqa: N802 (Qt)
        if event.button() == Qt.LeftButton:
            begin_resize = getattr(self.window_ref, "begin_edge_resize", None)
            if begin_resize is not None and begin_resize(event.globalPos()):  # the window's top / right edge: resize
                return
            if hasattr(self.window_ref.windowHandle(), "startSystemMove") and self.window_ref.windowHandle().startSystemMove():
                return
            self._drag_offset = event.globalPos() - self.window_ref.frameGeometry().topLeft()

    def mouseMoveEvent(self, event: QMouseEvent) -> None:  # noqa: N802 (Qt)
        if self._drag_offset and event.buttons() & Qt.LeftButton and not self.window_ref.isMaximized():
            self.window_ref.move(event.globalPos() - self._drag_offset)

    def mouseReleaseEvent(self, event: QMouseEvent) -> None:  # noqa: N802 (Qt)
        self._drag_offset = None
