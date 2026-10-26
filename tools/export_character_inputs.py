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


def recipe_colour_rows(blob: bytes, payload_offset: int) -> list[dict[str, Any]]:
    """Read the Skate 3 v6 customization RGB records after the recipe lists.

    Prefix traversal follows the existing extract_default_skater reader; the
    44-byte records also match the Skate 2 Customizations reader. No gamma
    conversion: these are authored float bits, not glTF display tint factors.
    """
    data = blob[payload_offset:]
    u32 = lambda at: struct.unpack_from('>I', data, at)[0]
    name_len = u32(4)
    index = 0x18 + name_len
    for _ in range(u32(index-4)):
        index += 4 + u32(index)
        asset_count = u32(index); index += 4
        for _ in range(asset_count):
            model_count = u32(index+8); index += 12
            for _ in range(model_count):
                loops = u32(index+17)
                textures = u32(index+33); index += 37
                for _ in range(textures):
                    index += 12 + u32(index)
                for _ in range(1, loops):
                    index += 16
                    for _ in range(u32(index-4)):
                        index += 12 + u32(index)
    if data[index] != 1 or u32(index+1) != 6:
        raise ValueError('Unsupported recipe customization prefix')
    count = u32(index+10); index += 14
    rows = []
    for _ in range(count):
        key, *words = struct.unpack_from('>7I', data, index)
        model, material = struct.unpack_from('>QQ', data, index+28)
        values = [struct.unpack('>f', struct.pack('>I', word))[0] for word in words]
        if not all(math.isfinite(v) for v in values):
            raise ValueError('Nonfinite recipe color')
        rows.append({'key': key, 'model_id': f'{model:016x}', 'material_id': f'{material:016x}',
                     'base_rgb': values[:3], 'highlight_rgb': values[3:],
                     'rgb_words': [f'{word:08x}' for word in words]})
        index += 44
    return rows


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
    recipe_path = private/'stock/data/cacrecipes/SavedRecipeFallbackMale.bin'
    if sha256(recipe_path) != manifest['preset']['recipe_sha256']:
        raise ValueError('Recipe hash differs from selected appearance')
    colour_rows = recipe_colour_rows(recipe_path.read_bytes(), manifest['preset']['payload_offset'])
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
        ("appearance_recipe", recipe_path),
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
        matches = [c for c in colour_rows if c['model_id']==component['asset_id'] and c['material_id']==component['material_id']]
        if len(matches)>1:
            raise ValueError('Ambiguous recipe color binding '+slot)
        colours = [matches[0]['base_rgb']+[1.0], matches[0]['highlight_rgb']+[1.0]] if matches else [[1.0]*4,[1.0]*4]
        materials.append(
            {
                "slot": slot,
                "instance_modulate_colors": colours,
                "recipe_color_record": matches[0] if matches else None,
                "color_binding_evidence": "S3 recipe IDs/float bits; same-name base/highlight binding follows Skate 2 reference; S3 CPU writer pending",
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
        "recipe_color_records": colour_rows,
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
