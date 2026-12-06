"""The launcher's Discord status (backend/discord_presence.py): "In the launcher" while the game is closed, nothing while it runs,
nothing with discord_status off, a ping answered, Discord's refusal or absence never an error. A fake Discord pipe: the real one is
never opened here."""
from __future__ import annotations

import json
import struct

from backend import discord_presence as dp


class FakeDiscord:
    """One connection to a pretend Discord: answers the handshake with READY and SET_ACTIVITY with its own reply."""

    def __init__(self, refuse: bool = False):
        self.sent: list[tuple[int, dict]] = []
        self.inbox = b""
        self.closed = False
        self.refuse = refuse

    def _push(self, opcode: int, payload: dict) -> None:
        self.inbox += dp.encode_frame(opcode, payload)

    def write(self, data: bytes) -> None:
        if self.closed:
            raise OSError("closed")
        opcode, length = struct.unpack("<II", data[:8])
        payload = json.loads(data[8:8 + length])
        self.sent.append((opcode, payload))
        if opcode == dp.OP_HANDSHAKE:
            self._push(dp.OP_FRAME, {"cmd": "DISPATCH", "evt": "READY", "data": {"v": 1}})
        elif opcode == dp.OP_FRAME and payload.get("cmd") == "SET_ACTIVITY":
            reply = {"cmd": "SET_ACTIVITY", "evt": "ERROR", "data": {"message": "no"}} if self.refuse else {"cmd": "SET_ACTIVITY", "evt": None}
            self._push(dp.OP_FRAME, dict(reply, nonce=payload["nonce"]))

    def read(self, size: int) -> bytes:
        if len(self.inbox) < size:
            raise OSError("nothing to read")
        out, self.inbox = self.inbox[:size], self.inbox[size:]
        return out

    def available(self) -> int:
        if self.closed:
            raise OSError("gone")
        return len(self.inbox)

    def close(self) -> None:
        self.closed = True


def make(enabled: bool = True, build: str = "519203", discord: list | None = None, refuse: bool = False):
    pipes: list[FakeDiscord] = [] if discord is None else discord
    state = {"enabled": enabled}

    def connect():
        if discord is not None and not discord:
            return None  # Discord is not running
        pipe = FakeDiscord(refuse)
        pipes.append(pipe)
        return pipe

    presence = dp.DiscordPresence(lambda: state["enabled"], lambda: build, connect=connect, clock=lambda: 1700000000.0)
    return presence, pipes, state


def activities(pipe: FakeDiscord) -> list:
    return [p["args"]["activity"] for op, p in pipe.sent if op == dp.OP_FRAME and p.get("cmd") == "SET_ACTIVITY"]


def test_the_activity_says_in_the_launcher_with_the_community_icon() -> None:
    a = dp.launcher_activity("519203", 1700000000)
    assert a["details"] == "In the launcher" and a["state"] == "Playtest build 519203"
    assert a["assets"] == {"large_image": "com_icon", "large_text": "Skate 3 Community Edition"}
    assert a["timestamps"] == {"start": 1700000000} and a["buttons"][0]["url"] == dp.PLAYTEST_URL
    assert len(dp.PLAYTEST_LABEL) <= 32
    dev = dp.launcher_activity("", 5)
    assert "state" not in dev and "buttons" not in dev


def test_shown_while_the_game_is_closed_and_cleared_while_it_runs() -> None:
    presence, pipes, _ = make()
    presence.step()
    assert presence.shown and len(pipes) == 1
    handshake = pipes[0].sent[0]
    assert handshake == (dp.OP_HANDSHAKE, {"v": 1, "client_id": dp.APPLICATION_ID})
    assert activities(pipes[0])[0]["details"] == "In the launcher"
    presence.set_game_running(True)
    presence.step()
    assert not presence.shown and pipes[0].closed and pipes[0].sent[-1][0] == dp.OP_CLOSE  # the game's own status takes over
    presence.step()
    assert len(pipes) == 1  # no reconnect while the game runs
    presence.set_game_running(False)
    presence.step()
    assert presence.shown and len(pipes) == 2 and activities(pipes[1])[0]["details"] == "In the launcher"


def test_discord_status_off_shows_nothing() -> None:
    presence, pipes, state = make(enabled=False)
    presence.step()
    assert not presence.shown and not pipes
    state["enabled"] = True
    presence.refresh()
    presence.step()
    assert presence.shown and len(pipes) == 1
    state["enabled"] = False
    presence.refresh()
    presence.step()
    assert not presence.shown and pipes[0].closed


def test_no_discord_running_and_a_refusal_are_not_errors() -> None:
    presence, pipes, _ = make(discord=[])
    presence.step()
    assert not presence.shown
    refused, pipes, _ = make(refuse=True)
    refused.step()
    assert not refused.shown and pipes[0].closed


def test_a_ping_is_answered_and_a_broken_pipe_reconnects() -> None:
    presence, pipes, _ = make()
    presence.step()
    pipes[0]._push(dp.OP_PING, {"x": 1})
    presence.step()
    assert pipes[0].sent[-1] == (dp.OP_PONG, {"x": 1}) and presence.shown
    pipes[0].closed = True  # Discord quit
    presence.step()
    assert not presence.shown and len(pipes) == 1  # let go; the next try connects again
    presence.step()
    assert presence.shown and len(pipes) == 2  # Discord back
