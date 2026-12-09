"""Signed Community Edition releases (user, 2026-12-07: "sign playtest builds", "lets have a new key ... give it to me as a txt
file so i can send it drifty").

A release on GitHub carries a signature text, as its own asset `sce-release-<build>.sig` or inside its notes as an HTML comment
(GitHub does not show comments):

    sce-release-signature 1
    build 547358
    launcher.exe <sha256, lowercase hex>
    skate 3.exe <sha256, lowercase hex>
    sig <base64 Ed25519 signature of the four lines above, joined with LF>

tools/sign_release.py writes it with the private signing key, a text file kept outside the repository (the git-ignored
local\\release-signing\\sce-release-signing-key.txt: `sce-release-signing-key 1`, `private <hex>`, `public <hex>`). The launcher
carries only the public key below, so nothing in it can sign; the updater installs only files whose SHA-256 the signature names.
"""
from __future__ import annotations

import base64
import binascii
import re
from dataclasses import dataclass
from pathlib import Path

from . import ed25519

RELEASE_PUBLIC_KEY = "58a61a7a4a49d7d2ddadda6602ca1d6895516675bdc1fe8fb794e6ba49dccf33"  # made 2026-12-07; the private half is the user's
SIGNATURE_HEADER = "sce-release-signature 1"
KEY_HEADER = "sce-release-signing-key 1"
LAUNCHER_NAME = "launcher.exe"
GAME_NAME = "skate 3.exe"
SIGNED_FILES = (LAUNCHER_NAME, GAME_NAME)

_SIGNATURE = re.compile(r"sce-release-signature 1[ \t]*\r?\n[ \t]*build ([0-9A-Za-z_.-]{1,32})[ \t]*\r?\n"
                        r"[ \t]*launcher\.exe ([0-9a-fA-F]{64})[ \t]*\r?\n[ \t]*skate 3\.exe ([0-9a-fA-F]{64})[ \t]*\r?\n"
                        r"[ \t]*sig ([A-Za-z0-9+/=]{80,100})")
_COMMENT = re.compile(r"<!--\s*sce-release-signature.*?-->\s*", re.S)


@dataclass(frozen=True)
class ReleaseSignature:
    build_id: str
    hashes: dict  # install name -> SHA-256, lowercase hex
    signature: bytes

    def message(self) -> bytes:
        return signed_message(self.build_id, self.hashes)


def signed_message(build_id: str, hashes: dict) -> bytes:
    lines = [SIGNATURE_HEADER, f"build {build_id}"] + [f"{name} {hashes[name].lower()}" for name in SIGNED_FILES]
    return "\n".join(lines).encode("utf-8")


def format_signature(build_id: str, hashes: dict, seed: bytes) -> str:
    """The signature text (the .sig file) of a build whose two exes have `hashes`."""
    message = signed_message(build_id, hashes)
    return message.decode("utf-8") + "\nsig " + base64.b64encode(ed25519.sign(seed, message)).decode("ascii") + "\n"


def notes_comment(signature_text: str) -> str:
    """The same text as an HTML comment for a release's notes (hidden on GitHub, read by the launcher)."""
    return "<!--\n" + signature_text.strip() + "\n-->"


def parse_signature(text: str) -> ReleaseSignature | None:
    """The first signature in `text` (a .sig file or a release's notes), or None."""
    match = _SIGNATURE.search(text or "")
    if not match:
        return None
    try:
        raw = base64.b64decode(match.group(4), validate=True)
    except (binascii.Error, ValueError):
        return None
    if len(raw) != 64:
        return None
    hashes = {LAUNCHER_NAME: match.group(2).lower(), GAME_NAME: match.group(3).lower()}
    return ReleaseSignature(match.group(1), hashes, raw)


def verify_signature(signature: ReleaseSignature, public_hex: str = RELEASE_PUBLIC_KEY) -> bool:
    return ed25519.verify(bytes.fromhex(public_hex), signature.message(), signature.signature)


def strip_signature(notes: str) -> str:
    """Release notes without the signature comment (what the update prompt shows)."""
    return _COMMENT.sub("", notes or "").strip()


def read_signing_key(path: Path, public_hex: str | None = RELEASE_PUBLIC_KEY) -> bytes:
    """The private key (seed) in a signing key file. Refuses a file whose public line does not match its private key, or (when
    `public_hex` is given) is not the key the launcher trusts. Never put the returned bytes in a message or a log."""
    fields: dict[str, str] = {}
    lines = [line.strip() for line in Path(path).read_text(encoding="utf-8").splitlines()]
    lines = [line for line in lines if line and not line.startswith("#")]
    if not lines or lines[0] != KEY_HEADER:
        raise ValueError(f"{path} is not a release signing key file ({KEY_HEADER})")
    for line in lines[1:]:
        name, _, value = line.partition(" ")
        fields[name] = value.strip()
    try:
        seed, public = bytes.fromhex(fields["private"]), bytes.fromhex(fields["public"])
    except (KeyError, ValueError):
        raise ValueError(f"{path}: the private / public lines are missing or not hex") from None
    if len(seed) != 32 or ed25519.public_key(seed) != public:
        raise ValueError(f"{path}: its public line does not belong to its private key")
    if public_hex is not None and public.hex() != public_hex.lower():
        raise ValueError(f"{path}: a different key from the one the launcher trusts (public {public.hex()[:16]}...)")
    return seed
