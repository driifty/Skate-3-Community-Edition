from __future__ import annotations

import argparse
import json
import sys
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

from backend.errors import ValidationError
from backend.mod_validator import inspect_package, validate_metadata


def validate_project(source: Path) -> None:
    if not source.is_dir(): raise ValidationError("Project directory does not exist.")
    for required in ("info.json", "thumb.png", "mod"):
        if not (source / required).exists(): raise ValidationError(f"Project is missing {required}.")
    validate_metadata(json.loads((source / "info.json").read_text(encoding="utf-8")))
    if not (source / "thumb.png").read_bytes().startswith(b"\x89PNG\r\n\x1a\n"): raise ValidationError("thumb.png is not a PNG.")


def pack(source: Path, output: Path) -> None:
    validate_project(source); output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for path in sorted(source.rglob("*")):
            if path.is_file(): archive.write(path, path.relative_to(source).as_posix())
    inspect_package(output)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Pack, validate and inspect Skate 3 Community Edition (.sce) packages")
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("pack"); p.add_argument("source", type=Path); p.add_argument("output", type=Path)
    for command in ("validate", "inspect"):
        item = sub.add_parser(command); item.add_argument("package", type=Path)
    args = parser.parse_args(argv)
    try:
        if args.command == "pack": pack(args.source, args.output); print(f"Created {args.output}")
        else:
            result = inspect_package(args.package)
            if args.command == "validate": print(f"Valid: {result.metadata.id} {result.metadata.version}")
            else:
                print(json.dumps(result.metadata.to_dict(), indent=2)); print("\nFiles:"); print("\n".join(result.files)); print("\nWarnings:"); print("\n".join(result.warnings))
        return 0
    except (ValidationError, OSError, json.JSONDecodeError) as exc:
        print(f"Error: {exc}", file=sys.stderr); return 2


if __name__ == "__main__": raise SystemExit(main())

