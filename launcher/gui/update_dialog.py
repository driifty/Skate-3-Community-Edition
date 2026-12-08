"""The update prompt and its progress window (backend/updater.py; MainWindow.check_updates)."""
from __future__ import annotations

from PyQt5.QtCore import QObject, Qt, pyqtSignal
from PyQt5.QtWidgets import QDialog, QHBoxLayout, QLabel, QProgressBar, QPushButton, QTextBrowser, QVBoxLayout

from backend.release_signing import strip_signature
from backend.updater import CheckResult


def _mb(size: int) -> str:
    return f"{size / 1e6:.0f} MB"


class UpdateSignals(QObject):
    progress = pyqtSignal(str, int, int)  # file, bytes done, bytes in all (from the download thread)


class UpdatePromptDialog(QDialog):
    """Update / Later / Skip this version. `choice` says which was picked ("later" when closed)."""

    def __init__(self, result: CheckResult, parent=None):
        super().__init__(parent)
        self.choice = "later"
        release, installed = result.latest, result.installed
        self.setWindowTitle("Update available"); self.setMinimumSize(560, 420)
        what = " and ".join({"launcher.exe": "the launcher", "skate 3.exe": "the game"}[name] for name in result.files)
        if result.status == "unknown":
            head = (f"{release.label()} is the latest release. This folder's build is not a GitHub release (a test build?). "
                    f"Install the release anyway?")
        else:
            now = f" You have {installed.label()}." if installed is not None and installed is not release else ""
            head = f"{release.label()} is out.{now}"
        top = QLabel(f"<b>{head}</b><br>Updates {what}: {_mb(release.download_size(result.files))} to download. "
                     f"Your settings, saves, mods and game files stay as they are.")
        top.setWordWrap(True)
        notes = QTextBrowser(); notes.setOpenExternalLinks(True)
        notes.setMarkdown(strip_signature(release.notes) or "No release notes.")
        self.update_button = QPushButton("Update"); self.update_button.setDefault(True)
        self.later_button = QPushButton("Later"); self.skip_button = QPushButton("Skip this version")
        for button, choice in ((self.update_button, "update"), (self.later_button, "later"), (self.skip_button, "skip")):
            button.clicked.connect(lambda _=False, c=choice: self._pick(c))
        buttons = QHBoxLayout(); buttons.addWidget(self.skip_button); buttons.addStretch(1)
        buttons.addWidget(self.later_button); buttons.addWidget(self.update_button)
        layout = QVBoxLayout(self); layout.addWidget(top); layout.addWidget(notes, 1); layout.addLayout(buttons)

    def _pick(self, choice: str) -> None:
        self.choice = choice
        self.accept() if choice == "update" else self.reject()


class UpdateProgressDialog(QDialog):
    """Downloading ... / Installing ...; Cancel works while downloading."""

    def __init__(self, result: CheckResult, parent=None):
        super().__init__(parent)
        self.cancelled = False
        self.setWindowTitle("Updating"); self.setMinimumWidth(440)
        self.setWindowFlag(Qt.WindowCloseButtonHint, False)
        self.label = QLabel(f"Downloading {result.latest.label()} ...")
        self.bar = QProgressBar(); self.bar.setRange(0, 0)
        self.cancel_button = QPushButton("Cancel"); self.cancel_button.clicked.connect(self.cancel)
        row = QHBoxLayout(); row.addStretch(1); row.addWidget(self.cancel_button)
        layout = QVBoxLayout(self); layout.addWidget(self.label); layout.addWidget(self.bar); layout.addLayout(row)

    def set_progress(self, name: str, done: int, total: int) -> None:
        """`name` empty: the downloads are done and checked, the files are being put in place (no Cancel any more)."""
        if not name:
            self.label.setText("Installing ..."); self.bar.setRange(0, 0); self.cancel_button.setEnabled(False)
            return
        self.label.setText(f"Downloading {name}: {done / 1e6:.0f} / {total / 1e6:.0f} MB" if total else f"Downloading {name} ...")
        if total:
            self.bar.setRange(0, 1000); self.bar.setValue(int(done * 1000 / total))

    def is_cancelled(self) -> bool:
        return self.cancelled

    def cancel(self) -> None:
        self.cancelled = True; self.cancel_button.setEnabled(False); self.label.setText("Cancelling ...")

    def reject(self) -> None:  # Esc: the same as Cancel while it runs
        self.cancel()
