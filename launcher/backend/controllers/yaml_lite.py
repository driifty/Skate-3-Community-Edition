"""The YAML subset RPCS3's config files use (yaml-cpp block mappings of scalars), read and written.

Port of src/input/yaml_lite.cpp: `Key: value` nested by indent, plain / "double" / 'single' quoted scalars, # comments.
Sequences, flow collections (other than the empty {}) and block scalars are rejected with an error, as there.
"""
from __future__ import annotations

from dataclasses import dataclass, field


class YamlError(ValueError):
    """'line N: what' (the C++ reader's error text)."""


@dataclass
class Node:
    is_map: bool = False
    scalar: str = ""
    items: list[tuple[str, "Node"]] = field(default_factory=list)  # in file order
    line: int = 0  # 1-based source line (0 = built in code)

    def find(self, key: str) -> "Node | None":
        for k, v in self.items:
            if k == key:
                return v
        return None

    def set(self, key: str) -> "Node":
        """The child under `key`, inserted (keeping order) when missing; makes this a map."""
        self.is_map = True
        for k, v in self.items:
            if k == key:
                return v
        child = Node()
        self.items.append((key, child))
        return child

    @staticmethod
    def value(text: str) -> "Node":
        return Node(scalar=text)

    def copy(self) -> "Node":
        return Node(self.is_map, self.scalar, [(k, v.copy()) for k, v in self.items], self.line)


def _trim(s: str) -> str:
    return s.strip(" \t\r")


def _scalar(s: str, is_key: bool) -> tuple[str, str] | None:
    """(the scalar starting at s[0], what follows it); None on an unterminated quote."""
    if s.startswith('"'):
        out: list[str] = []
        i = 1
        while i < len(s):
            c = s[i]
            if c == '"':
                return "".join(out), s[i + 1:]
            if c != "\\" or i + 1 >= len(s):
                out.append(c)
                i += 1
                continue
            i += 1
            e = s[i]
            simple = {"n": "\n", "t": "\t", "r": "\r", "0": "\0", '"': '"', "\\": "\\", "/": "/"}
            if e in simple:
                out.append(simple[e])
            elif e in "xuU":
                digits = 2 if e == "x" else 4 if e == "u" else 8
                if i + digits >= len(s):
                    return None
                hexdigits = s[i + 1:i + 1 + digits]
                if not all(h in "0123456789abcdefABCDEF" for h in hexdigits):
                    return None
                out.append(chr(int(hexdigits, 16)))
                i += digits
            else:
                out.append(e)
            i += 1
        return None
    if s.startswith("'"):
        out = []
        i = 1
        while i < len(s):
            if s[i] == "'":
                if i + 1 < len(s) and s[i + 1] == "'":
                    out.append("'")
                    i += 2
                    continue
                return "".join(out), s[i + 1:]
            out.append(s[i])
            i += 1
        return None
    # plain: a key ends at ": " (or a final ':'); a value runs to a " #" comment
    end = len(s)
    if is_key:
        for i, c in enumerate(s):
            if c == ":" and (i + 1 == len(s) or s[i + 1] in " \t"):
                end = i
                break
    else:
        for i in range(1, len(s)):
            if s[i] == "#" and s[i - 1] in " \t":
                end = i
                break
    return _trim(s[:end]), s[end:]


def parse(text: str) -> Node:
    """The document's root map. Raises YamlError('line N: ...') on malformed input."""
    if text.startswith("﻿"):
        text = text[1:]
    root = Node(is_map=True)
    stack: list[list] = [[-1, root]]  # [indent, node]
    pending: Node | None = None  # the last key with no value: its children follow, indented
    pending_indent = -1
    lines = text.split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    for number, line in enumerate(lines, 1):
        if line.endswith("\r"):
            line = line[:-1]
        indent = len(line) - len(line.lstrip(" "))
        body = line[indent:]
        if body.startswith("\t"):
            raise YamlError(f"line {number}: tab indentation")
        if not _trim(body) or body.startswith("#"):
            continue
        if indent == 0 and (body.startswith("---") or body.startswith("...")):
            continue
        if body.startswith("-") and (len(body) == 1 or body[1] == " "):
            raise YamlError(f"line {number}: sequences are not supported")
        if pending is not None:
            if indent > pending_indent:
                pending.is_map = True
                stack.append([indent, pending])
            pending = None
        if stack[0][0] < 0:
            stack[0][0] = indent
        while len(stack) > 1 and indent < stack[-1][0]:
            stack.pop()
        if indent != stack[-1][0]:
            raise YamlError(f"line {number}: inconsistent indentation")
        got = _scalar(body, True)
        if got is None:
            raise YamlError(f"line {number}: unterminated quoted key")
        key, rest = got
        rest = _trim(rest)
        if not rest.startswith(":"):
            raise YamlError(f"line {number}: expected `key: value`")
        rest = _trim(rest[1:])
        parent: Node = stack[-1][1]
        if parent.find(key) is not None:
            raise YamlError(f'line {number}: duplicate key "{key}"')
        child = parent.set(key)
        child.line = number
        if not rest or rest.startswith("#"):
            pending = child
            pending_indent = indent
            continue
        if rest == "{}":
            child.is_map = True
            continue
        if rest[0] in "[{":
            raise YamlError(f"line {number}: flow collections are not supported")
        if rest[0] in "|>":
            raise YamlError(f"line {number}: block scalars are not supported")
        got = _scalar(rest, False)
        if got is None:
            raise YamlError(f"line {number}: unterminated quoted value")
        value, after = got
        after = _trim(after)
        if after and not after.startswith("#"):
            raise YamlError(f"line {number}: unexpected text after the value")
        child.scalar = value
    return root


_RESERVED = ("null", "Null", "NULL", "~")


def quote_if_needed(s: str) -> str:
    """yaml-cpp's quoting: empty, the null spellings, leading / trailing spaces, special characters -> "double quoted"."""
    quote = not s or s[0] == " " or s[-1] == " "
    if not quote and s in _RESERVED:  # booleans and yes / no stay plain: RPCS3 writes `Mirrored: false`
        quote = True
    if not quote:
        first = s[0]
        if first in "-?:,[]{}#&*!|>'\"%@`" and not (first == "-" and len(s) > 1 and s[1] != " "):
            quote = True
        if ": " in s or " #" in s or s.endswith(":"):
            quote = True
        if any(ord(c) < 0x20 for c in s):
            quote = True
    if not quote:
        return s
    out = ['"']
    for c in s:
        if c in '"\\':
            out.append("\\" + c)
        elif c == "\n":
            out.append("\\n")
        elif c == "\t":
            out.append("\\t")
        else:
            out.append(c)
    out.append('"')
    return "".join(out)


def _emit_map(node: Node, indent: int, out: list[str]) -> None:
    for key, value in node.items:
        out.append(" " * indent + quote_if_needed(key) + ":")
        if value.is_map:
            if not value.items:
                out.append(" {}\n")
            else:
                out.append("\n")
                _emit_map(value, indent + 2, out)
        else:
            out.append(" " + quote_if_needed(value.scalar) + "\n")


def emit(root: Node) -> str:
    """Block style, two-space indent."""
    out: list[str] = []
    _emit_map(root, 0, out)
    return "".join(out)
