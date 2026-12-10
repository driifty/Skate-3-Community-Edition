"""The Mods page's cards (user, 2026-11-28: "i think the mod cards do with some work").

Each mod is a QListWidgetItem (its id in Qt.UserRole, its on / off in the check state, as before) drawn by ModCardDelegate:
a card with the mod's picture (or a tile with its initials), a type badge, its name, a line under it and an on / off switch.
The grid shows cards that fill the row; the list shows one wide row per mod with a line of its description. A click on the
switch turns the mod on or off without opening it; a click anywhere else opens its details.
"""
from __future__ import annotations

from PyQt5.QtCore import QEvent, QPointF, QRectF, QSize, Qt
from PyQt5.QtGui import QColor, QFont, QFontMetrics, QLinearGradient, QPainter, QPainterPath, QPen, QPixmap
from PyQt5.QtWidgets import QStyle, QStyledItemDelegate, QStyleOptionViewItem

from .widgets import paint_switch

ROLE_ID = Qt.UserRole            # the mod's id; "builtin:<key>" for the game's own (config.ini [mods])
ROLE_SUBTITLE = Qt.UserRole + 1  # the line under the name
ROLE_BADGE = Qt.UserRole + 2     # BUILT IN / COSMETICS ...
ROLE_SUMMARY = Qt.UserRole + 3   # the description's first line (the list view)
ROLE_PICTURE = Qt.UserRole + 4   # QPixmap: the mod's thumb.png or its tile
ROLE_GROUP = Qt.UserRole + 5     # True: a card that stands for several mods (HUD Options): an arrow, no switch; a click opens it

BADGES = {"cosmetics_texture": "COSMETICS", "wasm": "SCRIPT"}
CARD_MIN_WIDTH = 230             # the grid fits as many cards of at least this width as the row holds
TEXT_HEIGHT = 62                 # the grid card's part under the picture
LIST_HEIGHT = 86

_BG, _BG_HOT, _EDGE, _DIM, _TEXT = QColor("#181d1f"), QColor("#1e2427"), QColor("#262d31"), QColor("#98a2aa"), QColor("#f4f5f6")
_ACCENT = QColor("#ff7400")


def badge_for(mod_type: str) -> str:
    return BADGES.get(mod_type, mod_type.replace("_", " ").upper() or "MOD")


def _shade(p: QPainter, rect, builtin: bool) -> None:
    shade = QLinearGradient(0, 0, rect.width(), rect.height())
    shade.setColorAt(0.0, QColor("#2b2119") if builtin else QColor("#222a2e"))
    shade.setColorAt(1.0, QColor("#14181a"))
    p.fillRect(rect, shade)


def picture_for(path: str, name: str) -> QPixmap:
    """An installed mod's thumb.png as its card shows it: a see-through picture (a cut-out item) over the dark shade, and a
    missing or placeholder one (1 x 1, as the examples ship) as the initials tile."""
    picture = QPixmap(path) if path else QPixmap()
    if picture.isNull() or min(picture.width(), picture.height()) < 16:
        return tile(name, False)
    if not picture.hasAlphaChannel():
        return picture
    shown = QPixmap(picture.size())
    p = QPainter(shown)
    _shade(p, shown.rect(), False)
    p.drawPixmap(0, 0, picture)
    p.end()
    return shown


def tile(name: str, builtin: bool, size: QSize = QSize(480, 270)) -> QPixmap:
    """The picture of a mod without one: a dark tile with the name's initials (orange for the game's own mods)."""
    picture = QPixmap(size)
    picture.fill(Qt.transparent)
    p = QPainter(picture)
    p.setRenderHint(QPainter.Antialiasing, True)
    p.setRenderHint(QPainter.TextAntialiasing, True)
    _shade(p, picture.rect(), builtin)
    words = [w for w in name.replace("+", " ").replace("-", " ").split() if w[:1].isalnum()]
    initials = "".join(w[0] for w in words[:2]).upper() or "?"
    font = QFont("Segoe UI")
    font.setPixelSize(round(size.height() * 0.38))
    font.setWeight(QFont.Black)
    p.setFont(font)
    p.setPen(_ACCENT if builtin else QColor("#c6cdd2"))
    p.drawText(picture.rect(), Qt.AlignCenter, initials)
    p.end()
    return picture


class ModCardDelegate(QStyledItemDelegate):
    def __init__(self, view):
        super().__init__(view)
        self.view = view
        self.mode = "grid"
        self.cell = QSize(CARD_MIN_WIDTH, 200)
        self._scaled: dict = {}

    # ------------------------------------------------------------------------------------------------ geometry
    def set_layout(self, mode: str, cell: QSize) -> bool:
        """Grid or list, and the size of one cell; True when that changed."""
        if mode == self.mode and cell == self.cell:
            return False
        self.mode, self.cell = mode, cell
        self._scaled.clear()
        return True

    def sizeHint(self, option: QStyleOptionViewItem, index) -> QSize:  # noqa: N802 (Qt)
        return self.cell

    @staticmethod
    def _card(option: QStyleOptionViewItem) -> QRectF:
        return QRectF(option.rect).adjusted(6, 6, -6, -6)

    def _picture_rect(self, card: QRectF) -> QRectF:
        if self.mode == "grid":
            return QRectF(card.left(), card.top(), card.width(), card.height() - TEXT_HEIGHT)
        h = card.height() - 16
        return QRectF(card.left() + 8, card.top() + 8, round(h * 16 / 9), h)

    def switch_rect(self, card: QRectF) -> QRectF:
        if self.mode == "grid":
            top = card.bottom() - TEXT_HEIGHT
            return QRectF(card.right() - 14 - 40, top + (TEXT_HEIGHT - 22) / 2, 40, 22)
        return QRectF(card.right() - 18 - 40, card.center().y() - 11, 40, 22)

    # ------------------------------------------------------------------------------------------------ drawing
    def _fill(self, picture: QPixmap, size: QSize) -> QPixmap:
        """The picture cropped to fill `size` (cached: the grid draws many of the same size)."""
        key = (picture.cacheKey(), size.width(), size.height())
        found = self._scaled.get(key)
        if found is None:
            scaled = picture.scaled(size, Qt.KeepAspectRatioByExpanding, Qt.SmoothTransformation)
            x, y = (scaled.width() - size.width()) // 2, (scaled.height() - size.height()) // 2
            found = scaled.copy(x, y, size.width(), size.height())
            if len(self._scaled) > 256:
                self._scaled.clear()
            self._scaled[key] = found
        return found

    def paint(self, p: QPainter, option: QStyleOptionViewItem, index) -> None:
        p.save()
        p.setRenderHint(QPainter.Antialiasing, True)
        p.setRenderHint(QPainter.SmoothPixmapTransform, True)
        card = self._card(option)
        selected = bool(option.state & QStyle.State_Selected)
        hot = bool(option.state & QStyle.State_MouseOver)
        on = index.data(Qt.CheckStateRole) == Qt.Checked
        shape = QPainterPath()
        shape.addRoundedRect(card, 8, 8)
        p.fillPath(shape, _BG_HOT if hot else _BG)

        # the picture: rounded with the card (grid) or on its own (list); dimmed while the mod is off
        frame = self._picture_rect(card)
        clip = QPainterPath()
        if self.mode == "grid":
            clip.addRoundedRect(card, 8, 8)
            clip = clip.intersected(_rect_path(frame))
        else:
            clip.addRoundedRect(frame, 6, 6)
        picture = index.data(ROLE_PICTURE)
        p.save()
        p.setClipPath(clip)
        if isinstance(picture, QPixmap) and not picture.isNull():
            p.drawPixmap(frame.topLeft(), self._fill(picture, frame.size().toSize()))
        if not on:
            p.fillRect(frame, QColor(16, 19, 21, 150))
        p.restore()

        # the badge
        badge = index.data(ROLE_BADGE) or ""
        small = QFont(option.font)
        small.setPointSizeF(max(6.5, option.font.pointSizeF() - 2.5))
        small.setWeight(QFont.Bold)
        small.setLetterSpacing(QFont.AbsoluteSpacing, 0.6)
        if badge:
            fm = QFontMetrics(small)
            w, h = fm.horizontalAdvance(badge) + 14, fm.height() + 4
            if self.mode == "grid":
                pill = QRectF(frame.left() + 8, frame.top() + 8, w, h)
            else:
                pill = QRectF(self.switch_rect(card).left() - 16 - w, card.center().y() - h / 2, w, h)
            p.setPen(Qt.NoPen)
            p.setBrush(QColor(16, 19, 21, 215) if self.mode == "grid" else QColor("#242a2d"))
            p.drawRoundedRect(pill, h / 2, h / 2)
            p.setFont(small)
            p.setPen(_ACCENT if badge == "BUILT IN" else QColor("#c6cdd2"))
            p.drawText(pill, Qt.AlignCenter, badge)
            badge_left = pill.left()
        else:
            badge_left = self.switch_rect(card).left()

        # the words
        switch = self.switch_rect(card)
        title_font = QFont(option.font)
        title_font.setPointSizeF(option.font.pointSizeF() + 0.5)
        title_font.setWeight(QFont.Bold)
        sub_font = QFont(option.font)
        sub_font.setPointSizeF(max(7.0, option.font.pointSizeF() - 1))
        tfm, sfm = QFontMetrics(title_font), QFontMetrics(sub_font)
        title = index.data(Qt.DisplayRole) or ""
        subtitle = index.data(ROLE_SUBTITLE) or ""
        if self.mode == "grid":
            left = card.left() + 14
            right = switch.left() - 12
            block = tfm.height() + 2 + sfm.height()
            top = card.bottom() - TEXT_HEIGHT + (TEXT_HEIGHT - block) / 2
            lines = [(title_font, tfm, _TEXT, title, top), (sub_font, sfm, _DIM, subtitle, top + tfm.height() + 2)]
        else:
            left = frame.right() + 16
            right = badge_left - 16
            summary = index.data(ROLE_SUMMARY) or ""
            block = tfm.height() + 2 + sfm.height() + (2 + sfm.height() if summary else 0)
            top = card.center().y() - block / 2
            lines = [(title_font, tfm, _TEXT, title, top), (sub_font, sfm, _DIM, subtitle, top + tfm.height() + 2)]
            if summary:
                lines.append((sub_font, sfm, QColor("#7d878e"), summary, top + tfm.height() + 4 + sfm.height()))
        width = max(10, int(right - left))
        for font, fm, colour, text, y in lines:
            p.setFont(font)
            p.setPen(colour)
            p.drawText(QRectF(left, y, width, fm.height()), Qt.AlignLeft | Qt.AlignVCenter, fm.elidedText(text, Qt.ElideRight, width))

        if index.data(ROLE_GROUP):  # a group card: an arrow where the switch goes (its mods' switches are in its details)
            p.setPen(QPen(_ACCENT if hot or selected else _DIM, 2.2, Qt.SolidLine, Qt.RoundCap, Qt.RoundJoin))
            c = switch.center()
            p.drawPolyline(QPointF(c.x() - 3, c.y() - 7), QPointF(c.x() + 4, c.y()), QPointF(c.x() - 3, c.y() + 7))
        else:
            paint_switch(p, switch, on, True, hot)

        p.setBrush(Qt.NoBrush)
        p.setPen(QPen(_ACCENT, 1.6) if selected else QPen(_EDGE, 1))
        p.drawPath(shape)
        p.restore()

    # ------------------------------------------------------------------------------------------------ the switch
    def editorEvent(self, event: QEvent, model, option: QStyleOptionViewItem, index) -> bool:  # noqa: N802 (Qt)
        if index.data(ROLE_GROUP):
            return False  # no switch: a click anywhere opens the card
        kind = event.type()
        if kind in (QEvent.MouseButtonPress, QEvent.MouseButtonRelease, QEvent.MouseButtonDblClick):
            if not self.switch_rect(self._card(option)).adjusted(-6, -6, 6, 6).contains(QPointF(event.pos())):
                return False
            if kind == QEvent.MouseButtonRelease and event.button() == Qt.LeftButton:
                self._flip(model, index)
            return True  # a press on the switch neither selects the card nor opens it
        if kind == QEvent.KeyPress and event.key() in (Qt.Key_Space, Qt.Key_Select):
            self._flip(model, index)
            return True
        return False

    @staticmethod
    def _flip(model, index) -> None:
        on = index.data(Qt.CheckStateRole) == Qt.Checked
        model.setData(index, Qt.Unchecked if on else Qt.Checked, Qt.CheckStateRole)


def _rect_path(rect: QRectF) -> QPainterPath:
    path = QPainterPath()
    path.addRect(rect)
    return path
