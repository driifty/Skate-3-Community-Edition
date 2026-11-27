"""Settings > Game: the game's config.ini as switches, numbers, choices and text (backend/game_settings.py).

Every change is written to the file at once (only that value's line changes). The game reads the file when it starts; the
Mods switches also from its own pause menu while it runs. The file is watched, so a change the game makes (F5, the
brightness keys, its Mods menu) shows here too.
"""
from __future__ import annotations

import re
from pathlib import Path

from PyQt5.QtCore import QFileSystemWatcher, Qt, QTimer
from PyQt5.QtWidgets import (QCheckBox, QComboBox, QDoubleSpinBox, QFileDialog, QGridLayout, QGroupBox, QHBoxLayout, QLabel,
                             QLineEdit, QPushButton, QScrollArea, QSpinBox, QVBoxLayout, QWidget)

from backend.game_settings import GameSettings, Setting


# Settings that hold a path: buttons beside the text pick it (user, 2026-11-24: "have a button let you pick by file ... for
# the skate 2 iso along side just the path input"). key -> (button text, "file" or "folder", file filter).
PATH_PICKERS: dict[str, list[tuple[str, str, str]]] = {
    "skate2_data": [("ISO...", "file", "Skate 2 disc image (*.iso);;All files (*)"), ("Folder...", "folder", "")],
    "blender": [("Browse...", "file", "Blender (blender.exe);;Programs (*.exe)")],
    # user, 2026-11-26: "in the launcher we need a way to link skater xl map folder"
    "skaterxl_maps": [("Folder...", "folder", "")],
    "ps3_files": [("Folder...", "folder", "")],
}


# Keys of older builds' config.ini that have no switch any more: every game goes online when the player picks something online.
HIDDEN_KEYS = {"online"}


def _title_and_text(setting: Setting) -> tuple[str, str]:
    """'Online speed (on / off): the game runs ...' -> ('Online speed', 'the game runs ...')."""
    d = setting.description
    m = re.match(r"^((?:[^:(.]|\.(?=\S)){2,48}?)\s*(?:\([^)]{0,40}\))?\s*:\s+(.*)$", d)
    if m:
        return m.group(1).strip(), m.group(2).strip()
    return setting.label, d


def _number(value: float, decimals: int) -> str:
    """0.50 -> '0.5', 1.00 -> '1' (as the game writes its numbers)."""
    text = f"{value:.{decimals}f}"
    return text.rstrip("0").rstrip(".") if "." in text else text


class GameSettingsPanel(QWidget):
    def __init__(self, parent: QWidget | None = None):
        super().__init__(parent)
        self.settings: GameSettings | None = None
        self.path: Path | None = None
        outer = QVBoxLayout(self)
        outer.setContentsMargins(0, 8, 0, 0)
        self.setup_button = QPushButton("Game files and setup...")
        self.setup_button.setObjectName("gameFilesButton")
        self.setup_button.setToolTip("Pick the Skate 3 / Skate 2 disc images, Title Update 3 and DLC, and set your online name.")
        self.setup_button.clicked.connect(self.open_setup)
        outer.addWidget(self.setup_button, 0, Qt.AlignLeft)
        self.note = QLabel()
        self.note.setObjectName("gameSettingsNote")
        self.note.setWordWrap(True)
        outer.addWidget(self.note)
        self.show_dev = QCheckBox("Show the testing settings (they can change or go away between builds)")
        self.show_dev.toggled.connect(lambda _: self._build())
        outer.addWidget(self.show_dev)
        self.scroll = QScrollArea()
        self.scroll.setWidgetResizable(True)
        self.scroll.setFrameShape(QScrollArea.NoFrame)
        outer.addWidget(self.scroll, 1)
        self.watcher = QFileSystemWatcher(self)
        self.watcher.fileChanged.connect(lambda _: QTimer.singleShot(150, self._reload_if_changed))
        self._own_write = False

    def open_setup(self) -> None:
        """The Game files and setup window for this config.ini's game folder; the panel reloads when it closes."""
        if self.path is None:
            return
        from backend.game_files import GameFileError
        from gui.first_launch import FirstLaunchDialog
        window = self.window()
        services = getattr(window, "services", None)
        if services is None:
            return
        try:
            FirstLaunchDialog(services, self.path.parent.parent if self.path.parent.name.lower() == "gamedata" else self.path.parent,
                              self).exec_()
        except GameFileError as exc:
            self.note.setText(str(exc))
            return
        self._reload()

    def set_file(self, path: Path | None) -> None:
        path = Path(path) if path else None
        if path == self.path and self.settings is not None:
            return
        if self.watcher.files():
            self.watcher.removePaths(self.watcher.files())
        self.path = path
        self._reload()

    def _reload(self) -> None:
        self.settings = None
        if self.path is not None and self.path.is_file():
            try:
                self.settings = GameSettings(self.path).load()
                self.watcher.addPath(str(self.path))
            except OSError as exc:
                self.note.setText(f"Cannot read {self.path}: {exc}")
        self._build()

    def _reload_if_changed(self) -> None:
        if self._own_write:
            self._own_write = False
            if self.path and str(self.path) not in self.watcher.files() and self.path.is_file():
                self.watcher.addPath(str(self.path))  # replaced on save: watch the new file
            return
        self._reload()

    def _build(self) -> None:
        body = QWidget()
        layout = QVBoxLayout(body)
        layout.setContentsMargins(0, 0, 8, 0)
        layout.setSpacing(10)
        if self.settings is None:
            self.note.setText("Choose the game on Home first: its settings are the config.ini beside skate 3.exe."
                              if self.path is None else f"No config.ini at {self.path} yet: start the game once to make it.")
            self.show_dev.setVisible(False)
        else:
            self.note.setText(f"{self.path}  -  saved as you change it; the game reads it when it starts.")
            self.show_dev.setVisible(any(s.developer for s in self.settings.sections))
            for section in self.settings.sections:
                if section.developer and not self.show_dev.isChecked():
                    continue
                box = QGroupBox(section.title)
                grid = QGridLayout(box)
                grid.setColumnStretch(1, 1)
                grid.setHorizontalSpacing(14)
                grid.setVerticalSpacing(4)
                row = 0
                if section.description and section.name:
                    intro = QLabel(section.description)
                    intro.setObjectName("settingDescription")
                    intro.setWordWrap(True)
                    grid.addWidget(intro, row, 0, 1, 2)
                    row += 1
                for setting in section.settings:
                    if setting.key in HIDDEN_KEYS:
                        continue
                    title, text = _title_and_text(setting)
                    name = QLabel(title)
                    name.setObjectName("settingName")
                    name.setToolTip(setting.key)
                    grid.addWidget(name, row, 0, Qt.AlignTop)
                    grid.addWidget(self._editor(setting), row, 1, Qt.AlignLeft)
                    row += 1
                    if text:
                        description = QLabel(text)
                        description.setObjectName("settingDescription")
                        description.setWordWrap(True)
                        grid.addWidget(description, row, 0, 1, 2)
                        row += 1
                layout.addWidget(box)
        layout.addStretch(1)
        self.scroll.setWidget(body)

    def _editor(self, s: Setting) -> QWidget:
        if s.kind == "switch":
            w = QCheckBox("On")
            w.setChecked(s.value.lower() == "on")
            w.toggled.connect(lambda on, s=s: self._write(s, "on" if on else "off"))
            return w
        if s.kind == "choice":
            w = QComboBox()
            w.addItems(s.choices)
            w.setCurrentIndex(max(0, w.findText(s.value)))
            w.currentTextChanged.connect(lambda t, s=s: self._write(s, t))
            return w
        if s.kind == "number":
            negative = s.value.startswith("-")
            lo = s.minimum if s.minimum is not None else (-1000000.0 if negative else 0.0)
            hi = s.maximum if s.maximum is not None else 1000000.0
            if s.decimals:
                w = QDoubleSpinBox()
                w.setDecimals(s.decimals)
                w.setSingleStep(0.25 if s.decimals >= 2 else 0.1)
            else:
                w = QSpinBox()
                lo, hi = int(lo), int(hi)
            w.setRange(lo, hi)
            w.setValue(float(s.value) if s.decimals else int(float(s.value)))
            w.setMinimumWidth(110)
            w.setKeyboardTracking(False)
            if s.decimals:
                w.valueChanged.connect(lambda v, s=s: self._write(s, _number(v, s.decimals)))
            else:
                w.valueChanged.connect(lambda v, s=s: self._write(s, str(v)))
            return w
        w = QLineEdit(s.value)
        w.setMinimumWidth(320)
        w.editingFinished.connect(lambda w=w, s=s: self._write(s, w.text().strip()))
        pickers = PATH_PICKERS.get(s.key)
        if not pickers:
            return w
        row = QWidget()
        line = QHBoxLayout(row)
        line.setContentsMargins(0, 0, 0, 0)
        line.setSpacing(6)
        line.addWidget(w)
        for text, kind, file_filter in pickers:
            button = QPushButton(text)
            button.setObjectName(f"pick_{s.key}_{kind}")
            button.clicked.connect(lambda _=False, w=w, s=s, kind=kind, file_filter=file_filter: self._pick(w, s, kind, file_filter))
            line.addWidget(button)
        return row

    def _pick(self, edit: QLineEdit, setting: Setting, kind: str, file_filter: str) -> None:
        start = edit.text().strip() or str(self.path.parent if self.path else Path.home())
        if kind == "folder":
            chosen = QFileDialog.getExistingDirectory(self, setting.key, start)
        else:
            chosen, _ = QFileDialog.getOpenFileName(self, setting.key, start, file_filter)
        if chosen:
            chosen = str(Path(chosen))
            edit.setText(chosen)
            self._write(setting, chosen)

    def _write(self, setting: Setting, value: str) -> None:
        if self.settings is None or setting.value == value:
            return
        self.settings.set(setting.section, setting.key, value)
        try:
            self._own_write = True
            self.settings.save()
            self.note.setText(f"Saved {setting.key} = {value or '(empty)'}. The game reads it when it starts.")
        except OSError as exc:
            self._own_write = False
            self.note.setText(f"Could not save {self.path}: {exc}")
