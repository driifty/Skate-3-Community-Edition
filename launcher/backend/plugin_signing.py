"""Signed plugin DLLs (docs/MODDING.md "Plugin mods"; backend/plugins.py).

A plugin mod's code, mod/plugin.dll, carries a signature beside it, mod/plugin.dll.sig:

    sce-plugin-signature 1
    plugin.dll <sha256, lowercase hex>
    sig <base64 Ed25519 signature of the two lines above, joined with LF>

made with the Community Edition release key (tools/sign_plugin.py; the same key as release builds, backend/release_signing.py).
The launcher carries only the public key: it installs and copies a plugin only when the signature is good for those exact bytes.
"""
from __future__ import annotations

import base64
import binascii
import hashlib
import re

from . import ed25519
from .release_signing import RELEASE_PUBLIC_KEY

PLUGIN_SIGNATURE_HEADER = "sce-plugin-signature 1"
TRUSTED_KEY = RELEASE_PUBLIC_KEY  # the key plugins must be signed with (tests put a throwaway one here)
_SIGNATURE = re.compile(r"^sce-plugin-signature 1[ \t]*\r?\n[ \t]*([A-Za-z0-9_.-]{1,64}) ([0-9a-fA-F]{64})[ \t]*\r?\n"
                        r"[ \t]*sig ([A-Za-z0-9+/=]{80,100})[ \t\r\n]*$")


def plugin_message(name: str, sha256_hex: str) -> bytes:
    return f"{PLUGIN_SIGNATURE_HEADER}\n{name} {sha256_hex.lower()}".encode("utf-8")


def format_plugin_signature(dll: bytes, seed: bytes, name: str = "plugin.dll") -> str:
    """The .sig text for a DLL's bytes, signed with the private key `seed` (never logged)."""
    message = plugin_message(name, hashlib.sha256(dll).hexdigest())
    return message.decode("utf-8") + "\nsig " + base64.b64encode(ed25519.sign(seed, message)).decode("ascii") + "\n"


def check_plugin_signature(dll: bytes, signature_text: bytes | str | None, name: str = "plugin.dll",
                           public_hex: str | None = None) -> str | None:
    """None when `signature_text` is a good signature of exactly these bytes by the release key, else why not (a sentence)."""
    if signature_text is None:
        return "it is not signed (no mod/plugin.dll.sig)"
    if isinstance(signature_text, bytes):
        try:
            signature_text = signature_text.decode("utf-8-sig")
        except UnicodeDecodeError:
            return "its signature file is not text"
    match = _SIGNATURE.match(signature_text.strip() + "\n")
    if not match:
        return "its signature file is not a plugin signature"
    if match.group(1) != name:
        return f"its signature is for {match.group(1)}, not {name}"
    if match.group(2).lower() != hashlib.sha256(dll).hexdigest():
        return "its code is not what was signed (plugin.dll changed after signing)"
    try:
        raw = base64.b64decode(match.group(3), validate=True)
    except (binascii.Error, ValueError):
        return "its signature is not base64"
    if len(raw) != 64 or not ed25519.verify(bytes.fromhex(public_hex or TRUSTED_KEY), plugin_message(name, match.group(2)), raw):
        return "its signature is not the Community Edition release key's"
    return None
