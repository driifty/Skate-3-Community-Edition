"""Hours played (user, 2026-11-29: "make the launcher track hours"): time the game ran after the launcher started it, in
`data/play_time.json` beside the activity list. GameLauncher's monitor thread credits the running game every STEP seconds
while it runs and the rest when it exits, so a launcher that is closed or killed while the game runs loses at most one step.
A game started without the launcher is not counted."""
from __future__ import annotations

from dataclasses import dataclass
from datetime import datetime, timezone
from typing import Any

from .paths import AppPaths
from .storage import mutate_json, read_json

STEP = 60.0  # seconds between credits while the game runs (a step that took far longer, the PC asleep, counts as two)


def _empty() -> dict[str, Any]:
    return {"schema_version": 1, "total_seconds": 0.0, "sessions": 0, "last_played": "", "last_session_seconds": 0.0, "profiles": {}}


@dataclass(frozen=True)
class PlayTime:
    total_seconds: float
    sessions: int
    last_played: datetime | None  # when the last session started (UTC)
    last_session_seconds: float
    profiles: dict[str, float]

    def for_profile(self, profile_id: str) -> float:
        return self.profiles.get(profile_id, 0.0)


class PlayTimeService:
    def __init__(self, paths: AppPaths):
        self.path = paths.data / "play_time.json"

    def load(self) -> PlayTime:
        data = {**_empty(), **read_json(self.path, _empty())}
        try:
            last = datetime.fromisoformat(data["last_played"]) if data["last_played"] else None
        except ValueError:
            last = None
        return PlayTime(float(data["total_seconds"]), int(data["sessions"]), last, float(data["last_session_seconds"]),
                        {str(k): float(v) for k, v in dict(data["profiles"]).items()})

    def begin(self, now: datetime | None = None) -> None:
        """A session starts: counted, and the time it started is the last played time."""
        stamp = (now or datetime.now(timezone.utc)).isoformat()

        def change(data: dict[str, Any]) -> None:
            data.update({**_empty(), **data})
            data["sessions"] = int(data["sessions"]) + 1
            data["last_played"] = stamp
            data["last_session_seconds"] = 0.0
        mutate_json(self.path, _empty(), change)

    def credit(self, profile_id: str, seconds: float) -> float:
        """Adds `seconds` the game ran to the total, the profile's time and the running session's length. Returns what was added."""
        added = max(0.0, float(seconds))
        if not added:
            return 0.0

        def change(data: dict[str, Any]) -> None:
            data.update({**_empty(), **data})
            data["total_seconds"] = float(data["total_seconds"]) + added
            data["last_session_seconds"] = float(data["last_session_seconds"]) + added
            profiles = dict(data["profiles"])
            profiles[profile_id] = float(profiles.get(profile_id, 0.0)) + added
            data["profiles"] = profiles
        mutate_json(self.path, _empty(), change)
        return added


def format_duration(seconds: float) -> str:
    """'Not played yet', '12 min', '3 h 05 min', '143 h'."""
    minutes = int(seconds // 60)
    if minutes < 1:
        return "Under a minute" if seconds > 0 else "Not played yet"
    hours, minutes = divmod(minutes, 60)
    if not hours:
        return f"{minutes} min"
    if hours >= 100:
        return f"{hours} h"
    return f"{hours} h {minutes:02d} min"


def format_last_played(when: datetime | None, now: datetime | None = None) -> str:
    """'today', 'yesterday', '3 days ago' or '28 Nov 2026', in local time."""
    if when is None:
        return ""
    local = when.astimezone()
    today = (now or datetime.now(timezone.utc)).astimezone().date()
    days = (today - local.date()).days
    if days <= 0:
        return "today"
    if days == 1:
        return "yesterday"
    if days < 7:
        return f"{days} days ago"
    return local.strftime("%d %b %Y").lstrip("0")

