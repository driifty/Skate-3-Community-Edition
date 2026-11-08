#!/usr/bin/env python
"""Export the retail ICELITE camera-shake takes to private/replay/shake.txt.

Source: data/scene/ICELite.bin inside big/scene.big (read with the Rust tree's
tools/owned_game/big.py, imported read-only).  Format recovered from the TU3 xex:
  ICELITEManager::LoadCameraSet 82C8DCB0, ICELITETakeData::PlatEndianSwap 82C87B90 /
  ComputeActualSize 82C87E80, ICELITETake::SetDataPointers 82C88508,
  ICEElementDesc::Init 82C8E860 / GetValue 82C8EA70 / GetRawInt 82C8E950.

File (little endian):
  u32 0x80000000, u32 size, then context sets:
    u32 context key (0x80000002 = context 1000 "Shake"), u32 size, entries:
      u32 1, u32 entrySize (bytes after the first 8), u32 sceneHash, u32 numTakes, takes...
  Group k (file order) is shake type k (RegisterShakeData 82C8A658 maps group index -> mShakeTakes[k]).
  ICELITETakeData: 0x9C byte header (Next, Prev, Group, f32 Length, u32 Allocated,
  34 x {u16 nIntervals, u16 nKeys}); then u16 key-index arrays (max(nI-2,0) per channel),
  u16 parameter arrays (max(nI-1,0)), 4-aligned element blocks (bit packed, MSB first).
  Shake channel = 33 (SHAKE_DATA), elements 78..83 = QUAT_X/Y/Z, POS_X/Y/Z, 16 bit
  quantised floats in [-1, 1] default 0.  Frame i = key i; UpdateShake plays at 30 fps.

Usage:  python -B export_shake.py [scene.big] [out shake.txt]
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

sys.dont_write_bytecode = True

ROOT = Path(__file__).resolve().parents[3]  # ...\Native build
DEF_BIG = ROOT / "skate 3 data" / "game" / "data" / "big" / "scene.big"
DEF_OUT = ROOT / "skate 3 cpp" / "private" / "replay" / "shake.txt"
RUST_TOOLS = ROOT / "skate 3 recomp"  # package root: owned_game lives in tools/ and imports tools.*

SHAKE_NAMES = [
    "Default", "HandheldBig", "HandheldSmall", "Jog", "RunFast", "RunLow", "Still",
    "StrafeRight", "WalkBack", "WalkFast", "WalkForward", "WalkGetUp", "WalkLow", "WalkSlow",
]
SHAKE_CHANNEL = 33
FIRST_SHAKE_ELEMENT = 78  # QUAT_X QUAT_Y QUAT_Z POS_X POS_Y POS_Z
N_ELEMENTS = 6
BITS = 16
FPS = 30.0
SHAKE_CONTEXT_KEY = 0x80000002


def f32(x: float) -> float:
    return struct.unpack("<f", struct.pack("<f", x))[0]


def quant_params(vmin: float, vdef: float, vmax: float, bits: int):
    """ICEElementDesc::Init 82C8E860, dataType 3 (all float32 maths)."""
    range_hi = f32(vmax - vdef)
    range_lo = f32(vdef - vmin)
    maxcode = f32(float((1 << bits) - 1))
    v10 = f32(f32(range_hi * maxcode) / f32(vmax - vmin))
    v11 = float(int(v10))
    if v11 > v10:
        v11 = f32(v11 - 1.0)
    if f32(v10 - v11) >= 0.5:
        v11 = f32(v11 + 1.0)
    slots_hi = v11
    slots_lo = f32(maxcode - slots_hi)
    return range_hi, range_lo, slots_hi, slots_lo


QUANT = quant_params(-1.0, 0.0, 1.0, BITS)


def decode(raw: int, default: float = 0.0) -> float:
    """ICEElementDesc::GetValue 82C8EA70, dataType 3."""
    range_hi, range_lo, slots_hi, slots_lo = QUANT
    d = f32(float(raw) - slots_lo)
    if d < 0.0 and slots_lo > 0.0:
        return f32(f32(f32(range_lo * d) / slots_lo) + default)
    if d > 0.0 and slots_hi > 0.0:
        return f32(f32(f32(range_hi * d) / slots_hi) + default)
    return default


def raw_int(block: bytes, index: int, bits: int = BITS) -> int:
    """ICELITEElementDesc::GetRawInt 82C8E950: MSB-first bit stream."""
    start = bits * index
    end = start + bits
    value = 0
    for bit in range(start, end):
        value = (value << 1) | ((block[bit >> 3] >> (7 - (bit & 7))) & 1)
    return value


def load_scene_bin(big_path: Path) -> bytes:
    sys.path.insert(0, str(RUST_TOOLS))
    from tools.owned_game.big import BigArchive  # noqa: E402  (read-only import)

    archive = BigArchive(big_path)
    for entry in archive.entries:
        if entry.path.lower() == "data/scene/icelite.bin":
            return archive.read(entry)
    raise SystemExit("data/scene/ICELite.bin not found in " + str(big_path))


def parse_take(data: bytes, off: int, entry_end: int):
    """Return (frames, [N][6] floats) or None when the take has no shake channel."""
    length = struct.unpack_from("<f", data, off + 12)[0]
    counts = [struct.unpack_from("<HH", data, off + 20 + 4 * c) for c in range(34)]  # (nIntervals, nKeys)
    if counts[SHAKE_CHANNEL][1] == 0:
        return length, 0, None
    for c, (ni, nk) in enumerate(counts):
        if c != SHAKE_CHANNEL and (ni or nk):
            raise SystemExit(f"unexpected keys on channel {c} in a shake take")
    ni, nk = counts[SHAKE_CHANNEL]
    key_idx = sum(max(n - 2, 0) for n, _ in counts)
    params = sum(max(n - 1, 0) for n, _ in counts)
    p_idx = off + 0x9C
    p_par = (p_idx + 2 * key_idx + 1) & ~1
    p_el = (p_par + 2 * params + 3) & ~3
    block = ((BITS * nk + 31) >> 3) & ~3
    size = (p_el - off) + N_ELEMENTS * block
    if off + size != entry_end:
        raise SystemExit(f"take size mismatch: computed {size}, entry has {entry_end - off}")
    if ni != nk - 1:
        raise SystemExit("shake take has non-contiguous intervals; unexpected")
    elems = [data[p_el + e * block:p_el + (e + 1) * block] for e in range(N_ELEMENTS)]
    frames = [[decode(raw_int(elems[e], i)) for e in range(N_ELEMENTS)] for i in range(nk)]
    return length, nk, frames


def main() -> None:
    big = Path(sys.argv[1]) if len(sys.argv) > 1 else DEF_BIG
    out = Path(sys.argv[2]) if len(sys.argv) > 2 else DEF_OUT
    data = load_scene_bin(big)
    u32 = lambda o: struct.unpack_from("<I", data, o)[0]
    pos = 8
    groups = []
    while pos < len(data):
        key, size = u32(pos), u32(pos + 4)
        p, end = pos + 8, pos + 8 + size
        if key == SHAKE_CONTEXT_KEY:
            while p < end:
                esz, ntakes = u32(p + 4), u32(p + 12)
                if ntakes != 1:
                    raise SystemExit("group with %d takes; unexpected" % ntakes)
                groups.append(parse_take(data, p + 16, p + 8 + esz))
                p += esz + 8
        pos = end
    lines = ["# Skate 3 TU3 camera shake takes (ICELite.bin context 1000). Per frame: qx qy qz px py pz",
             "# elements 78..83; frame i = key i; UpdateShake 82C8AF50 plays idx=floor(t*freq*30) mod N, lerp i, i+1",
             "# take <index> <name> <frames N> <length seconds = N/30>"]
    for idx, (hdr_len, n, frames) in enumerate(groups):
        name = SHAKE_NAMES[idx] if idx < len(SHAKE_NAMES) else f"Type{idx}"
        if frames is None:
            continue  # type 0 'Default' has no recorded data (UpdateShake uses procedural noise)
        lines.append(f"take {idx} {name} {n} {n / FPS:.6f}")
        for fr in frames:
            lines.append(" ".join(f"{v:.9g}" for v in fr))
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines) + "\n", encoding="ascii")
    print(f"wrote {out}: {sum(1 for g in groups if g[2] is not None)} takes of {len(groups)} groups")


if __name__ == "__main__":
    main()
