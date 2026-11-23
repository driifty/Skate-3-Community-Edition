from __future__ import annotations

from pathlib import Path

from PyQt5.QtGui import QColor, QPalette
from PyQt5.QtWidgets import QFileDialog, QLabel, QLineEdit, QPushButton, QStyleFactory, QVBoxLayout, QWizard, QWizardPage

from backend.services import Services
from backend.verification import verify_executable


class SetupWizard(QWizard):
    def __init__(self, services: Services, parent: object = None):
        super().__init__(parent)
        self.services = services
        self.setWindowTitle("Skate 3 Community Edition Setup")
        fusion = QStyleFactory.create("Fusion")
        if fusion is not None:
            self.setStyle(fusion)
        self.setWizardStyle(QWizard.ClassicStyle)
        self.resize(760, 480)
        palette = self.palette()
        for role, colour in ((QPalette.Window, "#101315"), (QPalette.WindowText, "#f4f5f6"), (QPalette.Base, "#181d1f"), (QPalette.AlternateBase, "#20262a"), (QPalette.Text, "#f4f5f6"), (QPalette.Button, "#242a2d"), (QPalette.ButtonText, "#f4f5f6"), (QPalette.Highlight, "#ff7400"), (QPalette.HighlightedText, "#101315")):
            palette.setColor(role, QColor(colour))
        self.setPalette(palette); self.setAutoFillBackground(True)
        welcome = QWizardPage(); welcome.setTitle("Welcome to Community Edition")
        welcome.setSubTitle("Set up the supported Skate 3 native build and create your first SCE mod profile.")
        self.addPage(welcome)
        select = QWizardPage(); select.setTitle("Select and verify")
        layout = QVBoxLayout(select); self.path_edit = QLineEdit(); browse = QPushButton("Choose Skate 3 executable")
        browse.setObjectName("wizardSecondaryButton")
        self.result_label = QLabel("Choose skate 3.exe from a Community Edition game folder (it verifies against its sce-build.json), or the supported recomp build."); self.result_label.setWordWrap(True)
        layout.addWidget(self.path_edit); layout.addWidget(browse); layout.addWidget(self.result_label)
        browse.clicked.connect(self.choose); self.addPage(select)
        done = QWizardPage(); done.setTitle("Community Edition is ready"); done.setSubTitle("The Default SCE mod profile is ready. Finish to open the launcher."); self.addPage(done)
        for role in (QWizard.BackButton, QWizard.CancelButton):
            self.button(role).setObjectName("wizardSecondaryButton")
        for role in (QWizard.NextButton, QWizard.FinishButton):
            self.button(role).setObjectName("wizardPrimaryButton")
        stylesheet = services.paths.resources / "assets" / "styles" / "wizard.qss"
        if stylesheet.exists(): self.setStyleSheet(stylesheet.read_text(encoding="utf-8"))
        self.currentIdChanged.connect(self.check_page)

    def choose(self) -> None:
        path, _ = QFileDialog.getOpenFileName(self, "Select Skate 3 executable", "", "Executable (*.exe)")
        if path: self.path_edit.setText(path); self.check_page(self.currentId())

    def check_page(self, page_id: int) -> None:
        if page_id != 1: return
        result = verify_executable(Path(self.path_edit.text()))
        self.result_label.setText(f"Verified: {result.actual_hash}" if result.valid else (result.error or "Choose the executable."))
        self.button(QWizard.NextButton).setEnabled(result.valid)

    def accept(self) -> None:
        result = verify_executable(Path(self.path_edit.text()))
        if not result.valid: self.result_label.setText(result.error); return
        settings = self.services.settings.load(); settings["game"]["executable"] = self.path_edit.text(); settings["setup_complete"] = True
        self.services.settings.save(settings); super().accept()

