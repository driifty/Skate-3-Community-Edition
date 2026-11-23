from __future__ import annotations

import shlex

from prompt_toolkit import PromptSession
from prompt_toolkit.completion import WordCompleter
from prompt_toolkit.history import FileHistory

from backend.services import Services
from .commands import run

WORDS = "launch verify mods list info install remove enable disable profiles create rename duplicate delete select import export config get set activity logs snapshot help clear exit quit".split()


def run_console(services: Services) -> None:
    session = PromptSession(history=FileHistory(str(services.paths.data / "console_history.txt")), completer=WordCompleter(WORDS, ignore_case=True))
    print("Skate 3 Community Edition Console. Type help or exit.")
    while True:
        try: line = session.prompt("skate3> ").strip()
        except (EOFError, KeyboardInterrupt): break
        if not line: continue
        if line in {"exit", "quit"}: break
        if line == "clear": print("\033[2J\033[H", end=""); continue
        if line == "help":
            try: run(["--help"], services)
            except SystemExit: pass
            continue
        try: run(shlex.split(line, posix=False), services)
        except SystemExit: pass

