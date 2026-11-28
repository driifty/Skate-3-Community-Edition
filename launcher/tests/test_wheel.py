"""The mouse wheel (gui/widgets.py WheelGuard; user, 2026-11-28: "can we make it so you can use the scrollwheel on scrollable
areas ... make the scroll use the smooth one not the steppy one")."""
from __future__ import annotations

import pytest
from PyQt5.QtCore import QPoint, QPointF, Qt
from PyQt5.QtGui import QWheelEvent
from PyQt5.QtWidgets import QApplication, QLabel, QListWidget, QScrollArea, QSpinBox, QVBoxLayout, QWidget

from gui.widgets import WheelGuard


def wheel(widget: QWidget, notches: float = -1, pixels: QPoint = QPoint()) -> None:
    """One wheel turn over the widget's middle (negative = towards you: the page goes down)."""
    middle = QPointF(widget.rect().center())
    event = QWheelEvent(middle, QPointF(widget.mapToGlobal(widget.rect().center())), pixels, QPoint(0, round(120 * notches)),
                        Qt.NoButton, Qt.NoModifier, Qt.NoScrollPhase, False)
    QApplication.sendEvent(widget, event)


@pytest.fixture
def page(qtbot):
    guard = WheelGuard()
    QApplication.instance().installEventFilter(guard)
    area = QScrollArea()
    area.setWidgetResizable(True)
    body = QWidget()
    layout = QVBoxLayout(body)
    area.label = QLabel("top")
    area.spin = QSpinBox()
    area.spin.setValue(5)
    area.inner = QListWidget()
    area.inner.addItems([f"row {i}" for i in range(60)])
    area.inner.setFixedHeight(120)
    layout.addWidget(area.label)
    layout.addWidget(area.spin)
    layout.addWidget(area.inner)
    for i in range(80):
        layout.addWidget(QLabel(f"line {i}"))
    area.setWidget(body)
    area.resize(300, 300)
    qtbot.addWidget(area)
    area.setAttribute(Qt.WA_DontShowOnScreen, True)
    area.show()
    qtbot.wait(20)
    yield area
    QApplication.instance().removeEventFilter(guard)


def test_a_notch_slides_the_page_and_notches_add_up(qtbot, page) -> None:
    bar = page.verticalScrollBar()
    wheel(page.label)
    qtbot.wait(40)
    assert 0 < bar.value() < WheelGuard.PIXELS_PER_NOTCH  # on its way: an animation, not a jump
    qtbot.waitUntil(lambda: bar.value() == WheelGuard.PIXELS_PER_NOTCH, timeout=1000)
    wheel(page.label); wheel(page.label)
    qtbot.waitUntil(lambda: bar.value() == 3 * WheelGuard.PIXELS_PER_NOTCH, timeout=1000)
    wheel(page.label, notches=10)  # up past the top: stops there
    qtbot.waitUntil(lambda: bar.value() == 0, timeout=1000)


def test_over_a_box_the_page_scrolls_and_the_box_keeps_its_value(qtbot, page, monkeypatch) -> None:
    bar = page.verticalScrollBar()
    wheel(page.spin)
    qtbot.waitUntil(lambda: bar.value() == WheelGuard.PIXELS_PER_NOTCH, timeout=1000)
    assert page.spin.value() == 5
    monkeypatch.setattr(page.spin, "hasFocus", lambda: True)  # clicked into: the wheel is the box's
    before = bar.value()
    wheel(page.spin)
    assert page.spin.value() == 4 and bar.value() == before


def test_an_inner_list_scrolls_first_then_hands_on_to_the_page(qtbot, page) -> None:
    page.verticalScrollBar().setValue(0)
    inner = page.inner.verticalScrollBar()
    wheel(page.inner.viewport())
    qtbot.waitUntil(lambda: inner.value() == min(inner.maximum(), WheelGuard.PIXELS_PER_NOTCH), timeout=1000)  # slid all the way
    assert page.inner.verticalScrollMode() == QListWidget.ScrollPerPixel and page.verticalScrollBar().value() == 0
    inner.setValue(inner.maximum())  # at its end: the page moves instead
    wheel(page.inner.viewport())
    qtbot.waitUntil(lambda: page.verticalScrollBar().value() > 0, timeout=1000)
    assert inner.value() == inner.maximum()


def test_touchpad_pixels_move_at_once(qtbot, page) -> None:
    bar = page.verticalScrollBar()
    wheel(page.label, notches=-0.1, pixels=QPoint(0, -37))
    assert bar.value() == 37
