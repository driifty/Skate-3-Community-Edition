"""RPCS3's pad mapping, reimplemented: port of src/input/pad_mapping.cpp.

A handler's raw input values -> the emulated PS3 pad (buttons with pressure, sticks 0..255) through a player's config
(combos, trigger thresholds, stick deadzone / anti-deadzone / multipliers / squircling, pressure intensity, analog limiter,
keyboard lerp), then the PS3 pad -> the Xbox 360 pad word the game reads (Cross = A, Circle = B, Square = X, Triangle = Y...).
The launcher uses it for the live preview ("what the game gets"); the game itself runs the C++ original.
"""
from __future__ import annotations

import math
from dataclasses import dataclass, field
from enum import Enum, IntEnum

from . import ps_pads as ps
from .pad_config import FIELDS, Handler, PadConfig, handler_name, join_buttons, split_buttons, thumb_max, trigger_max


@dataclass
class XboxPad:
    """XINPUT_GAMEPAD's layout and bits."""
    buttons: int = 0
    left_trigger: int = 0
    right_trigger: int = 0
    left_x: int = 0
    left_y: int = 0
    right_x: int = 0
    right_y: int = 0


class XBOX:
    dpad_up, dpad_down, dpad_left, dpad_right, start, back = 0x0001, 0x0002, 0x0004, 0x0008, 0x0010, 0x0020
    left_thumb, right_thumb, left_shoulder, right_shoulder, guide = 0x0040, 0x0080, 0x0100, 0x0200, 0x0400
    a, b, x, y = 0x1000, 0x2000, 0x4000, 0x8000


class Ps3Button(IntEnum):
    start = 0; select = 1; ps = 2; square = 3; cross = 4; circle = 5; triangle = 6; left = 7; down = 8; right = 9; up = 10
    r1 = 11; r2 = 12; r3 = 13; l1 = 14; l2 = 15; l3 = 16


PS3_BUTTON_COUNT = 17


@dataclass
class Ps3Pad:
    """The emulated PS3 pad: per-button pressed flag and value (pressure 0..255), sticks 0..255 (128 centre, Y 0 = up)."""
    pressed: int = 0  # bit = Ps3Button
    buttons: list[int] = field(default_factory=lambda: [0] * PS3_BUTTON_COUNT)
    lx: int = 128
    ly: int = 128
    rx: int = 128
    ry: int = 128

    def __getitem__(self, b: Ps3Button) -> int:
        return self.buttons[b]


class XInputKey(IntEnum):
    """KeyDef.native for the XInput table (XInputKeyCodes order)."""
    none = 0; a = 1; b = 2; x = 3; y = 4; left = 5; right = 6; up = 7; down = 8; lb = 9; rb = 10; ls = 11; rs = 12
    start = 13; back = 14; guide = 15; lt = 16; rt = 17; lt_pos = 18; lt_neg = 19; rt_pos = 20; rt_neg = 21
    lsx_neg = 22; lsx_pos = 23; lsy_neg = 24; lsy_pos = 25; rsx_neg = 26; rsx_pos = 27; rsy_neg = 28; rsy_pos = 29


MM_BUTTON, MM_AXIS, MM_POV = 0, 100, 200  # + 0..31 "Button N"; + axis * 2 (+1 negative): X Y Z R U V; + 0 up 1 right 2 down 3 left
KEYBOARD_UNSUPPORTED = 0x10000  # mouse movement / wheel names (no source here)


class KeyKind(Enum):
    button = "button"
    left_trigger = "left_trigger"
    right_trigger = "right_trigger"
    left_stick = "left_stick"
    right_stick = "right_stick"


@dataclass(frozen=True)
class KeyDef:
    name: str
    kind: KeyKind = KeyKind.button
    native: int = 0  # the ps.Key, XInputKey, keyboard virtual-key or MMJoystick input code


@dataclass
class KeyTable:
    handler: Handler = Handler.null
    keys: list[KeyDef] = field(default_factory=list)  # index 0 = "" (none); raw value lists are indexed like this
    thumb_max: int = 255
    trigger_max: int = 255
    trigger_min: int = 0
    kinds_from_config: bool = False  # MMJoystick: an input is a trigger / stick axis when the config binds it there


def _ps_kind(key: ps.Key) -> KeyKind:
    if key == ps.Key.l2:
        return KeyKind.left_trigger
    if key == ps.Key.r2:
        return KeyKind.right_trigger
    if key in (ps.Key.ls_x_neg, ps.Key.ls_x_pos, ps.Key.ls_y_pos, ps.Key.ls_y_neg):
        return KeyKind.left_stick
    if key in (ps.Key.rs_x_neg, ps.Key.rs_x_pos, ps.Key.rs_y_pos, ps.Key.rs_y_neg):
        return KeyKind.right_stick
    return KeyKind.button


def _ps_table(handler: Handler, model: ps.Model) -> KeyTable:
    return KeyTable(handler, [KeyDef(name, _ps_kind(key), int(key)) for key, name in ps.BUTTON_NAMES[model]])


def _xinput_table() -> KeyTable:
    B, LT, RT, LS, RS = KeyKind.button, KeyKind.left_trigger, KeyKind.right_trigger, KeyKind.left_stick, KeyKind.right_stick
    X = XInputKey
    keys = [("", B, X.none), ("A", B, X.a), ("B", B, X.b), ("X", B, X.x), ("Y", B, X.y), ("Left", B, X.left), ("Right", B, X.right),
            ("Up", B, X.up), ("Down", B, X.down), ("LB", B, X.lb), ("RB", B, X.rb), ("Back", B, X.back), ("Start", B, X.start),
            ("LS", B, X.ls), ("RS", B, X.rs), ("Guide", B, X.guide), ("LT", LT, X.lt), ("RT", RT, X.rt), ("LT+", LT, X.lt_pos),
            ("LT-", LT, X.lt_neg), ("RT+", RT, X.rt_pos), ("RT-", RT, X.rt_neg), ("LS X-", LS, X.lsx_neg), ("LS X+", LS, X.lsx_pos),
            ("LS Y+", LS, X.lsy_pos), ("LS Y-", LS, X.lsy_neg), ("RS X-", RS, X.rsx_neg), ("RS X+", RS, X.rsx_pos),
            ("RS Y+", RS, X.rsy_pos), ("RS Y-", RS, X.rsy_neg)]
    return KeyTable(Handler.xinput, [KeyDef(n, k, int(v)) for n, k, v in keys], thumb_max=32767)


def _mm_table() -> KeyTable:
    keys = [KeyDef("")]
    keys += [KeyDef(f"Button {b + 1}", KeyKind.button, MM_BUTTON + b) for b in range(32)]
    axis_names = [f"{axis}{sign}" for axis in "XYZRUV" for sign in "+-"]
    keys += [KeyDef(name, KeyKind.button, MM_AXIS + a) for a, name in enumerate(axis_names)]  # a = axis * 2 + negative
    keys += [KeyDef(name, KeyKind.button, MM_POV + p) for p, name in enumerate(("POV Up", "POV Right", "POV Down", "POV Left"))]
    return KeyTable(Handler.mm, keys, kinds_from_config=True)


def _keyboard_table() -> KeyTable:
    """Qt's key names (as RPCS3 writes them) -> Windows virtual-key codes; aliases accept the long spellings too."""
    named: list[tuple[str, int]] = [(chr(c), c) for c in range(ord("A"), ord("Z") + 1)]
    named += [(chr(c), c) for c in range(ord("0"), ord("9") + 1)]
    named += [(f"F{f}", 0x70 + f - 1) for f in range(1, 25)]
    named += [(f"Num+{n}", 0x60 + n) for n in range(10)]
    u = KEYBOARD_UNSUPPORTED
    named += [("Left", 0x25), ("Up", 0x26), ("Right", 0x27), ("Down", 0x28), ("Space", 0x20), ("Return", 0x0D), ("Enter", 0x0D),
              ("Backspace", 0x08), ("Tab", 0x09), ("Esc", 0x1B), ("Escape", 0x1B), ("Ins", 0x2D), ("Insert", 0x2D), ("Del", 0x2E),
              ("Delete", 0x2E), ("Home", 0x24), ("End", 0x23), ("PgUp", 0x21), ("Page Up", 0x21), ("PgDown", 0x22), ("Page Down", 0x22),
              ("CapsLock", 0x14), ("Caps Lock", 0x14), ("NumLock", 0x90), ("ScrollLock", 0x91), ("Pause", 0x13), ("Print", 0x2C),
              ("Shift", 0x10), ("Ctrl", 0x11), ("Alt", 0x12), ("AltGr", 0xA5), ("Meta", 0x5B), ("Shift Left", 0xA0), ("Shift Right", 0xA1),
              ("Ctrl Left", 0xA2), ("Ctrl Right", 0xA3), ("Alt Left", 0xA4), ("Alt Right", 0xA5), ("Meta Left", 0x5B), ("Meta Right", 0x5C),
              ("Menu", 0x5D), ("Num+*", 0x6A), ("Num++", 0x6B), ("Num+-", 0x6D), ("Num+.", 0x6E), ("Num+,", 0x6E), ("Num+/", 0x6F),
              ("Num+Enter", 0x0D), ("Num+Ins", 0x60), ("Num+End", 0x61), ("Num+Down", 0x62), ("Num+PgDown", 0x63), ("Num+Left", 0x64),
              ("Num+Clear", 0x65), ("Num+Right", 0x66), ("Num+Home", 0x67), ("Num+Up", 0x68), ("Num+PgUp", 0x69), ("Num+Del", 0x6E),
              (";", 0xBA), ("=", 0xBB), (",", 0xBC), ("-", 0xBD), (".", 0xBE), ("/", 0xBF), ("`", 0xC0), ("[", 0xDB), ("\\", 0xDC),
              ("]", 0xDD), ("'", 0xDE), ("#", 0xDE),
              ("Mouse Left", 0x01), ("Mouse Right", 0x02), ("Mouse Middle", 0x04), ("Mouse Back", 0x05), ("Mouse Fwd", 0x06),
              ("Mouse MLeft", u), ("Mouse MRight", u), ("Mouse MUp", u), ("Mouse MDown", u), ("Wheel Up", u), ("Wheel Down", u),
              ("Wheel Left", u), ("Wheel Right", u)]
    return KeyTable(Handler.keyboard, [KeyDef("")] + [KeyDef(n, KeyKind.button, vk) for n, vk in named])


_TABLES: dict[Handler, KeyTable] = {
    Handler.ds3: _ps_table(Handler.ds3, ps.Model.ds3), Handler.ds4: _ps_table(Handler.ds4, ps.Model.ds4),
    Handler.dualsense: _ps_table(Handler.dualsense, ps.Model.dualsense), Handler.xinput: _xinput_table(),
    Handler.mm: _mm_table(), Handler.keyboard: _keyboard_table(),
}
_EMPTY = KeyTable()


def key_table(handler: Handler) -> KeyTable:
    """The tables of the natively driven handlers (DS3, DS4, DualSense, XInput, MMJoystick, Keyboard); others get an empty one."""
    return _TABLES.get(handler, _EMPTY)


def find_key(table: KeyTable, name: str) -> int:
    """-1 when the handler has no such input."""
    if not name:
        return -1
    for i in range(1, len(table.keys)):
        if table.keys[i].name == name:
            return i
    return -1


def scaled_input(raw: float, minimum: float, maximum: float, deadzone: float = 0.0, range_: float = 255.0) -> int:
    if deadzone > 0.0 and deadzone > minimum:
        minimum = deadzone  # start smoothly at 0 past the deadzone
    if maximum <= minimum:
        return 0
    v = (min(max(raw, minimum), maximum) - minimum) / (maximum - minimum)
    return int(range_ * v)


def normalize_stick_deadzone(in_x: int, in_y: int, deadzone: int, anti_deadzone: int, thumb: int) -> tuple[int, int]:
    """(x, y) in -255..255 with Y up; deadzone / anti-deadzone in the handler's thumb units. Returns 0..255, Y up = 255."""
    x, y = in_x / 255.0, in_y / 255.0
    magnitude = min(math.sqrt(x * x + y * y), 1.0)
    if magnitude > 0.0:
        dz, adz = deadzone / thumb, anti_deadzone / thumb
        if dz <= 0.0 or magnitude > dz:
            position = adz + (1.0 - adz) * ((magnitude - dz) / (1.0 - dz)) if dz < 1.0 else adz
        else:
            position = adz * (magnitude / dz)
        scale = position / magnitude
        x *= scale
        y *= scale

    def axis(v: float) -> int:
        return int(min(max((v + 1.0) * (255.0 / 2.0), 0.0), 255.0))

    return axis(x), axis(y)


def convert_to_squircle_point(in_x: int, in_y: int, factor: int) -> tuple[int, int]:
    x, y = (in_x - 127.5) / 127.5, (in_y - 127.5) / 127.5
    angle = math.atan2(y, x)
    distance = min(1.0, math.sqrt(x * x + y * y))
    length = (1.0 + math.sin(2.0 * angle) ** 2 / (factor / 1000.0)) * distance

    def out(v: float) -> int:
        return int(min(max(round((v + 1.0) * 127.5), 0.0), 255.0))

    return out(length * math.cos(angle)), out(length * math.sin(angle))


def to_xbox(pad: Ps3Pad) -> XboxPad:
    out = XboxPad()

    def held(b: Ps3Button) -> bool:
        return bool((pad.pressed >> b) & 1)

    bits = ((Ps3Button.up, XBOX.dpad_up), (Ps3Button.down, XBOX.dpad_down), (Ps3Button.left, XBOX.dpad_left),
            (Ps3Button.right, XBOX.dpad_right), (Ps3Button.start, XBOX.start), (Ps3Button.select, XBOX.back),
            (Ps3Button.l3, XBOX.left_thumb), (Ps3Button.r3, XBOX.right_thumb), (Ps3Button.l1, XBOX.left_shoulder),
            (Ps3Button.r1, XBOX.right_shoulder), (Ps3Button.ps, XBOX.guide), (Ps3Button.cross, XBOX.a),
            (Ps3Button.circle, XBOX.b), (Ps3Button.square, XBOX.x), (Ps3Button.triangle, XBOX.y))
    for b, bit in bits:
        if held(b):
            out.buttons |= bit
    out.left_trigger = pad[Ps3Button.l2] if held(Ps3Button.l2) else 0
    out.right_trigger = pad[Ps3Button.r2] if held(Ps3Button.r2) else 0

    def axis(v: int) -> int:  # 0..255 -> -32768..32767 (C++ integer division truncates toward zero)
        return int((v - 128) * 32767 / 127) if v >= 128 else -int((127 - v) * 32768 / 127)

    def y_axis(v: int) -> int:
        return min(max(-axis(v), -32768), 32767)

    out.left_x, out.left_y, out.right_x, out.right_y = axis(pad.lx), y_axis(pad.ly), axis(pad.rx), y_axis(pad.ry)
    return out


_SDL_PS4 = {"South": "Cross", "East": "Circle", "West": "Square", "North": "Triangle", "Left": "Left", "Right": "Right", "Up": "Up",
            "Down": "Down", "LB": "L1", "RB": "R1", "LT": "L2", "RT": "R2", "LS": "L3", "RS": "R3", "Start": "Options", "Back": "Share",
            "Guide": "PS Button", "Touchpad": "Touch Pad", "Touch Left": "Touch Left", "Touch Right": "Touch Right",
            "Touch Up": "Touch Up", "Touch Down": "Touch Down"}
_SDL_PS5 = dict(_SDL_PS4, **{"Misc 1": "Mic", "L Paddle 1": "LB", "R Paddle 1": "RB"})
_SDL_PS3 = {"South": "Cross", "East": "Circle", "West": "Square", "North": "Triangle", "Left": "Left", "Right": "Right", "Up": "Up",
            "Down": "Down", "LB": "L1", "RB": "R1", "LT": "L2", "RT": "R2", "LS": "L3", "RS": "R3", "Start": "Start", "Back": "Select",
            "Guide": "PS Button"}
_SDL_XBOX = {n: n for n in ("Left", "Right", "Up", "Down", "LB", "RB", "LT", "RT", "LS", "RS", "Start", "Back", "Guide")}
_SDL_XBOX.update({"South": "A", "East": "B", "West": "X", "North": "Y"})


def sdl_native_handler(sdl_device: str) -> Handler:
    """The native handler for an SDL device name ("PS5 Controller 1" -> DualSense, ...; anything else -> XInput)."""
    lower = sdl_device.lower()
    if "ps5" in lower or "dualsense" in lower:
        return Handler.dualsense
    if "ps4" in lower or "dualshock 4" in lower:
        return Handler.ds4
    if "ps3" in lower or "dualshock 3" in lower:
        return Handler.ds3
    return Handler.xinput


def translate_sdl_config(sdl: PadConfig, native: Handler) -> PadConfig:
    """SDL's names -> the native handler's, deadzones / thresholds rescaled from SDL's 32767 units."""
    names = {Handler.dualsense: _SDL_PS5, Handler.ds4: _SDL_PS4, Handler.ds3: _SDL_PS3}.get(native, _SDL_XBOX)
    out = sdl.copy()
    for f in FIELDS:
        if not f.is_button:
            continue
        mapped = []
        for combo in split_buttons(getattr(sdl, f.attr)):
            names_out = []
            complete = True
            for name in combo:
                if name.startswith("LS ") or name.startswith("RS "):
                    names_out.append(name)
                    continue
                if name not in names:
                    complete = False
                    break
                names_out.append(names[name])
            if complete and names_out:
                mapped.append(names_out)
        setattr(out, f.attr, join_buttons(mapped))
    stick, trig = thumb_max(native) / 32767.0, trigger_max(native) / 32767.0
    out.lstickdeadzone = round(sdl.lstickdeadzone * stick)
    out.rstickdeadzone = round(sdl.rstickdeadzone * stick)
    out.lstick_anti_deadzone = round(sdl.lstick_anti_deadzone * stick)
    out.rstick_anti_deadzone = round(sdl.rstick_anti_deadzone * stick)
    out.ltriggerthreshold = round(sdl.ltriggerthreshold * trig)
    out.rtriggerthreshold = round(sdl.rtriggerthreshold * trig)
    return out


def _lerp_toward(current: float, target: float, factor: float) -> float:
    """RPCS3's keyboard lerp: toward the target, rounding toward it so small factors never stall; factor >= 1 jumps."""
    if factor >= 1.0:
        return target
    v = current + (target - current) * factor
    return min(target, math.ceil(v)) if target > current else max(target, math.floor(v))


_BUTTON_ATTRS = ("start", "select", "ps", "square", "cross", "circle", "triangle", "left", "down", "right", "up",
                 "r1", "r2", "r3", "l1", "l2", "l3")  # Ps3Button order
_BUTTON_KEYS = ("Start", "Select", "PS Button", "Square", "Cross", "Circle", "Triangle", "Left", "Down", "Right", "Up",
                "R1", "R2", "R3", "L1", "L2", "L3")
_STICK_ATTRS = ("ls_left", "ls_right", "ls_down", "ls_up", "rs_left", "rs_right", "rs_down", "rs_up")
_STICK_KEYS = ("Left Stick Left", "Left Stick Right", "Left Stick Down", "Left Stick Up",
               "Right Stick Left", "Right Stick Right", "Right Stick Down", "Right Stick Up")


class Mapper:
    """One player's mapping state (toggles, DS4 stick averaging, keyboard lerp)."""

    def __init__(self, handler: Handler = Handler.null, config: PadConfig | None = None, warnings: list[str] | None = None):
        self.handler = handler
        self.table = key_table(handler)
        self.config = (config or PadConfig()).copy()
        self.kinds = [k.kind for k in self.table.keys]
        c = self.config

        def compile_(mapping: str, what: str) -> list[list[int]]:
            combos = []
            for combo in split_buttons(mapping):
                keys = []
                for name in combo:
                    key = find_key(self.table, name)
                    if key < 0:
                        if warnings is not None:
                            warnings.append(f'{what}: "{name}" is not a {handler_name(handler)} input')
                        keys = []
                        break
                    if self.table.keys[key].native == KEYBOARD_UNSUPPORTED and warnings is not None:
                        warnings.append(f'{what}: "{name}" (mouse movement / wheel) is not supported here')
                    keys.append(key)
                if keys:
                    combos.append(keys)
            return combos

        self.buttons = [compile_(getattr(c, attr), key) for attr, key in zip(_BUTTON_ATTRS, _BUTTON_KEYS)]
        self.sticks = [compile_(getattr(c, attr), key) for attr, key in zip(_STICK_ATTRS, _STICK_KEYS)]
        self.limiter = compile_(c.analog_limiter_button, "Analog Limiter Button")
        self.pressure = compile_(c.pressure_intensity_button, "Pressure Intensity Button")
        if self.table.kinds_from_config:
            # MMJoystick: what the config binds to L2 / R2 is a trigger, to a stick direction a stick axis
            def mark(combos: list[list[int]], kind: KeyKind) -> None:
                for combo in combos:
                    for key in combo:
                        self.kinds[key] = kind
            for i in range(4):
                mark(self.sticks[i], KeyKind.left_stick)
            for i in range(4, 8):
                mark(self.sticks[i], KeyKind.right_stick)
            mark(self.buttons[Ps3Button.l2], KeyKind.left_trigger)
            mark(self.buttons[Ps3Button.r2], KeyKind.right_trigger)
        self.limiter_previous = self.limiter_toggled = False
        self.limiter_active = True
        self.pressure_previous = self.pressure_toggled = self.pressure_active = False
        self.previous_sticks = [128, 128, 128, 128]
        self.keyboard_sticks = [128.0] * 4
        self.keyboard_buttons = [0.0] * PS3_BUTTON_COUNT
        self.keyboard_time = 0.0

    def _normalize_trigger(self, value: int, threshold: int) -> int:
        t = self.table
        if value <= threshold or threshold >= t.trigger_max:
            return 0
        return scaled_input(value, float(max(t.trigger_min, threshold)), float(t.trigger_max))

    def _translate(self, key: int, raw: int, ignore_threshold: bool) -> tuple[bool, int]:
        c, kind = self.config, self.kinds[key]
        if kind is KeyKind.left_trigger:
            return raw > c.ltriggerthreshold, self._normalize_trigger(raw, c.ltriggerthreshold)
        if kind is KeyKind.right_trigger:
            return raw > c.rtriggerthreshold, self._normalize_trigger(raw, c.rtriggerthreshold)
        if kind in (KeyKind.left_stick, KeyKind.right_stick):
            left = kind is KeyKind.left_stick
            multiplier = (c.lstickmultiplier if left else c.rstickmultiplier) if self.limiter_active else 100
            deadzone = c.lstickdeadzone if left else c.rstickdeadzone
            scaled = multiplier * raw // 100
            value = scaled_input(float(scaled), 0.0, float(self.table.thumb_max), 0.0 if ignore_threshold else float(deadzone))
            return raw > (0 if ignore_threshold else deadzone), value
        return raw > 0, raw

    def _evaluate(self, combos: list[list[int]], values: list[int], ignore_threshold: bool, pressure_modifiers: bool) -> tuple[bool, int]:
        best_pressed, best_value = False, 0
        c = self.config
        for combo in combos:
            every = True
            lowest = 0xFFFF
            for key in combo:
                raw = values[key] if key < len(values) else 0
                pressed, value = self._translate(key, raw, ignore_threshold)
                if not pressed:
                    every = False
                    break
                if pressure_modifiers:
                    trigger = self.kinds[key] in (KeyKind.left_trigger, KeyKind.right_trigger)
                    if self.pressure_active:
                        value = c.pressure_intensity * 255 // 100
                    elif c.pressure_intensity_deadzone > 0 and not trigger:
                        d = c.pressure_intensity_deadzone
                        value = 0 if value <= d or d >= 255 else 255 * (value - d) // (255 - d)
                lowest = min(lowest, value)
            if not every or not combo:
                continue
            if not best_pressed or lowest > best_value:
                best_pressed, best_value = True, lowest
        return best_pressed, best_value

    def _special(self, combos: list[list[int]], values: list[int], toggle: bool, which: str, unbound: bool) -> bool:
        if not combos:
            return unbound
        pressed = self._evaluate(combos, values, False, False)[0]
        if not toggle:
            return pressed
        previous = getattr(self, which + "_previous")
        toggled = getattr(self, which + "_toggled")
        if pressed and not previous:
            toggled = not toggled
        setattr(self, which + "_previous", pressed)
        setattr(self, which + "_toggled", toggled)
        return toggled

    def update(self, values: list[int], seconds: float = 1.0 / 60.0) -> Ps3Pad:
        """values[i] = the raw value of key_table(handler).keys[i]; seconds = time since the previous update."""
        pad = Ps3Pad()
        if not self.table.keys:
            return pad
        c = self.config
        # analog limiter: active while held / toggled (unbound = always); pressure intensity only while held / toggled
        self.limiter_active = self._special(self.limiter, values, c.analog_limiter_toggle_mode, "limiter", True)
        self.pressure_active = self.handler is not Handler.ds3 and self._special(
            self.pressure, values, c.pressure_intensity_toggle_mode, "pressure", False)
        buttons = [list(self._evaluate(self.buttons[b], values, False, True)) for b in range(PS3_BUTTON_COUNT)]
        sides = []
        for i in range(4):
            low = self._evaluate(self.sticks[2 * i], values, True, False)
            high = self._evaluate(self.sticks[2 * i + 1], values, True, False)
            sides.append((high[1] if high[0] else 0) - (low[1] if low[0] else 0))
        if self.handler is Handler.keyboard:
            self.keyboard_time += seconds
            steps = int(self.keyboard_time / 0.010)
            self.keyboard_time -= steps * 0.010
            steps = min(max(steps, 0), 100)
            factors = (c.l_stick_lerp_factor / 100.0,) * 2 + (c.r_stick_lerp_factor / 100.0,) * 2
            for i in range(4):
                target = float(min(max(128 + sides[i], 0), 255))
                for _ in range(steps):
                    self.keyboard_sticks[i] = _lerp_toward(self.keyboard_sticks[i], target, factors[i])
            for b in range(PS3_BUTTON_COUNT):
                trigger = b in (Ps3Button.l2, Ps3Button.r2)
                factor = (c.trigger_lerp_factor if trigger else c.analog_lerp_factor) / 100.0
                target = float(buttons[b][1]) if buttons[b][0] else 0.0
                for _ in range(steps):
                    self.keyboard_buttons[b] = _lerp_toward(self.keyboard_buttons[b], target, factor)
                buttons[b][1] = int(self.keyboard_buttons[b])
                buttons[b][0] = buttons[b][0] or buttons[b][1] > 0
            lx, ly, rx, ry = (int(v) for v in self.keyboard_sticks)
        else:
            lx, ly = normalize_stick_deadzone(sides[0], sides[1], c.lstickdeadzone, c.lstick_anti_deadzone, self.table.thumb_max)
            rx, ry = normalize_stick_deadzone(sides[2], sides[3], c.rstickdeadzone, c.rstick_anti_deadzone, self.table.thumb_max)
        if c.lpadsquircling != 0:
            lx, ly = convert_to_squircle_point(lx, ly, c.lpadsquircling)
        if c.rpadsquircling != 0:
            rx, ry = convert_to_squircle_point(rx, ry, c.rpadsquircling)
        sticks = [lx, 255 - ly, rx, 255 - ry]
        if self.handler is Handler.ds4:
            # RPCS3 averages DS4 sticks with the previous output once per pad-thread pass (~1 ms)
            passes = min(max(round(seconds * 1000.0), 1), 64)
            for i in range(4):
                v = self.previous_sticks[i]
                for _ in range(passes):
                    v = (sticks[i] + v) // 2
                sticks[i] = v
        self.previous_sticks = list(sticks)
        pad.lx, pad.ly, pad.rx, pad.ry = (min(v, 255) for v in sticks)
        for b in range(PS3_BUTTON_COUNT):
            if buttons[b][0]:
                pad.pressed |= 1 << b
                pad.buttons[b] = min(buttons[b][1], 255)
        return pad
