#!/usr/bin/env python3
"""Sign a plugin mod's DLL (docs/MODDING.md "Plugin mods"; launcher/backend/plugins.py checks the signature).

    python tools/sign_plugin.py PLUGIN.DLL [--signing-key PATH] [--if-key]

Writes PLUGIN.DLL.sig beside it:

    sce-plugin-signature 1
    plugin.dll <sha256, lowercase hex>
    sig <base64 Ed25519 signature of the two lines above, joined with LF>

with the Community Edition release key (the same key as tools/sign_release.py: --signing-key, else the env
SCE_RELEASE_SIGNING_KEY, else local\\release-signing\\sce-release-signing-key.txt of this checkout). The launcher installs a plugin
only when its signature checks out against the public key it carries, so a .sce someone shares cannot run code the key's owner did
not sign. --if-key: no key found is not an error (the pack is left unsigned; the build says so). The key is never printed or logged.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "launcher"))
sys.path.insert(0, str(REPO / "tools"))
from backend.plugin_signing import format_plugin_signature  # noqa: E402
from backend.release_signing import read_signing_key  # noqa: E402
from sign_release import find_key  # noqa: E402


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("dll", type=Path)
    parser.add_argument("--signing-key", type=Path)
    parser.add_argument("--if-key", action="store_true", help="no key: leave the DLL unsigned and succeed")
    args = parser.parse_args()
    if not args.dll.is_file():
        print(f"sign_plugin: {args.dll} not found", file=sys.stderr)
        return 1
    key = find_key(args.signing_key)
    if key is None:
        print("sign_plugin: no release signing key found: the plugin is UNSIGNED (the launcher will refuse it)")
        return 0 if args.if_key else 1
    text = format_plugin_signature(args.dll.read_bytes(), read_signing_key(key), args.dll.name)
    target = args.dll.with_name(args.dll.name + ".sig")
    target.write_text(text, encoding="utf-8", newline="\n")
    print(f"sign_plugin: {target.name} written ({args.dll.name} signed with the release key)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
