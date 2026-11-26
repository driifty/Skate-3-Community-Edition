from __future__ import annotations

import argparse
import json
from pathlib import Path
from typing import Any

from backend.errors import ConfirmationRequired, LauncherError, ValidationError
from backend.services import Services
from .output import emit, emit_error


def parser() -> argparse.ArgumentParser:
    root = argparse.ArgumentParser(prog="Skate3CommunityEditionConsole", description="Skate 3 Community Edition portable launcher")
    root.add_argument("--json", action="store_true", dest="json_mode", help="machine-readable JSON output")
    root.add_argument("--verbose", action="store_true")
    sub = root.add_subparsers(dest="command", required=True)
    launch = sub.add_parser("launch"); launch.add_argument("--profile"); launch.add_argument("--args")
    sub.add_parser("verify")
    mods = sub.add_parser("mods").add_subparsers(dest="mods_command", required=True)
    mods.add_parser("list")
    info = mods.add_parser("info"); info.add_argument("id")
    install = mods.add_parser("install"); install.add_argument("package", type=Path); install.add_argument("--yes", action="store_true")
    remove = mods.add_parser("remove"); remove.add_argument("id"); remove.add_argument("--yes", action="store_true")
    for action in ("enable", "disable"):
        item = mods.add_parser(action); item.add_argument("id"); item.add_argument("--profile"); item.add_argument("--yes", action="store_true")
    profiles = sub.add_parser("profiles").add_subparsers(dest="profiles_command", required=True)
    profiles.add_parser("list")
    create = profiles.add_parser("create"); create.add_argument("name")
    rename = profiles.add_parser("rename"); rename.add_argument("id"); rename.add_argument("name")
    duplicate = profiles.add_parser("duplicate"); duplicate.add_argument("id"); duplicate.add_argument("name")
    delete = profiles.add_parser("delete"); delete.add_argument("id")
    select = profiles.add_parser("select"); select.add_argument("id")
    imp = profiles.add_parser("import"); imp.add_argument("path", type=Path)
    exp = profiles.add_parser("export"); exp.add_argument("id"); exp.add_argument("path", type=Path)
    config = sub.add_parser("config").add_subparsers(dest="config_command", required=True)
    config.add_parser("list")
    get = config.add_parser("get"); get.add_argument("key")
    set_cmd = config.add_parser("set"); set_cmd.add_argument("key"); set_cmd.add_argument("value")
    activity = sub.add_parser("activity"); activity.add_argument("action", choices=["list"], default="list", nargs="?"); activity.add_argument("--limit", type=int, default=20)
    logs = sub.add_parser("logs"); logs.add_argument("--follow", action="store_true")
    sub.add_parser("console")
    sub.add_parser("snapshot").add_argument("--profile")
    return root


def _coerce(value: str) -> Any:
    try:
        return json.loads(value)
    except json.JSONDecodeError:
        return value


def dispatch(args: argparse.Namespace, services: Services) -> Any:
    if args.command == "verify": return services.launcher.verify()
    if args.command == "launch":
        if args.profile: services.profiles.get(args.profile)
        process = services.launcher.launch(args.args, profile_id=args.profile)
        return {"pid": process.pid, "profile": args.profile or services.settings.get("active_profile")}
    if args.command == "mods":
        if args.mods_command == "list": return list(services.mods.list().values())
        if args.mods_command == "info": return services.mods.get(args.id)
        if args.mods_command == "install": return services.mods.install_path(args.package, replace=args.yes)  # an .sce / .zip or a mod folder
        if args.mods_command == "remove": services.mods.remove(args.id, confirmed=args.yes); return f"Removed {args.id}"
        profile_id = args.profile or services.settings.get("active_profile")
        return services.mods.set_enabled(args.id, profile_id, args.mods_command == "enable", confirmed=args.yes)
    if args.command == "profiles":
        action = args.profiles_command
        if action == "list": return services.profiles.list()
        if action == "create": return services.profiles.create(args.name)
        if action == "rename": return services.profiles.rename(args.id, args.name)
        if action == "duplicate": return services.profiles.duplicate(args.id, args.name)
        if action == "delete": services.profiles.delete(args.id); return f"Deleted {args.id}"
        if action == "select": return services.profiles.select(args.id)
        if action == "import": return services.profiles.import_profile(args.path)
        if action == "export": services.profiles.export_profile(args.id, args.path); return str(args.path)
    if args.command == "config":
        if args.config_command == "list": return services.settings.load()
        if args.config_command == "get": return services.settings.get(args.key)
        services.settings.set(args.key, _coerce(args.value)); return services.settings.get(args.key)
    if args.command == "activity": return services.activity.list(args.limit)
    if args.command == "logs":
        path = services.paths.logs / "launcher.log"
        if not path.exists(): return "No log file yet."
        if args.follow:
            with path.open("r", encoding="utf-8", errors="replace") as stream:
                stream.seek(0, 2)
                try:
                    while True:
                        line = stream.readline()
                        if line: print(line, end="")
                except KeyboardInterrupt: return ""
        return path.read_text(encoding="utf-8", errors="replace")
    if args.command == "snapshot": return services.launch_snapshot(args.profile)
    if args.command == "console":
        from .interactive import run_console
        return run_console(services)
    raise ValidationError("Unknown command")


def run(argv: list[str] | None = None, services: Services | None = None) -> int:
    parsed = parser().parse_args(argv)
    services = services or Services.create(verbose=parsed.verbose)
    try:
        result = dispatch(parsed, services)
        if result not in (None, ""): emit(result, parsed.json_mode)
        return 0
    except ConfirmationRequired as exc:
        emit_error(str(exc), parsed.json_mode); return 3
    except (LauncherError, ValidationError, KeyError, OSError) as exc:
        emit_error(str(exc), parsed.json_mode); return 2

