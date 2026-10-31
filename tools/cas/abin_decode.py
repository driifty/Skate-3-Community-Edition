"""Owned-tool corrections around the read-only reference ABIN reader.

See research/FINGERS_AND_HAND_POSES.md for evidence and numeric limits.
The packing is data-validated; Python trig is not the Xbox VMX math backend.
"""
import math


def packed_quaternion(word):
    yaw = ((word >> 21) & 2047) * (2 * math.pi / 2047) - math.pi
    pitch = ((word >> 11) & 1023) * (math.pi / 1023) - math.pi / 2
    radius = (word & 2047) / 2047
    cp = math.cos(pitch)
    return (math.cos(yaw) * cp * radius, math.sin(yaw) * cp * radius,
            math.sin(pitch) * radius, math.sqrt(1 - radius * radius))


def configure(reference):
    # Process-local hook only: never edit the shared Rust/Python reference.
    reference._raw_quat_decompress = packed_quaternion


def require_modern_cas(bank, clip):
    if bank.hierarchy.num_bones not in (131, 148):
        raise ValueError('Unsupported CAS hierarchy')
    for part in clip.parts:
        if not part.csize:
            continue
        # The reference routes these parts positionally. Reject mismatched
        # channel partitions instead of silently overlapping finger joints.
        hp = bank.hierarchy.parts[part.table_index]
        if hp.sqt_offset >= 66:
            continue  # This cache exports body/board/fingers only; face routing is separate.
        if part.channel_count != hp.total_bone_count:
            raise ValueError(f'Clip/hierarchy channel mismatch at part {part.table_index}')
