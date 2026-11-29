"""Hours played (user, 2026-11-29: "make the launcher track hours"): the launcher counts the time a game it started runs, per
profile, credited while it runs (a launcher closed mid-game keeps all but the last minute), and Home shows it. Same request:
"remove the text saying the city is yours" (the Home header's kicker)."""
from __future__ import annotations

import subprocess
import threading
from datetime import datetime, timedelta, timezone
from pathlib import Path
from types import SimpleNamespace

import pytest

from backend import launcher as launcher_module
from backend.play_time import format_duration, format_last_played
from backend.runtime import RuntimePreparation
from backend.services import Services
from backend.verification import VerificationResult


def test_sessions_and_time_add_up_per_profile(services: Services) -> None:
    pt = services.play_time
    assert pt.load().total_seconds == 0 and pt.load().last_played is None
    pt.begin(); pt.credit("default", 600); pt.credit("default", 0); pt.credit("default", -5)
    pt.begin(); pt.credit("second", 120)
    played = pt.load()
    assert played.sessions == 2 and played.total_seconds == 720 and played.last_session_seconds == 120
    assert played.for_profile("default") == 600 and played.for_profile("second") == 120 and played.for_profile("nobody") == 0
    assert played.last_played is not None and datetime.now(timezone.utc) - played.last_played < timedelta(minutes=1)
    assert (services.paths.data / "play_time.json").is_file()


@pytest.mark.parametrize("seconds, text", [
    (0, "Not played yet"), (20, "Under a minute"), (60, "1 min"), (59 * 60 + 59, "59 min"), (3600, "1 h 00 min"),
    (3 * 3600 + 5 * 60, "3 h 05 min"), (143 * 3600 + 40 * 60, "143 h"),
])
def test_durations_read_as_hours_and_minutes(seconds: float, text: str) -> None:
    assert format_duration(seconds) == text


def test_last_played_reads_as_a_day() -> None:
    now = datetime(2026, 11, 29, 12, 0, tzinfo=timezone.utc).astimezone()
    assert format_last_played(None) == ""
    assert format_last_played(now - timedelta(minutes=5), now) == "today"
    assert format_last_played(now - timedelta(days=1), now) == "yesterday"
    assert format_last_played(now - timedelta(days=3), now) == "3 days ago"
    assert format_last_played(now - timedelta(days=30), now) == (now - timedelta(days=30)).strftime("%d %b %Y").lstrip("0")


class FakeGame:
    """A running game whose wait() moves a fake clock: each entry in `steps` is (seconds that pass, exit code or None)."""

    def __init__(self, clock: list[float], steps: list[tuple[float, int | None]]):
        self.clock, self.steps, self.pid, self.code = clock, list(steps), 4242, None

    def poll(self) -> int | None:
        return self.code

    def wait(self, timeout: float | None = None) -> int:
        seconds, code = self.steps.pop(0)
        self.clock[0] += seconds
        if code is None:
            raise subprocess.TimeoutExpired("skate 3.exe", timeout)
        self.code = code
        return code


def start_fake_game(services: Services, tmp_path: Path, monkeypatch, steps: list[tuple[float, int | None]]) -> threading.Event:
    exe = tmp_path / "game" / "skate 3.exe"; exe.parent.mkdir(parents=True, exist_ok=True); exe.write_bytes(b"MZ")
    game = services.launcher
    clock = [1000.0]
    monkeypatch.setattr(game, "verify", lambda: VerificationResult(str(exe), True, kind="community", build_id="1"))
    monkeypatch.setattr(game.runtime, "prepare", lambda *a: RuntimePreparation("default", (), 0, False))
    monkeypatch.setattr(launcher_module.subprocess, "Popen", lambda *a, **k: FakeGame(clock, steps))
    game.clock = lambda: clock[0]
    exited = threading.Event()
    game.launch(arguments="", on_exit=lambda code: exited.set())
    assert exited.wait(5), "the monitor thread did not finish"
    return exited


def test_a_launched_game_is_credited_while_it_runs(services: Services, tmp_path: Path, monkeypatch) -> None:
    # two minutes, then the PC asleep for an hour with the game open (counted as two steps), then 30 s more and the game quits
    start_fake_game(services, tmp_path, monkeypatch, [(60, None), (60, None), (3600, None), (30, 0)])
    played = services.play_time.load()
    assert played.sessions == 1 and played.total_seconds == 270 and played.for_profile("default") == 270
    assert played.last_session_seconds == 270
    exit_event = services.activity.list(1)[0]
    assert exit_event["message"] == "Skate 3 exited with code 0 after 4 min" and exit_event["details"] == {"played_seconds": 270}


def test_a_credit_that_cannot_be_written_is_kept_for_the_next(services: Services, tmp_path: Path, monkeypatch) -> None:
    real, calls = services.play_time.credit, []

    def flaky(profile_id: str, seconds: float) -> float:
        calls.append(seconds)
        if len(calls) == 1:
            raise PermissionError("Access is denied")  # the file was open in the window as it was swapped
        return real(profile_id, seconds)
    monkeypatch.setattr(services.play_time, "credit", flaky)
    start_fake_game(services, tmp_path, monkeypatch, [(60, None), (60, None), (10, 3)])
    assert calls == [60, 120, 10] and services.play_time.load().total_seconds == 130
    assert services.activity.list(1)[0]["message"] == "Skate 3 exited with code 3 after 2 min"


def test_play_time_that_cannot_be_kept_never_stops_a_launch(services: Services, tmp_path: Path, monkeypatch) -> None:
    def broken(*a) -> None:
        raise OSError("disk full")
    monkeypatch.setattr(services.play_time, "begin", broken)
    monkeypatch.setattr(services.play_time, "credit", broken)
    start_fake_game(services, tmp_path, monkeypatch, [(60, None), (5, 0)])
    exit_event, launch_event = services.activity.list(2)
    assert exit_event["message"] == "Skate 3 exited with code 0" and exit_event["details"] == {"played_seconds": 0}
    assert launch_event["kind"] == "game_launched"


def test_home_shows_hours_played_and_no_kicker(qtbot, services: Services, monkeypatch) -> None:
    from PyQt5.QtWidgets import QLabel
    from backend.controllers import devices
    from gui.main_window import MainWindow
    monkeypatch.setattr(devices, "WINDOWS", False)  # never the user's pads
    second = services.profiles.create("Night")
    services.play_time.begin(); services.play_time.credit("default", 2 * 3600 + 15 * 60)
    services.play_time.begin(); services.play_time.credit(second.id, 40 * 60)
    window = MainWindow(services)
    qtbot.addWidget(window)
    assert not any("CITY" in label.text().upper() for label in window.findChildren(QLabel))
    assert not hasattr(window.ui, "heroKicker")
    assert window.ui.playTimeHeading.text() == "PLAY TIME" and window.ui.playTimeLabel.text() == "2 h 55 min"
    assert window.ui.playTimeDetail.text() == "Last played today for 40 min\n2 h 15 min on Default"
    rows = [window.ui.profilesList.item(i).text() for i in range(window.ui.profilesList.count())]
    assert any(r.startswith("Default") and r.endswith("2 h 15 min played") for r in rows)
    assert any(r.startswith("Night") and r.endswith("40 min played") for r in rows)
