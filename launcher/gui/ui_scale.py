"""The Controllers page draws itself smaller in a small window, so it shows the same page as a full-screen one.

User, 2026-11-24: "ui looks good at scale on controller config however when its minimized to run in a window it squishes
it all can we make it properly scale itself to fit in smaller and smaller windows". 2026-11-28: "remove the autoscale thing
from every tab but the controller config": only that page scales now; the sidebar and the other pages stay full size. The
page is drawn at its full-size look (scale 1) when it has the room and never larger; a smaller page area draws it at a
smaller scale (MainWindow._fit_ui_scale picks it: the page fits with every row of boxes on one line). What scales:
the stylesheet's px / pt values (fonts, padding, radii; 1-2 px lines stay), layout margins and spacing, spacers, fixed /
minimum / maximum widget sizes, label pictures and button icons. A widget whose size code animates or sets by itself is
marked SKIP (or scales itself, as the stick preview does with scale_of).

A value the launcher's code sets again while the window is scaled is taken as the new full-size value at the next fit
(each record keeps the value given and the value this module set; a different value now means the code changed it).
"""
from __future__ import annotations

import math
import re

from PyQt5.QtCore import QSize, Qt
from PyQt5.QtGui import QPixmap
from PyQt5.QtWidgets import QAbstractButton, QFormLayout, QGridLayout, QLabel, QLayout, QWidget

MIN_SCALE = 0.5   # below this the text is too small to read: the pages scroll instead
STEP = 0.025      # scales are whole steps (fewer restyles while a window is dragged)
SKIP = "uiScaleSkip"  # widget property: neither it nor its children are touched
SCALE = "uiScale"     # property on the scaled root: the current scale (scale_of)
QWIDGETSIZE_MAX = 16777215
_RECORD = "_uiScaleRecord"
_SPACERS = "_uiScaleSpacers"
_LENGTH = re.compile(r"(?<![\w.#-])(\d+(?:\.\d+)?)(px|pt)\b")


class _Record:
    """The full-size value and the value last set (kept on the object as a Python property, never converted by Qt)."""
    __slots__ = ("base", "last", "extra")

    def __init__(self, base, last=None, extra=None):
        self.base, self.last, self.extra = base, last, extra


def quantize(scale: float) -> float:
    """Down to a whole STEP, within [MIN_SCALE, 1]."""
    scale = math.floor(scale / STEP + 1e-6) * STEP
    return round(min(1.0, max(MIN_SCALE, scale)), 4)


def steps() -> list[float]:
    """Every scale a window can take, smallest first (MIN_SCALE .. 1 in STEPs)."""
    return [round(MIN_SCALE + i * STEP, 4) for i in range(round((1.0 - MIN_SCALE) / STEP) + 1)]


def fit_scale(width: int, height: int, need_at) -> float:
    """The largest step at which need_at(scale) (a QSize that grows with the scale) fits width x height; MIN_SCALE when
    none does (the page scrolls). Sizes do not shrink in proportion (1 px lines, the style's own arrows and frames), so
    this measures instead of guessing: a binary search, need_at caches."""
    grid = steps()

    def fits(scale: float) -> bool:
        need = need_at(scale)
        return need.width() <= width and need.height() <= height
    if fits(grid[-1]):
        return grid[-1]
    lo, hi = 0, len(grid) - 1  # grid[hi] does not fit; grid[lo] fits, or is the smallest scale
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if fits(grid[mid]):
            lo = mid
        else:
            hi = mid
    return grid[lo]


def scaled(value: int, scale: float) -> int:
    """A length at `scale`: 0, negatives (Qt's "unset") and Qt's "no limit" stay."""
    if value <= 0 or value >= QWIDGETSIZE_MAX or scale == 1.0:
        return value
    return max(1, round(value * scale))


def scaled_size(size: QSize, scale: float) -> QSize:
    return QSize(scaled(size.width(), scale), scaled(size.height(), scale))


def scale_stylesheet(qss: str, scale: float) -> str:
    """The stylesheet at `scale`: every px / pt length scaled; 1 and 2 px lengths (lines, insets) stay crisp."""
    if scale == 1.0:
        return qss

    def one(match: re.Match) -> str:
        value, unit = float(match.group(1)), match.group(2)
        if unit == "pt":
            return f"{max(4.0, round(value * scale * 4) / 4):g}pt"
        if value <= 2:
            return match.group(0)
        return f"{max(1, round(value * scale))}px"
    return _LENGTH.sub(one, qss)


def scale_of(widget: QWidget | None) -> float:
    """The scale a widget is drawn at (1 outside a scaled window)."""
    while widget is not None:
        value = widget.property(SCALE)
        if value is not None:
            return float(value)
        widget = widget.parentWidget()
    return 1.0


def _rebase(obj, current, key: str = _RECORD) -> _Record:
    """The object's record; a value changed by other code since the last scale becomes the new full-size value."""
    record = obj.property(key)
    if not isinstance(record, _Record) or record.last != current:
        record = _Record(current, current)
        obj.setProperty(key, record)
    return record


class WindowScaler:
    """Draws `root` and its children at a scale (apply). The root's own minimum size is left to the caller."""

    def __init__(self, root: QWidget, stylesheet: str):
        self.root, self.stylesheet, self.scale = root, stylesheet, 1.0

    def apply(self, scale: float) -> None:
        self.scale = scale
        self.root.setProperty(SCALE, scale)
        # the root's own sheet wins over the window's (Qt: the nearer sheet wins), so the window's dialogs keep full size
        self.root.setStyleSheet(scale_stylesheet(self.stylesheet, scale) if scale != 1.0 else "")
        window = self.root.window()
        skipped = [w for w in self.root.findChildren(QWidget) if w.property(SKIP)]

        def wanted(w: QWidget) -> bool:
            return w.window() is window and not any(s is w or s.isAncestorOf(w) for s in skipped)
        for w in self.root.findChildren(QWidget):
            if wanted(w):
                self._widget(w, scale)
        for layout in self.root.findChildren(QLayout):  # the root's own layout too (a child of the root)
            owner = layout.parentWidget()
            if owner is self.root or (owner is not None and wanted(owner)):
                self._layout(layout, scale)

    # ---------------------------------------------------------------------------------------------------- widgets
    def _widget(self, w: QWidget, scale: float) -> None:
        current = (w.minimumSize(), w.maximumSize())
        if not (current[0] == QSize(0, 0) and current[1] == QSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX)) or w.property(_RECORD) is not None:
            record = _rebase(w, current)
            low, high = scaled_size(record.base[0], scale), scaled_size(record.base[1], scale)
            if (low, high) != current:
                w.setMinimumSize(low)
                w.setMaximumSize(high)
            record.last = (w.minimumSize(), w.maximumSize())
        if isinstance(w, QLabel):
            self._picture(w, scale)
        elif isinstance(w, QAbstractButton) and not w.icon().isNull():
            record = _rebase(w, w.iconSize(), "_uiScaleIcon")
            w.setIconSize(scaled_size(record.base, scale))
            record.last = w.iconSize()

    @staticmethod
    def _picture(label: QLabel, scale: float) -> None:
        picture = label.pixmap()
        if picture is None or picture.isNull():
            return
        record = label.property("_uiScalePicture")
        if not isinstance(record, _Record) or record.last != picture.cacheKey():
            record = _Record(QPixmap(picture), picture.cacheKey())
            label.setProperty("_uiScalePicture", record)
        base: QPixmap = record.base
        shown = base if scale == 1.0 else base.scaled(scaled_size(base.size(), scale), Qt.KeepAspectRatio, Qt.SmoothTransformation)
        label.setPixmap(shown)
        record.last = label.pixmap().cacheKey()

    # ---------------------------------------------------------------------------------------------------- layouts
    def _layout(self, layout: QLayout, scale: float) -> None:
        m = layout.contentsMargins()
        grid = isinstance(layout, (QGridLayout, QFormLayout))
        spacing = (layout.horizontalSpacing(), layout.verticalSpacing()) if grid else (layout.spacing(),)
        record = _rebase(layout, ((m.left(), m.top(), m.right(), m.bottom()), spacing))
        margins, spacing = record.base
        layout.setContentsMargins(*(scaled(v, scale) for v in margins))
        if grid:
            layout.setHorizontalSpacing(scaled(spacing[0], scale))
            layout.setVerticalSpacing(scaled(spacing[1], scale))
        else:
            layout.setSpacing(scaled(spacing[0], scale))
        m = layout.contentsMargins()
        now = (layout.horizontalSpacing(), layout.verticalSpacing()) if grid else (layout.spacing(),)
        record.last = ((m.left(), m.top(), m.right(), m.bottom()), now)
        self._spacers(layout, scale)

    @staticmethod
    def _spacers(layout: QLayout, scale: float) -> None:
        record = layout.property(_SPACERS)
        if not isinstance(record, _Record):
            record = _Record({})
            layout.setProperty(_SPACERS, record)
        changed = False
        for i in range(layout.count()):
            spacer = layout.itemAt(i).spacerItem()
            if spacer is None:
                continue
            hint = spacer.sizeHint()
            current = (hint.width(), hint.height())
            base, last = record.base.get(i, (current, current))
            if last != current:
                base = current
            size = (scaled(base[0], scale), scaled(base[1], scale))
            if size != current:
                policy = spacer.sizePolicy()
                spacer.changeSize(size[0], size[1], policy.horizontalPolicy(), policy.verticalPolicy())
                changed = True
            record.base[i] = (base, size)
        if changed:
            layout.invalidate()
