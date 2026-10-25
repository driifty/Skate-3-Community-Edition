#!/usr/bin/env python3
"""Read-only inventory of a Skate 3 CAS recipe and optional GLB preview.

This reports metadata only. It never extracts, rewrites, or copies game data.
Recipe paths may refer to .psg names while the local extraction stores model
arenas as .rx2, so --model-root checks both suffixes.
"""

from __future__ import annotations

import argparse
import json
import struct
from pathlib import Path
from typing import Any


def read_glb(path: Path) -> dict[str, Any]:
    data = path.read_bytes()
    if len(data) < 20 or data[:4] != b"glTF":
        raise ValueError(f"{path}: not a GLB file")
    version, declared_length = struct.unpack_from("<II", data, 4)
    if version != 2 or declared_length != len(data):
        raise ValueError(f"{path}: unsupported GLB header (version={version}, length={declared_length})")

    offset = 12
    while offset + 8 <= len(data):
        length, kind = struct.unpack_from("<II", data, offset)
        offset += 8
        end = offset + length
        if end > len(data):
            raise ValueError(f"{path}: truncated GLB chunk")
        if kind == 0x4E4F534A:
            return json.loads(data[offset:end].decode("utf-8"))
        offset = end
    raise ValueError(f"{path}: no JSON chunk")


def recipe_report(recipe_path: Path, model_root: Path | None) -> dict[str, Any]:
    recipe = json.loads(recipe_path.read_text(encoding="utf-8"))
    categories: list[dict[str, Any]] = []
    missing_models: list[str] = []
    texture_names: set[str] = set()

    for group in recipe.get("asset_list", []):
        category = str(group.get("asset_folder_name", "Unknown"))
        assets = group.get("assets", [])
        models: list[str] = []
        for asset in assets:
            for model in asset.get("Models", []):
                name = str(model.get("ModelName", ""))
                models.append(name)
                if model_root is not None and name:
                    base = model_root / category / Path(name).name
                    candidates = [base]
                    if base.suffix.lower() == ".psg":
                        candidates.append(base.with_suffix(".rx2"))
                    if not any(candidate.is_file() for candidate in candidates):
                        missing_models.append(f"{category}/{name}")
                for texture in model.get("textures", []):
                    texture_name = str(texture.get("texture_file", ""))
                    if texture_name:
                        texture_names.add(texture_name)
        categories.append({"name": category, "assets": len(assets), "models": models})

    missing_textures: list[str] = []
    if model_root is not None:
        texture_root = model_root.parent.parent / "texture"
        for name in sorted(texture_names):
            base = texture_root / Path(name).name
            candidates = [base]
            if base.suffix.lower() == ".psg":
                candidates.extend((base.with_suffix(".rx2"), base.with_suffix(".dds"), base.with_suffix(".png")))
            if not any(candidate.is_file() for candidate in candidates):
                missing_textures.append(name)

    return {
        "recipe": str(recipe_path),
        "recipe_name": recipe.get("recipe_name"),
        "gender": recipe.get("gender"),
        "categories": categories,
        "model_references": sum(len(category["models"]) for category in categories),
        "unique_texture_references": len(texture_names),
        "missing_models": missing_models,
        "missing_textures": missing_textures,
        "has_body_mods": bool(recipe.get("body_mods")),
    }


def glb_report(path: Path) -> dict[str, Any]:
    gltf = read_glb(path)
    primitives = [primitive for mesh in gltf.get("meshes", []) for primitive in mesh.get("primitives", [])]
    attributes: dict[str, int] = {}
    for primitive in primitives:
        for name in primitive.get("attributes", {}):
            attributes[name] = attributes.get(name, 0) + 1
    return {
        "glb": str(path),
        "meshes": len(gltf.get("meshes", [])),
        "primitives": len(primitives),
        "materials": len(gltf.get("materials", [])),
        "skins": [{"name": skin.get("name", ""), "joints": len(skin.get("joints", []))}
                  for skin in gltf.get("skins", [])],
        "animations": len(gltf.get("animations", [])),
        "primitive_attribute_coverage": attributes,
        "mesh_names": [mesh.get("name", "") for mesh in gltf.get("meshes", [])],
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("recipe", type=Path, help="CAS recipe JSON")
    parser.add_argument("--model-root", type=Path,
                        help="extracted model/cas_db directory; sibling texture/ is checked too")
    parser.add_argument("--glb", type=Path, help="optional assembled GLB preview to inventory")
    args = parser.parse_args()
    report: dict[str, Any] = {"cas": recipe_report(args.recipe, args.model_root)}
    if args.glb:
        report["preview"] = glb_report(args.glb)
    print(json.dumps(report, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
