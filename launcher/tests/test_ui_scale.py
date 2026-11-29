"""The launcher window scales itself to fit (gui/ui_scale.py; user, 2026-11-24: "make it properly scale itself to fit in
smaller and smaller windows")."""
from __future__ import annotations

import shutil
from pathlib import Path

import pytest
from PyQt5.QtCore import QSize, Qt

from backend.services import Services
from gui import controllers_page, ui_scale

LAUNCHER = Path(__file__).resolve().parents[1]


def test_stylesheet_lengths_scale_but_lines_and_colours_stay() -> None:
    qss = "* { font-size: 10pt; } QPushButton { padding: 10px 14px; border: 1px solid #343e43; letter-spacing: 2px; color: #ff7400; }"
    half = ui_scale.scale_stylesheet(qss, 0.5)
    assert "font-size: 5pt" in half
    assert "padding: 5px 7px" in half
    assert "border: 1px solid #343e43" in half and "letter-spacing: 2px" in half and "#ff7400" in half
    assert ui_scale.scale_stylesheet(qss, 1.0) == qss
    assert "font-size: 7.25pt" in ui_scale.scale_stylesheet("* { font-size: 10pt; }", 0.725)


def test_steps_and_quantize() -> None:
    grid = ui_scale.steps()
    assert grid[0] == ui_scale.MIN_SCALE and grid[-1] == 1.0
    assert all(ui_scale.quantize(s) == s for s in grid)
    assert ui_scale.quantize(0.537) == 0.525
    assert ui_scale.quantize(3.0) == 1.0 and ui_scale.quantize(0.1) == ui_scale.MIN_SCALE


def test_fit_scale_finds_the_largest_step_that_fits() -> None:
    calls = []

    def need(scale: float) -> QSize:  # not in proportion: a fixed part plus a scaled one, like the real window
        calls.append(scale)
        return QSize(round(100 + 900 * scale), round(200 + 1100 * scale))
    assert ui_scale.fit_scale(1000, 900, need) == 0.625  # 200 + 1100 * 0.625 = 887.5 fits, 0.65 = 915 does not
    assert len(calls) <= 6
    assert ui_scale.fit_scale(2000, 2000, need) == 1.0
    assert ui_scale.fit_scale(300, 300, need) == ui_scale.MIN_SCALE  # nothing fits: the smallest scale, the page scrolls


@pytest.fixture
def window(qtbot, tmp_path, monkeypatch):
    shutil.copytree(LAUNCHER / "assets", tmp_path / "assets")  # the stylesheet (resources = the root given)
    monkeypatch.setattr(controllers_page.DeviceManager, "start", lambda self: None)  # never read a pad
    from backend.controllers import devices
    monkeypatch.setattr(devices, "WINDOWS", False)  # nor XInput / joysticks / keys, which the page reads on every tick
    services = Services.create(tmp_path)
    from gui.main_window import MainWindow
    w = MainWindow(services)
    qtbot.addWidget(w)
    w.setAttribute(Qt.WA_DontShowOnScreen, True)
    (tmp_path / "input_configs").mkdir()
    w.controllers.set_input_configs(tmp_path / "input_configs")
    w.navigate(w.CONTROLLERS_PAGE)
    yield w
    w.controllers.shutdown()


def _settle(qtbot, w) -> None:
    qtbot.wait(120)
    w._fit_timer.stop()
    w._fit_ui_scale()
    qtbot.wait(30)


def test_a_small_window_draws_the_controllers_page_smaller_and_whole(qtbot, window) -> None:
    w = window
    w.resize(2560, 1400)
    w.show()
    _settle(qtbot, w)
    assert w.ui_scale == 1.0
    sidebar, brand = w.ui.sidebar.width(), w.ui.brandLabel.pixmap().height()
    title_font = w.ui.modsTitle.font().pointSizeF()

    w.resize(1280, 800)
    _settle(qtbot, w)
    assert ui_scale.MIN_SCALE < w.ui_scale < 1.0
    need = w._ui_need()
    assert need.width() <= w.ui.pages.width() and need.height() <= w.ui.pages.height()
    assert w.controllers.ui.controlsScroll.verticalScrollBar().maximum() == 0  # nothing to scroll: it all fits
    # only the Controllers page scales (user, 2026-11-28): the sidebar and the other pages keep their full size
    assert w.ui.sidebar.width() == sidebar and w.ui.brandLabel.pixmap().height() == brand
    assert w.content.styleSheet() == "" and w.ui.modsTitle.font().pointSizeF() == title_font
    assert w.ui.controllersPage.styleSheet() != ""
    small = w.ui_scale

    w.resize(1500, 950)  # a bit bigger: a bigger scale, still whole
    _settle(qtbot, w)
    assert w.ui_scale > small
    assert w.controllers.ui.controlsScroll.verticalScrollBar().maximum() == 0
    bigger = w.ui_scale

    w.navigate(1)  # another page in front: resizing the window leaves the Controllers page's scale alone
    w.resize(1280, 800)
    _settle(qtbot, w)
    assert w.ui_scale == bigger and w.ui.sidebar.width() == sidebar
    w.navigate(w.CONTROLLERS_PAGE)  # back on Controllers: fitted again at once
    assert w.ui_scale == small

    w.resize(2560, 1400)  # back to full size: exactly the sizes it started with
    _settle(qtbot, w)
    assert w.ui_scale == 1.0
    assert w.ui.sidebar.width() == sidebar and w.ui.brandLabel.pixmap().height() == brand
    assert w.ui.controllersPage.styleSheet() == ""


def test_a_tiny_window_stops_at_the_smallest_scale_and_scrolls(qtbot, window) -> None:
    w = window
    w.resize(700, 440)
    w.show()
    _settle(qtbot, w)
    assert w.ui_scale == ui_scale.MIN_SCALE
    assert w.controllers.ui.controlsScroll.verticalScrollBar().maximum() > 0
