from __future__ import annotations

import re
from dataclasses import dataclass, field
from pathlib import Path

from .errors import ValidationError

MAX_PATCH_FILE = 1024 * 1024
MAX_WRITE = 4096


@dataclass(frozen=True)
class PatchAddress:
    module: str
    offset: int

    @property
    def key(self) -> tuple[str, int]:
        return self.module.casefold(), self.offset


@dataclass
class PatchWrite:
    address: PatchAddress
    data: bytes = b""
    line: int = 0


@dataclass
class PatchSection:
    assertions: dict[tuple[str, int], bytes] = field(default_factory=dict)
    writes: list[PatchWrite] = field(default_factory=list)


@dataclass
class PatchScript:
    enable: PatchSection = field(default_factory=PatchSection)
    disable: PatchSection = field(default_factory=PatchSection)


def _error(source: str, line: int, message: str) -> ValidationError:
    return ValidationError(f"{source}:{line}: {message}")


def _strip_comment(line: str) -> str:
    indexes = [index for marker in ("//", "#", ";") if (index := line.find(marker)) >= 0]
    return line[: min(indexes) if indexes else len(line)].strip()


def _parse_address(value: str, source: str, line: int) -> PatchAddress:
    module, separator, offset_text = value.strip().rpartition("+")
    if not separator or not re.fullmatch(r"(?:[A-Za-z0-9_.-]+\.(?:exe|dll)|\$exe|exe)", module, re.IGNORECASE):
        raise _error(source, line, "address must be module.exe+HEX, module.dll+HEX or $exe+HEX")
    offset_text = offset_text.strip()
    if offset_text.lower().startswith("0x"):
        offset_text = offset_text[2:]
    if not offset_text or not re.fullmatch(r"[0-9A-Fa-f]+", offset_text):
        raise _error(source, line, "module offset must be hexadecimal")
    return PatchAddress(module, int(offset_text, 16))


def _parse_bytes(value: str, source: str, line: int) -> bytes:
    tokens = value.replace(",", " ").split()
    if not tokens or any(not re.fullmatch(r"[0-9A-Fa-f]{2}", token) for token in tokens):
        raise _error(source, line, "byte lists require two-digit hexadecimal values")
    if len(tokens) > MAX_WRITE:
        raise _error(source, line, f"a write cannot exceed {MAX_WRITE} bytes")
    return bytes(int(token, 16) for token in tokens)


def parse_patch_text(text: str, source: str = "<patch>") -> PatchScript:
    if "\0" in text:
        raise ValidationError(f"{source}: patch text contains a NUL byte")
    script = PatchScript()
    section: PatchSection | None = None
    current: PatchWrite | None = None

    for line_number, original in enumerate(text.splitlines(), 1):
        line = _strip_comment(original)
        if not line:
            continue
        lowered = line.casefold()
        if lowered in {"[enable]", "[disable]"}:
            section = script.enable if lowered == "[enable]" else script.disable
            current = None
            continue
        if section is None:
            raise _error(source, line_number, "directives must be inside [ENABLE] or [DISABLE]")
        if lowered.startswith("assert(") and line.endswith(")"):
            inner = line[line.find("(") + 1 : -1]
            address_text, separator, bytes_text = inner.partition(",")
            if not separator:
                raise _error(source, line_number, "assert requires an address and expected bytes")
            address = _parse_address(address_text, source, line_number)
            if address.key in section.assertions:
                raise _error(source, line_number, "duplicate assertion address")
            section.assertions[address.key] = _parse_bytes(bytes_text, source, line_number)
            current = None
            continue
        if line.endswith(":"):
            address = _parse_address(line[:-1], source, line_number)
            current = PatchWrite(address, line=line_number)
            section.writes.append(current)
            continue
        if re.match(r"(?i)^db(?:\s|$)", line):
            if current is None:
                raise _error(source, line_number, "db requires a preceding module+offset label")
            data = _parse_bytes(re.sub(r"(?i)^db\s*", "", line), source, line_number)
            if len(current.data) + len(data) > MAX_WRITE:
                raise _error(source, line_number, f"a write cannot exceed {MAX_WRITE} bytes")
            current.data += data
            continue
        raise _error(source, line_number, "unsupported directive; only assert, address labels and db are allowed")

    _validate_script(script, source)
    return script


def _validate_script(script: PatchScript, source: str) -> None:
    if not script.enable.writes:
        raise ValidationError(f"{source}: [ENABLE] must contain at least one write")
    if script.disable.assertions:
        raise ValidationError(f"{source}: assert is only allowed in [ENABLE]")
    enable = {write.address.key: write for write in script.enable.writes}
    disable = {write.address.key: write for write in script.disable.writes}
    if len(enable) != len(script.enable.writes) or len(disable) != len(script.disable.writes):
        raise ValidationError(f"{source}: duplicate write address")
    if set(enable) != set(disable):
        raise ValidationError(f"{source}: [DISABLE] must restore every [ENABLE] address exactly once")
    if set(enable) != set(script.enable.assertions):
        raise ValidationError(f"{source}: every [ENABLE] write requires one exact assert")
    for key, write in enable.items():
        expected = script.enable.assertions[key]
        restore = disable[key].data
        if not write.data:
            raise ValidationError(f"{source}:{write.line}: address label has no db bytes")
        if len(expected) != len(write.data):
            raise ValidationError(f"{source}:{write.line}: assert and enabled write lengths differ")
        if restore != expected:
            raise ValidationError(f"{source}:{disable[key].line}: [DISABLE] bytes must match the asserted original bytes")
    for section in (script.enable, script.disable):
        ordered = sorted(section.writes, key=lambda item: (item.address.module.casefold(), item.address.offset))
        for left, right in zip(ordered, ordered[1:]):
            if left.address.module.casefold() == right.address.module.casefold() and left.address.offset + len(left.data) > right.address.offset:
                raise ValidationError(f"{source}: overlapping writes are not allowed")


def validate_patch_file(path: Path) -> PatchScript:
    try:
        if path.stat().st_size > MAX_PATCH_FILE:
            raise ValidationError(f"{path}: patch file exceeds 1 MiB")
        text = path.read_text(encoding="utf-8-sig")
    except UnicodeDecodeError as exc:
        raise ValidationError(f"{path}: patch file must be UTF-8") from exc
    except OSError as exc:
        raise ValidationError(f"Could not read patch file {path}: {exc}") from exc
    return parse_patch_text(text, str(path))
