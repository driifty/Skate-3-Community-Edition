"""The Export Assets page (developer mode, Settings > Developer): an Edit Skater item's model, by its alias or its item code, written
out by the game as a .glb or an .obj (backend/asset_export.py)."""
from __future__ import annotations

from pathlib import Path
from typing import Callable

from PyQt5.QtCore import QProcess, QTimer, QUrl
from PyQt5.QtGui import QDesktopServices
from PyQt5.QtWidgets import QComboBox, QFileDialog, QHBoxLayout, QLabel, QPushButton, QVBoxLayout, QWidget

from backend import asset_export as ae
from backend.cosmetics import MODEL_ALIASES
from backend.errors import LauncherError
from .widgets import SettingsCard, section_title, setting_row


class ExportAssetsPage(QWidget):
    def __init__(self, executable: Callable[[], str], work: Path):
        super().__init__()
        self.executable = executable; self.work = work; self.process: QProcess | None = None; self.run: ae.ExportRun | None = None
        self.timed_out = False
        self.last_folder = Path.home() / "Desktop" if (Path.home() / "Desktop").is_dir() else Path.home()
        layout = QVBoxLayout(self); layout.setContentsMargins(24, 20, 24, 20); layout.setSpacing(8)
        title = QLabel("Export Assets"); title.setStyleSheet("font-size: 22px; font-weight: 700;")
        about = QLabel("Writes an Edit Skater item's model out of your game data, for Blender and the like: the part as it is worn, "
                       "its texture with it.")
        about.setWordWrap(True); about.setObjectName("settingDescription")
        layout.addWidget(title); layout.addWidget(about); layout.addSpacing(8)

        self.item_box = QComboBox(); self.item_box.setEditable(True); self.item_box.setInsertPolicy(QComboBox.NoInsert)
        for alias in ae.aliases():
            self.item_box.addItem(alias); self.item_box.setItemData(self.item_box.count() - 1, MODEL_ALIASES[alias], 3)  # 3: Qt.ToolTipRole
        self.item_box.setCurrentIndex(-1); self.item_box.setEditText("")
        self.item_box.lineEdit().setPlaceholderText("skateboard, cigarette, backpack ...  or  0x534db85e61ad51b2:0x000023f003e38817")
        self.item_box.setMaximumWidth(760)
        self.format_box = QComboBox()
        for key, text in ae.FORMATS.items(): self.format_box.addItem(text, key)
        self.export_button = QPushButton("Export…"); self.export_button.clicked.connect(self.export)
        self.open_button = QPushButton("Open folder"); self.open_button.setVisible(False); self.open_button.clicked.connect(self.open_folder)
        self.item_box.lineEdit().returnPressed.connect(self.export)

        layout.addWidget(section_title("Item"))
        card = SettingsCard()
        card.add_row(setting_row("Alias or item code", "Pick an alias, or paste the code Edit Skater copies with Ctrl+C in developer "
                                 "mode (0x<model>:0x<variant>; the variant picks the texture). A Skate 1 / Skate 2 item needs that "
                                 "game set up.", self.item_box, below=True))
        card.add_row(setting_row("Format", "GLB keeps the texture inside the file; OBJ writes an .mtl and a .png beside it.", self.format_box))
        layout.addWidget(card); layout.addSpacing(6)
        buttons = QHBoxLayout(); buttons.addWidget(self.export_button); buttons.addWidget(self.open_button); buttons.addStretch(1)
        layout.addLayout(buttons)
        self.status = QLabel(""); self.status.setWordWrap(True); self.status.setObjectName("settingDescription")
        layout.addWidget(self.status); layout.addStretch(1)
        self.timer = QTimer(self); self.timer.setSingleShot(True); self.timer.timeout.connect(self._timed_out)

    def export(self) -> None:
        if self.process is not None: return
        fmt = self.format_box.currentData()
        try:
            item = ae.normalise_item(self.item_box.currentText())
        except LauncherError as exc:
            self.status.setText(str(exc)); return
        name = ae.file_name(item, fmt)
        filters = "GLB models (*.glb)" if fmt == "glb" else "OBJ models (*.obj)"
        path, _ = QFileDialog.getSaveFileName(self, "Export the model", str(self.last_folder / name), filters)
        if not path: return
        self.last_folder = Path(path).parent
        try:
            run = ae.export_run(Path(self.executable()), item, fmt, Path(path), self.work)
        except LauncherError as exc:
            self.status.setText(str(exc)); return
        self.run = run; self.timed_out = False; self.open_button.setVisible(False); self.export_button.setEnabled(False)
        self.status.setText(f"Exporting {item} …")
        self.process = QProcess(self); self.process.setWorkingDirectory(str(run.cwd))
        self.process.finished.connect(self._finished)
        self.process.start(run.command[0], run.command[1:])
        self.timer.start(ae.TIMEOUT_MS)

    def _finished(self, code: int, _status: object = None) -> None:
        self.timer.stop()
        run = self.run; self.process = None; self.export_button.setEnabled(True)
        if run is None: return
        ok, text = ae.read_report(run, code)
        if self.timed_out: ok, text = False, "the game took too long and was stopped."
        self.status.setText(("Exported " if ok else "Not exported: ") + text)
        self.open_button.setVisible(ok)

    def _timed_out(self) -> None:
        if self.process is not None:
            self.timed_out = True
            self.process.kill()

    def open_folder(self) -> None:
        if self.run is not None: QDesktopServices.openUrl(QUrl.fromLocalFile(str(self.run.out.parent)))
