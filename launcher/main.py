from __future__ import annotations

import hashlib
import logging
import sys

from PyQt5.QtCore import QLockFile
from PyQt5.QtGui import QIcon
from PyQt5.QtNetwork import QLocalServer, QLocalSocket
from PyQt5.QtWidgets import QApplication

from backend.services import Services
from gui.theme import configure_application_theme


def main() -> int:
    services = Services.create()
    if sys.platform == "win32":
        try:
            import ctypes

            ctypes.windll.shell32.SetCurrentProcessExplicitAppUserModelID("Skate3CommunityEdition.Launcher")
        except (AttributeError, OSError):
            pass
    app = QApplication(sys.argv); app.setApplicationName("Skate 3 Community Edition"); app.setQuitOnLastWindowClosed(False)
    configure_application_theme(app, services.paths.resources)
    app.setWindowIcon(QIcon(str(services.paths.resources / "assets" / "branding" / "logo_orange.png")))
    lock_path = services.paths.data / "gui-instance.lock"
    lock = QLockFile(str(lock_path)); lock.setStaleLockTime(10_000)
    server_name = "Skate3CommunityEdition-" + hashlib.sha1(str(services.paths.root).encode("utf-8")).hexdigest()[:12]
    if not lock.tryLock(100):
        socket = QLocalSocket(); socket.connectToServer(server_name)
        if socket.waitForConnected(500):
            socket.write(b"show"); socket.flush(); socket.waitForBytesWritten(500); return 0
        lock.removeStaleLockFile()
        if not lock.tryLock(100):
            try: lock_path.unlink(missing_ok=True)
            except OSError: return 1
            if not lock.tryLock(100): return 1
    from gui.main_window import MainWindow
    from gui.setup_wizard import SetupWizard
    window = MainWindow(services)
    QLocalServer.removeServer(server_name)
    server = QLocalServer(window); server.listen(server_name)
    def activate_existing() -> None:
        connection = server.nextPendingConnection()
        if connection:
            connection.waitForReadyRead(50); connection.readAll(); window.show_and_raise(); connection.disconnectFromServer()
    server.newConnection.connect(activate_existing)
    if not services.settings.load()["setup_complete"]:
        wizard = SetupWizard(services, window)
        if not wizard.exec_(): return 0
        window.refresh()
    window.show()
    try: return app.exec_()
    except Exception: logging.exception("Unhandled GUI failure"); return 1


if __name__ == "__main__":
    try: code = main()
    except Exception:
        logging.exception("Fatal launcher startup failure"); raise
    raise SystemExit(code)
