"""Release signing (backend/ed25519.py, backend/release_signing.py, tools/sign_release.py). Every key here is a throwaway test key."""
from __future__ import annotations

import importlib.util
import sys
from pathlib import Path

import pytest

from backend import ed25519
from backend.release_signing import (GAME_NAME, LAUNCHER_NAME, RELEASE_PUBLIC_KEY, format_signature, notes_comment, parse_signature,
                                     read_signing_key, strip_signature, verify_signature)

TOOLS = Path(__file__).resolve().parents[2] / "tools"
SEED = bytes(range(32))  # a throwaway key, never the real one
PUBLIC = ed25519.public_key(SEED).hex()
HASHES = {LAUNCHER_NAME: "a" * 64, GAME_NAME: "b" * 64}

# RFC 8032 7.1 TEST 1 and TEST 2: secret, public, message, signature
VECTORS = [
    ("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
     "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
     "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"),
    ("4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
     "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
     "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"),
]


@pytest.mark.parametrize("secret,public,message,signature", VECTORS)
def test_rfc8032_vectors(secret, public, message, signature):
    secret, public, message, signature = (bytes.fromhex(x) for x in (secret, public, message, signature))
    assert ed25519.public_key(secret) == public
    assert ed25519.sign(secret, message) == signature
    assert ed25519.verify(public, message, signature)
    assert not ed25519.verify(public, message + b"x", signature)
    assert not ed25519.verify(public, message, signature[:-1] + bytes([signature[-1] ^ 1]))


def test_built_in_public_key_is_a_point():
    assert len(bytes.fromhex(RELEASE_PUBLIC_KEY)) == 32 and ed25519._decompress(bytes.fromhex(RELEASE_PUBLIC_KEY)) is not None


def test_signature_round_trip_and_tampering():
    text = format_signature("547358", HASHES, SEED)
    sig = parse_signature(text)
    assert sig is not None and sig.build_id == "547358" and sig.hashes == HASHES
    assert verify_signature(sig, PUBLIC)
    assert not verify_signature(sig, RELEASE_PUBLIC_KEY)  # another key's signature
    for old, new in (("547358", "547359"), ("a" * 64, "a" * 63 + "c"), ("b" * 64, "c" + "b" * 63)):
        changed = parse_signature(text.replace(old, new, 1))
        assert changed is not None and not verify_signature(changed, PUBLIC)
    assert parse_signature("no signature here") is None and parse_signature("") is None


def test_signature_in_release_notes():
    text = format_signature("547358", HASHES, SEED)
    body = "**Skate 3 Community Edition - playtest build 547358**\r\n\r\n- New things\r\n\r\n" + notes_comment(text).replace("\n", "\r\n")
    sig = parse_signature(body)
    assert sig is not None and verify_signature(sig, PUBLIC)
    shown = strip_signature(body)
    assert "sce-release-signature" not in shown and shown.endswith("- New things")


def test_read_signing_key(tmp_path: Path):
    good = tmp_path / "key.txt"
    good.write_text(f"# comment\nsce-release-signing-key 1\nprivate {SEED.hex()}\npublic {PUBLIC}\n", encoding="utf-8")
    assert read_signing_key(good, PUBLIC) == SEED
    with pytest.raises(ValueError):
        read_signing_key(good)  # not the key the launcher trusts
    bad = tmp_path / "bad.txt"
    bad.write_text(f"sce-release-signing-key 1\nprivate {SEED.hex()}\npublic {RELEASE_PUBLIC_KEY}\n", encoding="utf-8")
    with pytest.raises(ValueError) as error:
        read_signing_key(bad, None)
    assert SEED.hex() not in str(error.value)


def test_make_test_folder_turns_updates_off(tmp_path: Path):
    sys.path.insert(0, str(TOOLS))
    spec = importlib.util.spec_from_file_location("make_test_folder", TOOLS / "make_test_folder.py")
    tool = importlib.util.module_from_spec(spec); spec.loader.exec_module(tool)
    out = tmp_path / "folder"
    settings = out / "gamedata" / "launcher" / "data" / "settings.json"
    assert tool.disable_launcher_updates(out) == settings
    assert __import__("json").loads(settings.read_text(encoding="utf-8")) == {"updates": {"check_on_launch": False}}
    settings.write_text('{"active_profile": "mine", "updates": {"check_on_launch": true, "skipped_tag": "v1"}}', encoding="utf-8")
    tool.disable_launcher_updates(out)
    kept = __import__("json").loads(settings.read_text(encoding="utf-8"))
    assert kept == {"active_profile": "mine", "updates": {"check_on_launch": False, "skipped_tag": "v1"}}
    from backend.services import Services
    assert Services.create(out).settings.get("updates.check_on_launch") is False  # the launcher reads it


def test_sign_release_tool(tmp_path: Path, monkeypatch, capsys):
    spec = importlib.util.spec_from_file_location("sign_release", TOOLS / "sign_release.py")
    tool = importlib.util.module_from_spec(spec); sys.modules["sign_release"] = tool; spec.loader.exec_module(tool)
    import backend.release_signing as signing
    monkeypatch.setattr(signing, "RELEASE_PUBLIC_KEY", PUBLIC)
    monkeypatch.setattr(tool, "read_signing_key", lambda path: signing.read_signing_key(path, PUBLIC))
    folder = tmp_path / "playtest"; (folder / "gamedata").mkdir(parents=True)
    (folder / LAUNCHER_NAME).write_bytes(b"launcher"); (folder / GAME_NAME).write_bytes(b"game")
    (folder / "gamedata" / "sce-build.json").write_text('{"build_id": "123456"}', encoding="utf-8")
    key = tmp_path / "key.txt"
    key.write_text(f"sce-release-signing-key 1\nprivate {SEED.hex()}\npublic {PUBLIC}\n", encoding="utf-8")
    path, text = tool.sign_folder(folder, key)
    assert path == tmp_path / "sce-release-123456.sig" and path.read_text(encoding="utf-8") == text
    sig = parse_signature(text)
    assert sig.build_id == "123456" and verify_signature(sig, PUBLIC)
    assert sig.hashes[GAME_NAME] == __import__("hashlib").sha256(b"game").hexdigest()
    monkeypatch.setattr(sys, "argv", ["sign_release.py", str(folder), "--signing-key", str(key), "--notes"])
    assert tool.main() == 0
    printed = capsys.readouterr().out
    assert "<!--" in printed and SEED.hex() not in printed and SEED.hex() not in text
