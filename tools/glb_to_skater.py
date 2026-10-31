#!/usr/bin/env python3
"""Convert a local GLB character preview into a private S3SKTR bundle.

Skinned primitives are evaluated at their authored bind pose before export.
By default this makes a complete static CAS preview, including its board
(S3SKTR01). --skinned-character instead writes S3SKTR04: only the character
(no Retail_Skate* board parts) at its bind pose, plus the skin joints (name,
parent) and per-vertex up to four joint indices and normalized weights, so a
host can pose it. --native-frames writes S3SKTR06 with original RX2 tangent/
binormal streams, skin weights, finger joints and inverse bind matrices instead
of the GLB's collapsed preview skin. Requires Pillow for GLB images.
"""
from __future__ import annotations

import argparse
import json
import math
import pathlib
import struct
import sys

try:
    from PIL import Image
except ImportError as exc:
    raise SystemExit("Pillow is required: install it in the conversion Python environment") from exc


COMPONENTS = {5121: ("B", 1), 5123: ("H", 2), 5125: ("I", 4), 5126: ("f", 4)}
WIDTHS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


def mul(a, b):
    return [sum(a[k * 4 + row] * b[col * 4 + k] for k in range(4))
            for col in range(4) for row in range(4)]


def node_matrix(node):
    if "matrix" in node:
        return node["matrix"]
    x, y, z, w = node.get("rotation", (0, 0, 0, 1))
    sx, sy, sz = node.get("scale", (1, 1, 1))
    tx, ty, tz = node.get("translation", (0, 0, 0))
    return [
        (1-2*(y*y+z*z))*sx, (2*(x*y+z*w))*sx, (2*(x*z-y*w))*sx, 0,
        (2*(x*y-z*w))*sy, (1-2*(x*x+z*z))*sy, (2*(y*z+x*w))*sy, 0,
        (2*(x*z+y*w))*sz, (2*(y*z-x*w))*sz, (1-2*(x*x+y*y))*sz, 0,
        tx, ty, tz, 1,
    ]


def transform_point(m, p):
    x, y, z = p
    return (m[0]*x + m[4]*y + m[8]*z + m[12],
            m[1]*x + m[5]*y + m[9]*z + m[13],
            m[2]*x + m[6]*y + m[10]*z + m[14])


def transform_normal(m, n):
    x = m[0]*n[0] + m[4]*n[1] + m[8]*n[2]
    y = m[1]*n[0] + m[5]*n[1] + m[9]*n[2]
    z = m[2]*n[0] + m[6]*n[1] + m[10]*n[2]
    length = math.sqrt(x*x + y*y + z*z) or 1.0
    return x/length, y/length, z/length


def transform_direction(m, v):
    return tuple(sum(m[c*4+r]*v[c] for c in range(3)) for r in range(3))


def secondary_uvs(primary, secondary, native, indices, material):
    """Preserve authored UV1; verify RX2 vertex correspondence before recovery."""
    if secondary is None and native is not None and 'uvs2' in native:
        # GLB float accessors contain the RX2 values rounded to float32.
        packed = lambda rows: b''.join(struct.pack('<2f', *row) for row in rows)
        if packed(primary) != packed(native['uvs']) or list(indices) != list(native['indices']):
            raise ValueError(f'{material}: RX2 primary UV/topology mismatch; refusing UV recovery')
        secondary = native['uvs2']
    if secondary is None:
        if material == 'Retail_Hair':
            raise ValueError('Retail_Hair requires TEXCOORD_1; supply --rx2-model-root and --rx2-parser-dir for older GLBs')
        secondary = primary  # Single-UV materials; no authored secondary stream.
    if len(secondary) != len(primary) or any(len(row) != 2 or not all(math.isfinite(x) for x in row) for row in secondary):
        raise ValueError(f'{material}: malformed secondary UV stream')
    return secondary


def derive_frames(positions, uvs, indices):
    """DERIVED tangent frame for a mesh whose RX2 ships none (e.g. the 85-vertex ai_skater_06 InnerTorso: position + UV + skin).

    N = area-weighted vertex normal of the authored triangles, T = the UV-u direction projected onto the normal plane, B = cross(N, T),
    so cross(T, B) == N as the native-frame vertex layout expects. Only used with --derive-missing-frames; never for authored frames."""
    n = len(positions)
    acc = [[0.0, 0.0, 0.0] for _ in range(n)]
    tan = [[0.0, 0.0, 0.0] for _ in range(n)]
    for t in range(0, len(indices) - 2, 3):
        a, b, c = indices[t], indices[t + 1], indices[t + 2]
        e1 = [positions[b][k] - positions[a][k] for k in range(3)]
        e2 = [positions[c][k] - positions[a][k] for k in range(3)]
        f = (e1[1]*e2[2] - e1[2]*e2[1], e1[2]*e2[0] - e1[0]*e2[2], e1[0]*e2[1] - e1[1]*e2[0])
        du1, dv1 = uvs[b][0] - uvs[a][0], uvs[b][1] - uvs[a][1]
        du2, dv2 = uvs[c][0] - uvs[a][0], uvs[c][1] - uvs[a][1]
        det = du1*dv2 - du2*dv1
        tg = [0.0, 0.0, 0.0] if abs(det) < 1e-12 else [(e1[k]*dv2 - e2[k]*dv1) / det for k in range(3)]
        for v in (a, b, c):
            for k in range(3):
                acc[v][k] += f[k]
                tan[v][k] += tg[k]
    tangents, binormals = [], []
    for i in range(n):
        nx, ny, nz = acc[i]
        ln = math.sqrt(nx*nx + ny*ny + nz*nz)
        nrm = (nx/ln, ny/ln, nz/ln) if ln > 1e-12 else (0.0, 1.0, 0.0)
        tg = tan[i]
        d = tg[0]*nrm[0] + tg[1]*nrm[1] + tg[2]*nrm[2]
        tg = [tg[k] - nrm[k]*d for k in range(3)]
        lt = math.sqrt(sum(x*x for x in tg))
        if lt < 1e-9:  # any vector off the normal
            ref = (1.0, 0.0, 0.0) if abs(nrm[0]) < 0.9 else (0.0, 1.0, 0.0)
            d = ref[0]*nrm[0] + ref[1]*nrm[1] + ref[2]*nrm[2]
            tg = [ref[k] - nrm[k]*d for k in range(3)]
            lt = math.sqrt(sum(x*x for x in tg))
        tg = tuple(x/lt for x in tg)
        tangents.append(tg)
        binormals.append((nrm[1]*tg[2] - nrm[2]*tg[1], nrm[2]*tg[0] - nrm[0]*tg[2], nrm[0]*tg[1] - nrm[1]*tg[0]))
    return tangents, binormals


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=pathlib.Path)
    parser.add_argument("output", type=pathlib.Path)
    parser.add_argument("--board-offset-y", type=float, default=0.0,
                        help="vertical adjustment for SkateBoard/Truck/Wheel material geometry")
    parser.add_argument("--skater-offset-y", type=float, default=0.0,
                        help="vertical adjustment for the CAS skater, leaving board parts fixed")
    parser.add_argument("--skater-yaw-degrees", type=float, default=0.0,
                        help="rotate CAS skater around Y without rotating the board parts")
    parser.add_argument("--skinned-character", action="store_true",
                        help="write S3SKTR04: character only, with skin joints and weights")
    parser.add_argument('--rx2-model-root', type=pathlib.Path,
                        help='owned cas_db model root with per-slot folders, for UV1 omitted by older GLBs')
    parser.add_argument('--rx2-parser-dir', type=pathlib.Path,
                        help='read-only existing parser directory containing rx2_skeleton.py')
    parser.add_argument('--native-frames',action='store_true',help='S3SKTR05: original RX2 tangent/binormal streams, full float precision')
    parser.add_argument('--derive-missing-frames',action='store_true',help='with --native-frames: derive T/B (from authored triangles + UVs) for a mesh whose RX2 has no tangent frame instead of refusing; reported as DERIVED_FRAMES')
    args = parser.parse_args()
    if bool(args.rx2_model_root) != bool(args.rx2_parser_dir):
        parser.error('--rx2-model-root and --rx2-parser-dir must be supplied together')
    if args.native_frames and not (args.skinned_character and args.rx2_model_root):
        parser.error('--native-frames requires --skinned-character and explicit RX2 inputs')
    if args.native_frames and (args.skater_offset_y != 0.0 or args.skater_yaw_degrees != 0.0):
        parser.error('--native-frames retail inverse binds currently require zero skater offset/yaw')
    native_models = {}
    retail_joints = []
    retail_joint_index = {}
    if args.rx2_parser_dir:
        sys.path.insert(0,str(args.rx2_parser_dir.resolve()))
        import rx2_skeleton
    skin_rows = []          # per exported vertex: (joints[4], weights[4])
    derived_frames = []     # (material, vertex count) of meshes whose T/B were derived (--derive-missing-frames)
    skin_joint_nodes = None  # node indices of the single exported skin
    blob = args.input.read_bytes()
    if len(blob) < 20 or blob[:4] != b"glTF":
        raise SystemExit("input is not a GLB")
    version, total = struct.unpack_from("<II", blob, 4)
    if version != 2 or total != len(blob):
        raise SystemExit("only complete glTF 2 GLB files are supported")
    off = 12
    doc = binary = None
    while off < total:
        size, kind = struct.unpack_from("<II", blob, off)
        off += 8
        chunk = blob[off:off+size]
        if len(chunk) != size:
            raise SystemExit("truncated GLB chunk")
        off += size
        if kind == 0x4E4F534A:
            doc = json.loads(chunk.rstrip(b" \0\t\r\n"))
        elif kind == 0x004E4942:
            binary = chunk
    if doc is None or binary is None:
        raise SystemExit("GLB requires JSON and embedded BIN chunks")
    if any("uri" in image for image in doc.get("images", [])):
        raise SystemExit("GLB with external image URIs is unsupported; use embedded textures")

    def accessor(index):
        a = doc["accessors"][index]
        if "sparse" in a:
            raise SystemExit("sparse GLB accessors are unsupported")
        view = doc["bufferViews"][a["bufferView"]]
        code, comp_size = COMPONENTS[a["componentType"]]
        width = WIDTHS[a["type"]]
        stride = view.get("byteStride", width * comp_size)
        start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        fmt = "<" + code * width
        return [struct.unpack_from(fmt, binary, start + i * stride)
                for i in range(a["count"])], a["type"]

    images = []
    for image in doc.get("images", []):
        view = doc["bufferViews"][image["bufferView"]]
        raw = binary[view.get("byteOffset", 0):view.get("byteOffset", 0) + view["byteLength"]]
        rgba = Image.open(__import__("io").BytesIO(raw)).convert("RGBA")
        images.append(rgba)

    vertices, indices, materials, textures = [], [], [], []
    texture_ids = {}

    def material_for(index):
        src = doc.get("materials", [])[index] if index is not None else {}
        pbr = src.get("pbrMetallicRoughness", {})
        factor = tuple(pbr.get("baseColorFactor", (1, 1, 1, 1)))
        info = pbr.get("baseColorTexture")
        tex_id = 0
        if info:
            if "KHR_texture_transform" in info.get("extensions", {}):
                raise SystemExit("KHR_texture_transform requires baking before conversion")
            image_id = doc["textures"][info["index"]].get("source")
            if image_id is None:
                raise SystemExit("texture extension without a core image source is unsupported")
            key = (image_id, factor)
            if key not in texture_ids:
                image = images[image_id].copy()
                if factor != (1, 1, 1, 1):
                    from PIL import ImageChops
                    bands = image.split()
                    image = Image.merge("RGBA", tuple(ImageChops.multiply(band, Image.new("L", band.size, round(max(0, min(1, f))*255)))
                                                        for band, f in zip(bands, factor)))
                texture_ids[key] = len(textures) + 1
                textures.append((f"{src.get('name', 'material')}_base", image))
            tex_id = texture_ids[key]
        else:
            color = tuple(round(max(0, min(1, x))*255) for x in factor)
            image = Image.new("RGBA", (1, 1), color)
            key = ("factor", color)
            if key not in texture_ids:
                texture_ids[key] = len(textures) + 1
                textures.append((f"{src.get('name', 'material')}_factor", image))
            tex_id = texture_ids[key]
        alpha = {"OPAQUE": 0, "MASK": 1, "BLEND": 2}.get(src.get("alphaMode", "OPAQUE"))
        if alpha is None:
            raise SystemExit(f"unsupported alpha mode {src.get('alphaMode')}")
        materials.append((src.get("name", f"material_{index or 0}"), tex_id, alpha, float(src.get("alphaCutoff", 0.5))))
        return len(materials)

    # Version 1 intentionally exports scene nodes without a skin. Those
    # unskinned meshes are the user's assembled CAS static preview; the
    # skinned duplicates need a recovered pose/animation path.
    scene = doc["scenes"][doc.get("scene", 0)]
    world_by_node = [None] * len(doc.get("nodes", []))

    def visit(node_index, parent):
        node = doc["nodes"][node_index]
        world = mul(parent, node_matrix(node))
        world_by_node[node_index] = world
        if "mesh" in node:
            mesh = doc["meshes"][node["mesh"]]
            skin = doc.get("skins", [])[node["skin"]] if "skin" in node else None
            inverse_bind = None
            joint_world = None
            if skin:
                joints = skin["joints"]
                inverse_bind = accessor(skin["inverseBindMatrices"])[0]
                if len(joints) != len(inverse_bind):
                    raise SystemExit("skin joint and inverse-bind counts differ")
                joint_world = []
                for joint_node, inverse in zip(joints, inverse_bind):
                    if world_by_node[joint_node] is None:
                        raise SystemExit("skin joint is outside the selected scene")
                    joint_world.append(mul(world_by_node[joint_node], list(inverse)))
            if args.skinned_character:
                nonlocal_state["skin"] = skin
            for primitive in mesh.get("primitives", []):
                if args.skinned_character:
                    src_material = doc.get("materials", [])[primitive["material"]] if "material" in primitive else {}
                    if src_material.get("name", "").startswith("Retail_Skate"):
                        continue
                    if not skin:
                        raise SystemExit("--skinned-character requires skinned character primitives")
                if primitive.get("mode", 4) != 4:
                    raise SystemExit("only triangle-list primitives are supported")
                attrs = primitive["attributes"]
                if "POSITION" not in attrs:
                    continue
                pos, _ = accessor(attrs["POSITION"])
                norm = accessor(attrs["NORMAL"])[0] if "NORMAL" in attrs else [(0, 1, 0)] * len(pos)
                uv = accessor(attrs["TEXCOORD_0"])[0] if "TEXCOORD_0" in attrs else [(0, 0)] * len(pos)
                secondary = accessor(attrs['TEXCOORD_1'])[0] if 'TEXCOORD_1' in attrs else None
                material_name = doc.get('materials', [])[primitive['material']].get('name', '') if 'material' in primitive else ''
                local_indices = [row[0] for row in accessor(primitive['indices'])[0]] if 'indices' in primitive else list(range(len(pos)))
                native = None
                if (secondary is None or args.native_frames) and args.rx2_model_root and material_name.startswith('Retail_'):
                    slot = material_name.removeprefix('Retail_')
                    if slot not in native_models:
                        sources = list((args.rx2_model_root/slot).glob('*.rx2'))
                        if len(sources) != 1:
                            raise ValueError(f'{slot}: expected one explicit RX2 source, got {len(sources)}')
                        parsed = rx2_skeleton.parse_rx2(str(sources[0]))
                        meshes = [m for m in parsed['meshes'] if m.get('positions') and m.get('indices')]
                        if len(meshes) != 1:
                            raise ValueError(f'{slot}: ambiguous RX2 mesh')
                        native_models[slot] = (parsed, meshes[0])
                        for bone in parsed['bones']:
                            key = bone['name'].upper()
                            if key not in retail_joint_index:
                                retail_joint_index[key] = len(retail_joints)
                                retail_joints.append(bone)
                    native_model, native = native_models[slot]
                secondary = secondary_uvs(uv, secondary, native, local_indices, material_name)
                if args.native_frames:
                    if native is not None and args.derive_missing_frames and (len(native.get('tangents',[]))!=len(pos) or len(native.get('binormals',[]))!=len(pos)):
                        native = dict(native)
                        native['tangents'], native['binormals'] = derive_frames(pos, uv, local_indices)
                        derived_frames.append((material_name, len(pos)))
                    if native is None or len(native.get('tangents',[]))!=len(pos) or len(native.get('binormals',[]))!=len(pos):
                        raise ValueError('Missing authored frame '+material_name)
                    if list(local_indices)!=list(native['indices']) or [struct.pack('<2f',*v) for v in uv]!=[struct.pack('<2f',*v) for v in native['uvs']]:
                        raise ValueError('Authored frame source topology/UV mismatch '+material_name)
                if skin:
                    if "JOINTS_0" not in attrs or "WEIGHTS_0" not in attrs:
                        raise SystemExit("skinned primitive is missing JOINTS_0 or WEIGHTS_0")
                    joints, _ = accessor(attrs["JOINTS_0"])
                    weights, _ = accessor(attrs["WEIGHTS_0"])
                    if len(joints) != len(pos) or len(weights) != len(pos):
                        raise SystemExit("skin attributes do not match position count")
                mat = material_for(primitive.get("material"))
                base = len(vertices)
                for i, (p, n, t) in enumerate(zip(pos, norm, uv)):
                    if skin:
                        wp = [0.0, 0.0, 0.0]
                        wn = [0.0, 0.0, 0.0]
                        wt = [0.0]*3; wb = [0.0]*3
                        total = 0.0
                        for joint_index, weight in zip(joints[i], weights[i]):
                            weight = max(0.0, float(weight))
                            if weight == 0.0:
                                continue
                            if joint_index >= len(joint_world):
                                raise SystemExit("skin joint index is outside the skin")
                            matrix = joint_world[joint_index]
                            point = transform_point(matrix, p)
                            normal = transform_normal(matrix, n)
                            if args.native_frames:
                                tangent = transform_direction(matrix,native['tangents'][i])
                                binormal = transform_direction(matrix,native['binormals'][i])
                            for axis in range(3):
                                wp[axis] += point[axis] * weight
                                wn[axis] += normal[axis] * weight
                                if args.native_frames:
                                    wt[axis] += tangent[axis]*weight
                                    wb[axis] += binormal[axis]*weight
                            total += weight
                        if total <= 1.0e-8:
                            raise SystemExit("skinned vertex has no nonzero weights")
                        wp = tuple(value / total for value in wp)
                        wn = transform_normal(identity, wn)
                        if args.native_frames:
                            wt = tuple(x/total for x in wt); wb = tuple(x/total for x in wb)
                    else:
                        wp = transform_point(world, p)
                        wn = transform_normal(world, n)
                    v = [0.0] * 14
                    is_board_part = materials[mat - 1][0].startswith("Retail_Skate")
                    if is_board_part:
                        wp = (wp[0], wp[1] + args.board_offset_y, wp[2])
                    else:
                        yaw = math.radians(args.skater_yaw_degrees)
                        c, s = math.cos(yaw), math.sin(yaw)
                        wp = (c * wp[0] + s * wp[2], wp[1] + args.skater_offset_y,
                              -s * wp[0] + c * wp[2])
                        wn = (c * wn[0] + s * wn[2], wn[1], -s * wn[0] + c * wn[2])
                        if args.native_frames:
                            wt = (c*wt[0]+s*wt[2],wt[1],-s*wt[0]+c*wt[2])
                            wb = (c*wb[0]+s*wb[2],wb[1],-s*wb[0]+c*wb[2])
                    v[0:3] = wp
                    v[3:6] = wt if args.native_frames else wn
                    v[6:8] = t
                    # Reuse the existing 56-byte vertex's lightmap_uv storage:
                    # for character meshes it is the signed secondary UV stream.
                    v[8:10] = secondary[i]
                    v[10] = mat
                    v[11:13] = (0.0, 0.0)
                    if args.native_frames: v[11:14] = wb
                    vertices.append(v)
                    if args.skinned_character:
                        if args.native_frames:
                            if native is None or len(native.get('skin_bones', [])) != len(pos) or len(native.get('skin_weights', [])) != len(pos):
                                raise ValueError('Missing authored RX2 skin '+material_name)
                            source_bones = native_model['bones']
                            pairs = [(retail_joint_index[source_bones[int(j)]['name'].upper()], max(0.0, float(w)))
                                     for j, w in zip(native['skin_bones'][i], native['skin_weights'][i])]
                        else:
                            pairs = [(int(j), max(0.0, float(w))) for j, w in zip(joints[i], weights[i])]
                        total_w = sum(w for _, w in pairs)
                        if total_w <= 1.0e-8:
                            raise ValueError('RX2 skin vertex has no nonzero weights '+material_name)
                        skin_rows.append(([j if w > 0.0 else 0 for j, w in pairs], [w / total_w for _, w in pairs]))
                if "indices" in primitive:
                    inds, _ = accessor(primitive["indices"])
                    local = [i[0] for i in inds]
                else:
                    local = list(range(len(pos)))
                if len(local) % 3:
                    raise SystemExit("triangle primitive index count is not divisible by three")
                indices.extend(base + i for i in local)
        for child in node.get("children", []):
            visit(child, world)

    identity = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]
    nonlocal_state = {"skin": None}
    for root in scene["nodes"]:
        visit(root, identity)
    if not vertices or not indices:
        raise SystemExit("no unskinned triangle mesh found in the selected scene")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("wb") as out:
        magic = b'S3SKTR06' if args.native_frames else b"S3SKTR04" if args.skinned_character else b"S3SKTR01"
        out.write(struct.pack("<8sIIII", magic, len(vertices), len(indices), len(materials), len(textures)))
        for v in vertices:
            if args.native_frames: out.write(struct.pack('<10fI3f',*v[:10],int(v[10]),*v[11:14]))
            else: out.write(struct.pack("<10fI2f4b", *v[:10], int(v[10]), *v[11:13], 0, 0, 0, 0))
        out.write(struct.pack(f"<{len(indices)}I", *indices))
        for name, albedo, alpha, cutoff in materials:
            raw = name.encode("utf-8")
            if len(raw) > 65535:
                raise SystemExit("material name too long")
            out.write(struct.pack("<H", len(raw)) + raw + struct.pack("<IIf", albedo, alpha, cutoff))
        for name, image in textures:
            raw_name = name.encode("utf-8")
            rgba = image.tobytes()
            out.write(struct.pack("<H", len(raw_name)) + raw_name)
            out.write(struct.pack("<III", image.width, image.height, len(rgba)))
            out.write(rgba)
        if args.skinned_character:
            skin = nonlocal_state["skin"]
            if skin is None or len(skin_rows) != len(vertices):
                raise SystemExit("skinned character export needs one skin covering every vertex")
            if args.native_frames:
                joint_count = len(retail_joints)
                out.write(struct.pack("<I", joint_count))
                for bone in retail_joints:
                    raw = bone['name'].encode('utf-8')
                    parent_name = bone.get('parent_name')
                    parent_joint = retail_joint_index.get(parent_name.upper(), -1) if parent_name else -1
                    out.write(struct.pack("<H", len(raw)) + raw + struct.pack("<i", parent_joint))
                for bone in retail_joints:
                    # RX2 matrices are row-vector/row-major. Writing their rows
                    # directly produces the equivalent column-vector Mat4 used by C++.
                    flat = [lane for row in bone['ibp_matrix'] for lane in row]
                    out.write(struct.pack('<16f', *flat))
            else:
                joint_nodes = skin["joints"]
                parent_of = {}
                for index, node in enumerate(doc["nodes"]):
                    for child in node.get("children", []):
                        parent_of[child] = index
                joint_count = len(joint_nodes)
                out.write(struct.pack("<I", joint_count))
                for node_index in joint_nodes:
                    raw = doc["nodes"][node_index].get("name", "").encode("utf-8")
                    parent = parent_of.get(node_index)
                    parent_joint = joint_nodes.index(parent) if parent in joint_nodes else -1
                    out.write(struct.pack("<H", len(raw)) + raw + struct.pack("<i", parent_joint))
            for joints4, weights4 in skin_rows:
                if any(j >= joint_count or j > 255 for j in joints4):
                    raise SystemExit("skin joint index outside the exported joint table")
                out.write(struct.pack("<4B4f", *joints4, *weights4))
    for material_name, count in derived_frames:
        print(f"DERIVED_FRAMES {args.output.name} {material_name} vertices={count}")
    print(f"SKATER_BUNDLE {args.output} vertices={len(vertices)} triangles={len(indices)//3} materials={len(materials)} textures={len(textures)} static_pose=1")


if __name__ == "__main__":
    try:
        main()
    except (KeyError, IndexError, struct.error, ValueError) as exc:
        print(f"ERROR: malformed or unsupported GLB: {exc}", file=sys.stderr)
        raise SystemExit(1)
