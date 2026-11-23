"""DualShock 3 / DualShock 4 / DualSense input reports, read as RPCS3's handlers read them: port of src/input/ps_pads.cpp.

Pure functions on report bytes (no device access), so the tests feed them synthetic reports. Only the input side: the
launcher never sends rumble or LED reports (the game does).
"""
from __future__ import annotations

from dataclasses import dataclass, field
from enum import Enum, IntEnum


class Model(Enum):
    ds3 = "ds3"
    ds4 = "ds4"
    dualsense = "dualsense"


class Key(IntEnum):
    """Key codes shared by the three handlers; each handler names its own subset (BUTTON_NAMES). Values are 0..255."""
    none = 0
    triangle = 1; circle = 2; cross = 3; square = 4; left = 5; right = 6; up = 7; down = 8; r1 = 9; r2 = 10; r3 = 11
    start = 12; select = 13; ps_button = 14; touch_pad = 15; touch_left = 16; touch_right = 17; touch_up = 18; touch_down = 19
    l1 = 20; l2 = 21; l3 = 22; mic = 23; fn_l = 24; fn_r = 25; paddle_lb = 26; paddle_rb = 27
    ls_x_neg = 28; ls_x_pos = 29; ls_y_pos = 30; ls_y_neg = 31; rs_x_neg = 32; rs_x_pos = 33; rs_y_pos = 34; rs_y_neg = 35


KEY_COUNT = 36


@dataclass
class State:
    values: list[int] = field(default_factory=lambda: [0] * KEY_COUNT)
    battery_percent: int = -1  # -1 unknown
    cable: bool = False        # wired / charging
    edge: bool = False         # DualSense Edge (FN / back paddles present)


DEVICE_IDS = {
    Model.ds3: ((0x054C, 0x0268),),
    Model.ds4: ((0x054C, 0x05C4), (0x054C, 0x09CC), (0x054C, 0x0BA0), (0x0C12, 0x0E20)),
    Model.dualsense: ((0x054C, 0x0CE6), (0x054C, 0x0DF2)),
}
K = Key
BUTTON_NAMES: dict[Model, tuple[tuple[Key, str], ...]] = {  # RPCS3's button_list names (index 0 = "" = unbound)
    Model.ds3: ((K.none, ""), (K.triangle, "Triangle"), (K.circle, "Circle"), (K.cross, "Cross"), (K.square, "Square"),
                (K.left, "Left"), (K.right, "Right"), (K.up, "Up"), (K.down, "Down"), (K.r1, "R1"), (K.r2, "R2"), (K.r3, "R3"),
                (K.start, "Start"), (K.select, "Select"), (K.ps_button, "PS Button"), (K.l1, "L1"), (K.l2, "L2"), (K.l3, "L3"),
                (K.ls_x_neg, "LS X-"), (K.ls_x_pos, "LS X+"), (K.ls_y_pos, "LS Y+"), (K.ls_y_neg, "LS Y-"),
                (K.rs_x_neg, "RS X-"), (K.rs_x_pos, "RS X+"), (K.rs_y_pos, "RS Y+"), (K.rs_y_neg, "RS Y-")),
    Model.ds4: ((K.none, ""), (K.triangle, "Triangle"), (K.circle, "Circle"), (K.cross, "Cross"), (K.square, "Square"),
                (K.left, "Left"), (K.right, "Right"), (K.up, "Up"), (K.down, "Down"), (K.r1, "R1"), (K.r2, "R2"), (K.r3, "R3"),
                (K.start, "Options"), (K.select, "Share"), (K.ps_button, "PS Button"), (K.touch_pad, "Touch Pad"),
                (K.touch_left, "Touch Left"), (K.touch_right, "Touch Right"), (K.touch_up, "Touch Up"), (K.touch_down, "Touch Down"),
                (K.l1, "L1"), (K.l2, "L2"), (K.l3, "L3"), (K.ls_x_neg, "LS X-"), (K.ls_x_pos, "LS X+"), (K.ls_y_pos, "LS Y+"),
                (K.ls_y_neg, "LS Y-"), (K.rs_x_neg, "RS X-"), (K.rs_x_pos, "RS X+"), (K.rs_y_pos, "RS Y+"), (K.rs_y_neg, "RS Y-")),
    Model.dualsense: ((K.none, ""), (K.triangle, "Triangle"), (K.circle, "Circle"), (K.cross, "Cross"), (K.square, "Square"),
                      (K.left, "Left"), (K.right, "Right"), (K.up, "Up"), (K.down, "Down"), (K.r1, "R1"), (K.r2, "R2"), (K.r3, "R3"),
                      (K.start, "Options"), (K.select, "Share"), (K.ps_button, "PS Button"), (K.mic, "Mic"), (K.touch_pad, "Touch Pad"),
                      (K.touch_left, "Touch Left"), (K.touch_right, "Touch Right"), (K.touch_up, "Touch Up"),
                      (K.touch_down, "Touch Down"), (K.l1, "L1"), (K.l2, "L2"), (K.l3, "L3"), (K.ls_x_neg, "LS X-"),
                      (K.ls_x_pos, "LS X+"), (K.ls_y_pos, "LS Y+"), (K.ls_y_neg, "LS Y-"), (K.rs_x_neg, "RS X-"),
                      (K.rs_x_pos, "RS X+"), (K.rs_y_pos, "RS Y+"), (K.rs_y_neg, "RS Y-"), (K.fn_l, "FN L"), (K.fn_r, "FN R"),
                      (K.paddle_lb, "LB"), (K.paddle_rb, "RB")),
}
DEVICE_PREFIX = {Model.ds3: "DS3 Pad #", Model.ds4: "DS4 Pad #", Model.dualsense: "DualSense Pad #"}
HANDLER_NAME = {Model.ds3: "DualShock 3", Model.ds4: "DualShock 4", Model.dualsense: "DualSense"}
DS3_FEATURE_IDS = (0xF2, 0x00)  # the DualShock 3 feature report ids tried in order on Windows (DsHidMini SXS mode)


def model_for(vendor: int, product: int) -> Model | None:
    for model, ids in DEVICE_IDS.items():
        if (vendor, product) in ids:
            return model
    return None


def full_mode_feature(model: Model) -> int:
    """The feature report that switches a Bluetooth pad from its reduced report to full reports."""
    return 0x09 if model is Model.dualsense else 0x02


_CRC_TABLE: list[int] = []
for _i in range(256):
    _c = _i
    for _ in range(8):
        _c = (0xEDB88320 ^ (_c >> 1)) if _c & 1 else _c >> 1
    _CRC_TABLE.append(_c)


def bt_crc32(header: int, data: bytes) -> int:
    """CRC-32 (zlib polynomial) over a one-byte Bluetooth header (0xA1 input, 0xA2 output, 0xA3 feature) and the data."""
    crc = 0xFFFFFFFF
    crc = _CRC_TABLE[(crc ^ header) & 0xFF] ^ (crc >> 8)
    for byte in data:
        crc = _CRC_TABLE[(crc ^ byte) & 0xFF] ^ (crc >> 8)
    return ~crc & 0xFFFFFFFF


def _le32(b: bytes, at: int) -> int:
    return int.from_bytes(b[at:at + 4], "little")


def _half(distance: float) -> int:
    """RPCS3's stick split: each half-axis |v - 127.5| * 2 clamped to 0..255."""
    return int(min(max(distance * 2.0, 0.0), 255.0))


def _stick(s: State, neg_x: Key, pos_x: Key, pos_y: Key, neg_y: Key, x: int, y: int) -> None:
    s.values[neg_x] = _half(127.5 - x)
    s.values[pos_x] = _half(x - 127.5)
    s.values[pos_y] = _half(127.5 - y)  # raw Y grows downwards, so Y+ is up
    s.values[neg_y] = _half(y - 127.5)


def _hat(s: State, value: int) -> None:
    h = value & 0x0F
    s.values[K.up] = 255 if h in (0, 1, 7) else 0
    s.values[K.right] = 255 if 1 <= h <= 3 else 0
    s.values[K.down] = 255 if 3 <= h <= 5 else 0
    s.values[K.left] = 255 if 5 <= h <= 7 else 0


def _bit(byte: int, mask: int) -> int:
    return 255 if byte & mask else 0


def _touch(s: State, points: bytes, width: float, height: float) -> None:
    """The touchpad as a stick (the last active point, 0..255 from the pad's size, split around the centre)."""
    for p in range(0, len(points) - 3, 4):
        if points[p] & 0x80:
            continue  # inactive
        x = points[p + 1] | ((points[p + 2] & 0x0F) << 8)
        y = (points[p + 2] >> 4) | (points[p + 3] << 4)
        tx = int(min(max(x / width * 255.0, 0.0), 255.0))
        ty = int(min(max(y / height * 255.0, 0.0), 255.0))
        _stick(s, K.touch_left, K.touch_right, K.touch_up, K.touch_down, tx, ty)


def _buttons_ds4_like(s: State, b0: int, b1: int, b2: int, dualsense: bool) -> None:
    _hat(s, b0)
    s.values[K.square], s.values[K.cross], s.values[K.circle], s.values[K.triangle] = _bit(b0, 0x10), _bit(b0, 0x20), _bit(b0, 0x40), _bit(b0, 0x80)
    s.values[K.l1], s.values[K.r1] = _bit(b1, 0x01), _bit(b1, 0x02)
    s.values[K.select], s.values[K.start] = _bit(b1, 0x10), _bit(b1, 0x20)
    s.values[K.l3], s.values[K.r3] = _bit(b1, 0x40), _bit(b1, 0x80)
    s.values[K.ps_button], s.values[K.touch_pad] = _bit(b2, 0x01), _bit(b2, 0x02)
    if dualsense:
        s.values[K.mic] = _bit(b2, 0x04)
        if s.edge:
            s.values[K.fn_l], s.values[K.fn_r] = _bit(b2, 0x10), _bit(b2, 0x20)
            s.values[K.paddle_lb], s.values[K.paddle_rb] = _bit(b2, 0x40), _bit(b2, 0x80)


IGNORED, STATE, NEED_FULL_MODE = "ignored", "state", "need_full_mode"


def _parse_ds4(bluetooth: bool, r: bytes, s: State) -> str:
    o = 1  # offset of the common block's LX
    if bluetooth:
        if len(r) >= 1 and r[0] == 0x01:
            return NEED_FULL_MODE
        if len(r) < 78 or r[0] != 0x11 or bt_crc32(0xA1, r[:74]) != _le32(r, 74):
            return IGNORED
        o = 3
    elif len(r) < 64 or r[0] != 0x01:
        return IGNORED
    _stick(s, K.ls_x_neg, K.ls_x_pos, K.ls_y_pos, K.ls_y_neg, r[o], r[o + 1])
    _stick(s, K.rs_x_neg, K.rs_x_pos, K.rs_y_pos, K.rs_y_neg, r[o + 2], r[o + 3])
    _buttons_ds4_like(s, r[o + 4], r[o + 5], r[o + 6], False)
    s.values[K.l2], s.values[K.r2] = r[o + 7], r[o + 8]
    status = r[o + 29]
    s.cable = bool((status >> 4) & 1)
    s.battery_percent = min((status & 0x0F) * 10, 100)
    _touch(s, r[o + 34:o + 42], 1920.0, 942.0)
    return STATE


def _parse_dualsense(bluetooth: bool, r: bytes, s: State) -> str:
    o = 1
    if bluetooth:
        if len(r) >= 1 and r[0] == 0x01:
            return NEED_FULL_MODE
        if len(r) < 78 or r[0] != 0x31 or bt_crc32(0xA1, r[:74]) != _le32(r, 74):
            return IGNORED
        o = 2
    elif len(r) < 64 or r[0] != 0x01:
        return IGNORED
    _stick(s, K.ls_x_neg, K.ls_x_pos, K.ls_y_pos, K.ls_y_neg, r[o], r[o + 1])
    _stick(s, K.rs_x_neg, K.rs_x_pos, K.rs_y_pos, K.rs_y_neg, r[o + 2], r[o + 3])
    s.values[K.l2], s.values[K.r2] = r[o + 4], r[o + 5]
    _buttons_ds4_like(s, r[o + 7], r[o + 8], r[o + 9], True)
    _touch(s, r[o + 32:o + 40], 1920.0, 1080.0)
    status = r[o + 52]
    level, charge = status & 0x0F, status >> 4
    percent = min(level * 10 + 5, 100)
    s.cable = charge in (1, 2)
    if charge == 2:
        percent = 100
    elif charge > 2:
        percent = 0
    s.battery_percent = percent
    return STATE


def parse_ds3(b: bytes, s: State) -> bool:
    """The DualShock 3's 49-byte input block (byte 0 = report id 0x01 on the wire)."""
    if len(b) < 49:
        return False
    b0, b1, b2 = b[2], b[3], b[4]

    def pressed(down: int, index: int) -> int:  # pressure-sensitive buttons report their pressure byte
        return max(b[14 + index], 1) if down else 0

    s.values[K.select], s.values[K.l3], s.values[K.r3], s.values[K.start] = _bit(b0, 0x01), _bit(b0, 0x02), _bit(b0, 0x04), _bit(b0, 0x08)
    s.values[K.up], s.values[K.right] = pressed(b0 & 0x10, 0), pressed(b0 & 0x20, 1)
    s.values[K.down], s.values[K.left] = pressed(b0 & 0x40, 2), pressed(b0 & 0x80, 3)
    s.values[K.l2], s.values[K.r2] = b[14 + 4], b[14 + 5]
    s.values[K.l1], s.values[K.r1] = pressed(b1 & 0x04, 6), pressed(b1 & 0x08, 7)
    s.values[K.triangle], s.values[K.circle] = pressed(b1 & 0x10, 8), pressed(b1 & 0x20, 9)
    s.values[K.cross], s.values[K.square] = pressed(b1 & 0x40, 10), pressed(b1 & 0x80, 11)
    s.values[K.ps_button] = _bit(b2, 0x01)
    _stick(s, K.ls_x_neg, K.ls_x_pos, K.ls_y_pos, K.ls_y_neg, b[6], b[7])
    _stick(s, K.rs_x_neg, K.rs_x_pos, K.rs_y_pos, K.rs_y_neg, b[8], b[9])
    battery = b[30]
    levels = (0, 1, 25, 50, 75, 100)
    if battery >= 0xEE:
        s.battery_percent, s.cable = 100, True
    else:
        s.battery_percent, s.cable = (levels[battery] if battery < len(levels) else 0), False
    return True


def parse_input(model: Model, bluetooth: bool, report: bytes, state: State) -> str:
    """One input report (byte 0 = report id): IGNORED, STATE or NEED_FULL_MODE (a Bluetooth pad still sends its reduced
    report: read the feature report full_mode_feature(model) once to switch it to full reports)."""
    if model is Model.ds4:
        return _parse_ds4(bluetooth, report, state)
    if model is Model.dualsense:
        return _parse_dualsense(bluetooth, report, state)
    if len(report) >= 49 and report[0] == 0x01 and report[1] != 0xFF:
        return STATE if parse_ds3(report, state) else IGNORED
    return IGNORED


@dataclass
class Synthetic:
    """A synthetic input report's state (sticks 0..255, Y down = 255): the tests."""
    lx: int = 128; ly: int = 128; rx: int = 128; ry: int = 128; l2: int = 0; r2: int = 0
    hat: int = 8  # 0 up, clockwise, 8 none
    cross: bool = False; circle: bool = False; square: bool = False; triangle: bool = False
    l1: bool = False; r1: bool = False; l3: bool = False; r3: bool = False
    start: bool = False; select: bool = False; ps: bool = False; touch: bool = False
    battery_level: int = 8; cable: bool = False


def synthetic_report(model: Model, bluetooth: bool, s: Synthetic) -> bytes:
    face = (s.hat & 0x0F) | (0x10 if s.square else 0) | (0x20 if s.cross else 0) | (0x40 if s.circle else 0) | (0x80 if s.triangle else 0)
    shoulders = ((0x01 if s.l1 else 0) | (0x02 if s.r1 else 0) | (0x04 if s.l2 else 0) | (0x08 if s.r2 else 0) | (0x10 if s.select else 0)
                 | (0x20 if s.start else 0) | (0x40 if s.l3 else 0) | (0x80 if s.r3 else 0))
    misc = (0x01 if s.ps else 0) | (0x02 if s.touch else 0)
    if model is Model.ds4:
        r = bytearray(78 if bluetooth else 64)
        r[0], o = (0x11, 3) if bluetooth else (0x01, 1)
        r[o:o + 9] = bytes((s.lx, s.ly, s.rx, s.ry, face, shoulders, misc, s.l2, s.r2))
        r[o + 29] = (s.battery_level & 0x0F) | (0x10 if s.cable else 0)
        r[o + 34] = r[o + 38] = 0x80  # no touches
        if bluetooth:
            r[74:78] = bt_crc32(0xA1, bytes(r[:74])).to_bytes(4, "little")
        return bytes(r)
    if model is Model.dualsense:
        r = bytearray(78 if bluetooth else 64)
        r[0], o = (0x31, 2) if bluetooth else (0x01, 1)
        r[o:o + 6] = bytes((s.lx, s.ly, s.rx, s.ry, s.l2, s.r2))
        r[o + 7], r[o + 8], r[o + 9] = face, shoulders, misc
        r[o + 32] = r[o + 36] = 0x80
        r[o + 52] = (s.battery_level & 0x0F) | (0x10 if s.cable else 0)
        if bluetooth:
            r[74:78] = bt_crc32(0xA1, bytes(r[:74])).to_bytes(4, "little")
        return bytes(r)
    r = bytearray(49)
    r[0] = 0x01
    h = s.hat & 0x0F
    u, rt, d, left = h in (0, 1, 7), 1 <= h <= 3, 3 <= h <= 5, 5 <= h <= 7
    r[2] = ((0x01 if s.select else 0) | (0x02 if s.l3 else 0) | (0x04 if s.r3 else 0) | (0x08 if s.start else 0) | (0x10 if u else 0)
            | (0x20 if rt else 0) | (0x40 if d else 0) | (0x80 if left else 0))
    r[3] = ((0x01 if s.l2 else 0) | (0x02 if s.r2 else 0) | (0x04 if s.l1 else 0) | (0x08 if s.r1 else 0) | (0x10 if s.triangle else 0)
            | (0x20 if s.circle else 0) | (0x40 if s.cross else 0) | (0x80 if s.square else 0))
    r[4] = misc & 0x01
    r[6], r[7], r[8], r[9] = s.lx, s.ly, s.rx, s.ry
    held = (u, rt, d, left, s.l2 != 0, s.r2 != 0, s.l1, s.r1, s.triangle, s.circle, s.cross, s.square)
    for i, on in enumerate(held):
        r[14 + i] = 255 if on else 0
    r[18], r[19] = s.l2, s.r2
    r[30] = 0xEE if s.cable else min(s.battery_level // 2, 5)
    return bytes(r)
