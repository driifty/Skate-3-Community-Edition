from __future__ import annotations

import json

from console.commands import parser, run


def test_cli_parsing() -> None:
    args = parser().parse_args(["mods", "enable", "example", "--yes"])
    assert args.mods_command == "enable" and args.yes


def test_json_output(services, capsys) -> None:
    assert run(["--json", "profiles", "list"], services) == 0
    value = json.loads(capsys.readouterr().out)
    assert value["ok"] is True and value["result"][0]["id"] == "default"
