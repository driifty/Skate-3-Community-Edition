# SPDX-License-Identifier: GPL-3.0-only
"""Makes the Christmas pack's tree (assets/mods/christmas/mod/models/christmas_tree.glb) from a downloaded glTF binary.

    python -I tools/christmas/convert_tree_glb.py "<download>/source/Christmas tree.glb" assets/mods/christmas/mod/models/christmas_tree.glb

The game reads static .glb models for the decorations (tools/deck_viewer/christmas_pack.hpp): positions, normals, the first UV set,
each material's base colour (factor and texture), alpha mode and emission. This keeps exactly that and drops the rest, so the pack
carries no bytes the game never reads:
  - the images only normal / metallic-roughness maps use, and those references;
  - material extensions (KHR_materials_specular / _ior) and extensionsUsed;
  - BLEND materials become MASK (alpha-tested cut-outs: the needle cards), cutoff 0.2 (--cutoff): the needles' alpha covers only 16 %
    of the texture and the GPU's box-filtered mips thin it further, so a higher cutoff leaves a distant tree bare twigs.
Geometry, UVs, embedded PNG / JPEG bytes and node transforms are copied unchanged. Treat the input as untrusted data: this reads it
with the standard library only (run it with python -I, from outside the download's folder).
"""
import json
import struct
import sys
from pathlib import Path

MAX_INPUT = 64 << 20
CUTOFF = 0.2


def read_glb(path):
    data = Path(path).read_bytes()
    if len(data) > MAX_INPUT:
        raise SystemExit(f"{path}: larger than {MAX_INPUT} bytes")
    magic, version, length = struct.unpack_from("<III", data, 0)
    if magic != 0x46546C67 or version != 2 or length != len(data):
        raise SystemExit(f"{path}: not a glTF 2.0 binary")
    chunks, at = [], 12
    while at + 8 <= len(data):
        size, kind = struct.unpack_from("<II", data, at)
        chunks.append((kind, data[at + 8:at + 8 + size]))
        at += 8 + size
    doc = json.loads(chunks[0][1])
    binary = next((c for k, c in chunks[1:] if k == 0x004E4942), b"")
    return doc, binary


def main():
    global CUTOFF
    args = sys.argv[1:]
    if "--cutoff" in args:
        at = args.index("--cutoff")
        CUTOFF = float(args[at + 1])
        del args[at:at + 2]
    if len(args) != 2:
        raise SystemExit(__doc__)
    sys.argv[1:] = args
    doc, binary = read_glb(sys.argv[1])
    if len(doc.get("buffers", [])) != 1 or "uri" in doc["buffers"][0]:
        raise SystemExit("expected one embedded buffer")

    # materials: base colour + emission only
    used_textures = set()
    for m in doc.get("materials", []):
        m.pop("extensions", None)
        m.pop("normalTexture", None)
        m.pop("occlusionTexture", None)
        pbr = m.setdefault("pbrMetallicRoughness", {})
        pbr.pop("metallicRoughnessTexture", None)
        if m.get("alphaMode") == "BLEND":
            m["alphaMode"] = "MASK"
            m["alphaCutoff"] = CUTOFF
        for ref in (pbr.get("baseColorTexture"), m.get("emissiveTexture")):
            if ref is not None:
                used_textures.add(ref["index"])
    doc.pop("extensionsUsed", None)
    doc.pop("extensionsRequired", None)

    # textures / images still referenced, renumbered
    tex_map, textures = {}, []
    for t in sorted(used_textures):
        tex_map[t] = len(textures)
        textures.append(dict(doc["textures"][t]))
    img_map, images = {}, []
    for t in textures:
        src = t["source"]
        if src not in img_map:
            img_map[src] = len(images)
            images.append(dict(doc["images"][src]))
        t["source"] = img_map[src]
    for m in doc.get("materials", []):
        pbr = m["pbrMetallicRoughness"]
        if "baseColorTexture" in pbr:
            pbr["baseColorTexture"] = {"index": tex_map[pbr["baseColorTexture"]["index"]]}
        if "emissiveTexture" in m:
            m["emissiveTexture"] = {"index": tex_map[m["emissiveTexture"]["index"]]}
    doc["textures"], doc["images"] = textures, images

    # buffer views still referenced (accessors + kept images), copied into a fresh buffer
    used_views = sorted({a["bufferView"] for a in doc["accessors"] if "bufferView" in a} | {i["bufferView"] for i in images})
    view_map, views, out = {}, [], bytearray()
    for v in used_views:
        old = doc["bufferViews"][v]
        while len(out) % 4:
            out.append(0)
        start = old.get("byteOffset", 0)
        new = {k: val for k, val in old.items() if k != "byteOffset"}
        new["byteOffset"] = len(out)
        out.extend(binary[start:start + old["byteLength"]])
        view_map[v] = len(views)
        views.append(new)
    for a in doc["accessors"]:
        if "bufferView" in a:
            a["bufferView"] = view_map[a["bufferView"]]
    for i in images:
        i["bufferView"] = view_map[i["bufferView"]]
    doc["bufferViews"] = views
    while len(out) % 4:
        out.append(0)
    doc["buffers"] = [{"byteLength": len(out)}]
    doc["asset"]["generator"] = "Skate 3 Community Edition tools/christmas/convert_tree_glb.py (from: %s)" % doc["asset"].get("generator", "?")

    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    glb = struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(text) + 8 + len(out))
    glb += struct.pack("<II", len(text), 0x4E4F534A) + text + struct.pack("<II", len(out), 0x004E4942) + bytes(out)
    target = Path(sys.argv[2])
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(glb)
    print(f"{target}: {len(glb)} bytes, {len(doc['materials'])} materials, {len(images)} images, {len(doc['meshes'])} meshes")


if __name__ == "__main__":
    main()
