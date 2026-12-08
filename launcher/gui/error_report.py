"""Errors the launcher did not expect: logged and shown instead of closing it.

PyQt 5.5+ ends the process (qFatal) when a Python exception leaves a slot and no sys.excepthook is set, so one unexpected
error in any button, box or timer closed the whole launcher with nothing in launcher.log (user, 2026-12-08: the Cosmetic Builder
"when selecting the model the launcher always crashes for certain people, it doesnt crash for me"). With these hooks the error
goes into launcher.log with its traceback, the player gets a message, and the launcher keeps running. A crash Python cannot
catch (a native access violation) still ends it, but faulthandler writes where it happened into logs/crash.log first.
"""
from __future__ import annotations

import faulthandler
import logging
import sys
import threading
import time
from pathlib import Path
from typing import TextIO

log = logging.getLogger("launcher.errors")

CRASH_LOG_LIMIT = 1_000_000  # crash.log starts again past this size (faulthandler only appends)
_native: TextIO | None = None
_logs: Path | None = None
_showing = False
_last_shown: tuple[str, float] = ("", 0.0)


def install(logs: Path) -> None:
    """sys.excepthook / threading.excepthook (logged, shown) and faulthandler into logs/crash.log."""
    global _native, _logs
    _logs = logs
    try:
        logs.mkdir(parents=True, exist_ok=True)
        crash = logs / "crash.log"
        if crash.is_file() and crash.stat().st_size > CRASH_LOG_LIMIT:
            crash.unlink()
        _native = open(crash, "a", encoding="utf-8")
        _native.write(f"\n==== launcher started {time.strftime('%Y-%m-%d %H:%M:%S')} ====\n"); _native.flush()
        faulthandler.enable(file=_native, all_threads=True)
    except (OSError, ValueError, RuntimeError):
        _native = None
    sys.excepthook = report
    threading.excepthook = lambda args: report(args.exc_type, args.exc_value, args.exc_traceback, thread=args.thread)


def report(kind, value, traceback, thread: threading.Thread | None = None) -> None:
    """Logs the error with its traceback and, on the GUI thread, tells the player (one message at a time, the same error at most
    once every 10 s, so an error in a timer cannot pile up windows)."""
    if kind is not None and issubclass(kind, KeyboardInterrupt):
        sys.__excepthook__(kind, value, traceback); return
    where = f" (thread {thread.name})" if thread is not None and thread is not threading.main_thread() else ""
    log.error("Unexpected error%s: %s", where, value, exc_info=(kind, value, traceback))
    if thread is not None and thread is not threading.main_thread():
        return
    _show(f"{kind.__name__ if kind else 'Error'}: {value}")


def _show(text: str) -> None:
    global _showing, _last_shown
    try:
        from PyQt5.QtWidgets import QApplication, QMessageBox
    except ImportError:
        return
    app = QApplication.instance()
    if app is None or _showing or threading.current_thread() is not threading.main_thread():  # the GUI is the main thread's
        return
    now = time.monotonic()
    if _last_shown[0] == text and now - _last_shown[1] < 10.0:
        return
    _showing, _last_shown = True, (text, now)
    try:
        where = str(_logs / "launcher.log") if _logs is not None else "launcher.log"
        QMessageBox.warning(app.activeWindow(), "Something went wrong",
                            f"{text}\n\nThe launcher keeps running. The details are in {where} (send it with a bug report).")
    except Exception:  # noqa: BLE001 (the report itself must never raise)
        log.exception("Could not show the error")
    finally:
        _showing = False
