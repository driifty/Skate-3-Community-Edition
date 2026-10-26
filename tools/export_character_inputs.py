#!/usr/bin/env python3
"""Export character inputs from an installed Skate 3 asset tree.

Usage: python export_character_inputs.py RUST_ROOT INSTALLED_PRIVATE NEW_OUT

This reads the repo's checked-in manifest and installed, user-owned exports.
It writes only NEW_OUT and refuses to overwrite an existing file.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import struct
import sys
from pathlib import Path
from typing import Any


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest().upper()


def read_json(path: Path) -> dict[str, Any]:
    return json.loads(path.read_text(encoding="utf-8"))


def floats_from_hex(raw: str, count: int) -> list[float]:
    values = list(struct.unpack(">" + "f" * count, bytes.fromhex(raw)))
    if not all(math.isfinite(value) for value in values):
        raise ValueError("non-finite float in installed character data")
    return values


def rows_from_array(field: dict[str, Any], width: int) -> list[dict[str, Any]]:
    return [
        {"index": index, "raw_hex": raw, "value": floats_from_hex(raw, width)}
        for index, raw in enumerate(field["array"]["items"])
    ]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rust_root", type=Path)
    parser.add_argument("installed_private", type=Path)
    parser.add_argument("new_out", type=Path)
    args = parser.parse_args()

    rust_root = args.rust_root.resolve()
    private = args.installed_private.resolve()
    output = args.new_out.resolve()
    if output.exists():
        parser.error(f"refusing to overwrite existing output: {output}")

    sys.path.insert(0, str(rust_root))
    from tools.asset_pipeline.environment import Collections, key_hash

    manifest_path = rust_root / "tools" / "default_skater_retail_manifest.json"
    collections_path = private / "stock" / "skater-collections.json"
    lighting_path = private / "character-lighting.json"
    sky_path = private / "native-skies" / "University.json"
    manifest = read_json(manifest_path)
    collection_data = read_json(collections_path)
    lighting = read_json(lighting_path)
    sky = read_json(sky_path)
    collections = Collections(collection_data)

    source_files = {}
    for name, path in (
        ("recipe", manifest_path),
        ("skater_collections", collections_path),
        ("character_lighting_export", lighting_path),
        ("university_native_sky", sky_path),
    ):
        source_files[name] = {"path": str(path), "sha256": sha256(path)}

    materials = []
    for component in manifest["components"]:
        slot = component["slot"]
        exported = lighting["materials"][f"Retail_{slot}"]
        shader = exported["shader"]
        family, variant = shader.split(".", 1)
        fields, chain = collections.resolve(f"material_{family}", variant)
        m_params_field = fields[key_hash("m_params")]
        params = [
            list(struct.unpack(">4f", bytes.fromhex(raw)))
            for raw in m_params_field["array"]["items"]
        ]

        textures: dict[str, Any] = {}
        for role, texture_id in component["textures"].items():
            decoded = private / "default_skater" / "textures" / "decoded" / f"{texture_id}.png"
            textures[role] = {
                "texture_id": texture_id,
                "decoded_png": str(decoded),
                "sha256": sha256(decoded),
            }

        exposure_field = fields.get(key_hash("exposure"))
        materials.append(
            {
                "slot": slot,
                "rx2_shader": shader,
                "vlt_class": f"material_{family}",
                "material_variant": variant,
                "resolved_inheritance_chain": chain,
                "effect": fields[key_hash("effect")]["data"],
                "exposure": (
                    struct.unpack(">f", bytes.fromhex(exposure_field["data"]))[0]
                    if exposure_field
                    else None
                ),
                "m_params": params,
                "decoded_textures_rgba": textures,
            }
        )

    char_fields, _ = collections.resolve("material_charattributes", "default")
    char_field = char_fields[key_hash("g_charattributes")]
    char_rows = rows_from_array(char_field, 4)

    sh_fields, sh_chain = collections.resolve("render_locations", "freeskate")
    sh_field = sh_fields[key_hash("Hash_F45DFCAB6EC195CD")]
    sh_rows = rows_from_array(sh_field, 3)

    environment = sky["environment"]
    location_key = environment["location_chain"][0]
    location_fields, location_chain = collections.resolve("render_locations", location_key)
    sun_raw = floats_from_hex(location_fields[key_hash("sun_position")]["data"], 3)
    sun_length = math.sqrt(sum(value * value for value in sun_raw))
    if sun_length < 1e-6:
        raise ValueError("invalid authored sun_position")
    sun_direction = [value / sun_length for value in sun_raw]

    document = {
        "schema": 1,
        "source_files": source_files,
        "materials": materials,
        "g_charattributes_default": {
            "field_hash": "Hash_30407BB86613ECC7",
            "field_type": "Vector4[4]",
            "rows": char_rows,
        },
        "default_sh": {
            "vlt_class": "render_locations",
            "record": "freeskate",
            "parent_chain": sh_chain,
            "field_hash": "Hash_F45DFCAB6EC195CD",
            "field_type": "Vector3[9]",
            "rows": sh_rows,
            "runtime_i_shmult_mapping": "unconfirmed",
        },
        "authored_sun": {
            "location_chain": location_chain,
            "raw_sun_position": sun_raw,
            "normalized_direction": sun_direction,
            "native_sky_environment": {"fog_frame": environment.get("fog_frame")},
        },
        "gaps": [
            "i_params runtime value and writer are not present in the installed VLT material rows or default RX2 material parameters.",
            "Only freeskate default SH coefficients are exported; no per-instance SH upload was identified, and the i_shmult mapping is unconfirmed.",
            "Shadow atlas and matrix values are per-frame inputs not provided by these character material records.",
            "University authored fog_frame is included; generic runtime fog/frame binding is not established here.",
        ],
    }

    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(document, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    print(output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
