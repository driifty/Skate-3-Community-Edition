"""RPCS3's controller config files (input_configs), reimplemented: port of src/input/pad_config.cpp.

A config file holds "Player 1 Input" .. "Player 7 Input", each with Handler, Device, Config (the cfg_pad keys below, in
RPCS3's order) and Buddy Device. Keys a file leaves out take the player's handler's defaults.

Where the files live (the game's gamedata\\input_configs, RPCS3's layout):
  input_configs\\active_input_configurations.yml   "Active Configurations:" map: global -> profile, <title id> -> ...
  input_configs\\global\\<profile>.yml               global profiles (Default.yml)
  input_configs\\<title id>\\Default.yml             per-game config (Skate 3: BLUS30464, BLES00760)
"""
from __future__ import annotations

import copy
import os
from dataclasses import dataclass, field
from enum import Enum
from pathlib import Path

from . import yaml_lite as yaml


class Handler(Enum):
    null = "Null"
    keyboard = "Keyboard"
    ds3 = "DualShock 3"
    ds4 = "DualShock 4"
    dualsense = "DualSense"
    skateboard = "Skateboard"
    move = "PS Move"
    xinput = "XInput"
    mm = "MMJoystick"
    sdl = "SDL"
    evdev = "Evdev"


def handler_name(handler: Handler) -> str:
    return handler.value


def handler_from_name(name: str) -> Handler | None:
    for h in Handler:
        if h.value == name:
            return h
    return None


def handler_supported(handler: Handler) -> bool:
    """The handlers the game drives natively (SDL configs are mapped onto the native handler of the same pad)."""
    return handler in (Handler.null, Handler.keyboard, Handler.ds3, Handler.ds4, Handler.dualsense, Handler.xinput, Handler.mm, Handler.sdl)


_DEFAULT_DEVICE = {Handler.null: "Null", Handler.keyboard: "Keyboard", Handler.ds3: "DS3 Pad #1", Handler.ds4: "DS4 Pad #1",
                   Handler.dualsense: "DualSense Pad #1", Handler.skateboard: "Skateboard #1", Handler.move: "PS Move #1",
                   Handler.xinput: "XInput Pad #1", Handler.mm: "Joystick #1", Handler.sdl: "", Handler.evdev: ""}


def default_device(handler: Handler) -> str:
    """The handler's first device name ("DS4 Pad #1", "XInput Pad #1", "Keyboard", "Null"...)."""
    return _DEFAULT_DEVICE[handler]


@dataclass
class MotionAxis:
    axis: str = ""
    mirrored: bool = False
    shift: int = 0


@dataclass
class PadConfig:
    """cfg_pad: every key of a player's "Config" node (attribute names as in the C++ PadConfig)."""
    ls_left: str = ""; ls_down: str = ""; ls_right: str = ""; ls_up: str = ""
    rs_left: str = ""; rs_down: str = ""; rs_right: str = ""; rs_up: str = ""
    start: str = ""; select: str = ""; ps: str = ""; square: str = ""; cross: str = ""; circle: str = ""; triangle: str = ""
    left: str = ""; down: str = ""; right: str = ""; up: str = ""
    r1: str = ""; r2: str = ""; r3: str = ""; l1: str = ""; l2: str = ""; l3: str = ""
    ir_nose: str = ""; ir_tail: str = ""; ir_left: str = ""; ir_right: str = ""; tilt_left: str = ""; tilt_right: str = ""
    motion_sensor_x: MotionAxis = field(default_factory=MotionAxis)
    motion_sensor_y: MotionAxis = field(default_factory=MotionAxis)
    motion_sensor_z: MotionAxis = field(default_factory=MotionAxis)
    motion_sensor_g: MotionAxis = field(default_factory=MotionAxis)
    orientation_reset_button: str = ""
    orientation_enabled: bool = False
    pressure_intensity_button: str = ""
    pressure_intensity: int = 50
    pressure_intensity_toggle_mode: bool = False
    pressure_intensity_deadzone: int = 0
    analog_limiter_button: str = ""
    analog_limiter_toggle_mode: bool = False
    lstickmultiplier: int = 100; rstickmultiplier: int = 100
    lstickdeadzone: int = 0; rstickdeadzone: int = 0
    lstick_anti_deadzone: int = 0; rstick_anti_deadzone: int = 0
    ltriggerthreshold: int = 0; rtriggerthreshold: int = 0
    lpadsquircling: int = 4000; rpadsquircling: int = 4000
    color_r: int = 0; color_g: int = 0; color_b: int = 0
    led_low_battery_blink: bool = True; led_battery_indicator: bool = False
    led_battery_indicator_brightness: int = 50
    player_led_enabled: bool = True
    multiplier_vibration_motor_large: int = 100; multiplier_vibration_motor_small: int = 100
    switch_vibration_motors: bool = False
    vibration_threshold: int = 63
    mouse_move_mode: str = "Relative"
    mouse_deadzone_x: int = 60; mouse_deadzone_y: int = 60; mouse_acceleration_x: int = 200; mouse_acceleration_y: int = 250
    l_stick_lerp_factor: int = 100; r_stick_lerp_factor: int = 100; analog_lerp_factor: int = 100; trigger_lerp_factor: int = 100
    device_class_type: int = 0; vendor_id: int = 0; product_id: int = 0

    def copy(self) -> "PadConfig":
        return copy.deepcopy(self)


@dataclass(frozen=True)
class Field:
    """One cfg_pad key: its YAML name, the attribute, its kind ("str", "int", "bool", "axis") and range (ints)."""
    key: str
    attr: str
    kind: str
    min: int = 0
    max: int = 0
    is_button: bool = False  # a button mapping string (the settings page binds these by pressing an input)


_BIG = 1000000


def _b(key: str, attr: str) -> Field:
    return Field(key, attr, "str", is_button=True)


# RPCS3's cfg_pad members in declaration (= serialisation) order.
FIELDS: tuple[Field, ...] = (
    _b("Left Stick Left", "ls_left"), _b("Left Stick Down", "ls_down"), _b("Left Stick Right", "ls_right"), _b("Left Stick Up", "ls_up"),
    _b("Right Stick Left", "rs_left"), _b("Right Stick Down", "rs_down"), _b("Right Stick Right", "rs_right"), _b("Right Stick Up", "rs_up"),
    _b("Start", "start"), _b("Select", "select"), _b("PS Button", "ps"), _b("Square", "square"), _b("Cross", "cross"),
    _b("Circle", "circle"), _b("Triangle", "triangle"), _b("Left", "left"), _b("Down", "down"), _b("Right", "right"), _b("Up", "up"),
    _b("R1", "r1"), _b("R2", "r2"), _b("R3", "r3"), _b("L1", "l1"), _b("L2", "l2"), _b("L3", "l3"),
    _b("IR Nose", "ir_nose"), _b("IR Tail", "ir_tail"), _b("IR Left", "ir_left"), _b("IR Right", "ir_right"),
    _b("Tilt Left", "tilt_left"), _b("Tilt Right", "tilt_right"),
    Field("Motion Sensor X", "motion_sensor_x", "axis"), Field("Motion Sensor Y", "motion_sensor_y", "axis"),
    Field("Motion Sensor Z", "motion_sensor_z", "axis"), Field("Motion Sensor G", "motion_sensor_g", "axis"),
    _b("Orientation Reset Button", "orientation_reset_button"), Field("Orientation Enabled", "orientation_enabled", "bool"),
    _b("Pressure Intensity Button", "pressure_intensity_button"), Field("Pressure Intensity Percent", "pressure_intensity", "int", 0, 100),
    Field("Pressure Intensity Toggle Mode", "pressure_intensity_toggle_mode", "bool"),
    Field("Pressure Intensity Deadzone", "pressure_intensity_deadzone", "int", 0, 255),
    _b("Analog Limiter Button", "analog_limiter_button"), Field("Analog Limiter Toggle Mode", "analog_limiter_toggle_mode", "bool"),
    Field("Left Stick Multiplier", "lstickmultiplier", "int", 0, 200), Field("Right Stick Multiplier", "rstickmultiplier", "int", 0, 200),
    Field("Left Stick Deadzone", "lstickdeadzone", "int", 0, _BIG), Field("Right Stick Deadzone", "rstickdeadzone", "int", 0, _BIG),
    Field("Left Stick Anti-Deadzone", "lstick_anti_deadzone", "int", 0, _BIG),
    Field("Right Stick Anti-Deadzone", "rstick_anti_deadzone", "int", 0, _BIG),
    Field("Left Trigger Threshold", "ltriggerthreshold", "int", 0, _BIG), Field("Right Trigger Threshold", "rtriggerthreshold", "int", 0, _BIG),
    Field("Left Pad Squircling Factor", "lpadsquircling", "int", 0, _BIG), Field("Right Pad Squircling Factor", "rpadsquircling", "int", 0, _BIG),
    Field("Color Value R", "color_r", "int", 0, 255), Field("Color Value G", "color_g", "int", 0, 255), Field("Color Value B", "color_b", "int", 0, 255),
    Field("Blink LED when battery is below 20%", "led_low_battery_blink", "bool"),
    Field("Use LED as a battery indicator", "led_battery_indicator", "bool"),
    Field("LED battery indicator brightness", "led_battery_indicator_brightness", "int", 0, 100),
    Field("Player LED enabled", "player_led_enabled", "bool"),
    Field("Large Vibration Motor Multiplier", "multiplier_vibration_motor_large", "int", 0, 200),
    Field("Small Vibration Motor Multiplier", "multiplier_vibration_motor_small", "int", 0, 200),
    Field("Switch Vibration Motors", "switch_vibration_motors", "bool"), Field("Vibration Threshold", "vibration_threshold", "int", 0, 255),
    Field("Mouse Movement Mode", "mouse_move_mode", "str"), Field("Mouse Deadzone X Axis", "mouse_deadzone_x", "int", 0, 255),
    Field("Mouse Deadzone Y Axis", "mouse_deadzone_y", "int", 0, 255), Field("Mouse Acceleration X Axis", "mouse_acceleration_x", "int", 0, 999999),
    Field("Mouse Acceleration Y Axis", "mouse_acceleration_y", "int", 0, 999999),
    Field("Left Stick Lerp Factor", "l_stick_lerp_factor", "int", 0, 100), Field("Right Stick Lerp Factor", "r_stick_lerp_factor", "int", 0, 100),
    Field("Analog Button Lerp Factor", "analog_lerp_factor", "int", 0, 100), Field("Trigger Lerp Factor", "trigger_lerp_factor", "int", 0, 100),
    Field("Device Class Type", "device_class_type", "int", 0, 0xFFFF), Field("Vendor ID", "vendor_id", "int", 0, 0xFFFF),
    Field("Product ID", "product_id", "int", 0, 0xFFFF),
)
FIELD_BY_KEY = {f.key: f for f in FIELDS}


def thumb_max(handler: Handler) -> int:
    """The handler's stick units: what deadzones are measured in."""
    return 32767 if handler in (Handler.xinput, Handler.sdl) else 255


def trigger_max(handler: Handler) -> int:
    return 32767 if handler is Handler.sdl else 255


def _ps_mapping(c: PadConfig, start: str, select: str, ps: str) -> None:
    c.ls_left, c.ls_down, c.ls_right, c.ls_up = "LS X-", "LS Y-", "LS X+", "LS Y+"
    c.rs_left, c.rs_down, c.rs_right, c.rs_up = "RS X-", "RS Y-", "RS X+", "RS Y+"
    c.start, c.select = start, select
    c.ps = join_buttons([[ps], [start, select]])
    c.square, c.cross, c.circle, c.triangle = "Square", "Cross", "Circle", "Triangle"
    c.left, c.down, c.right, c.up = "Left", "Down", "Right", "Up"
    c.r1, c.r2, c.r3, c.l1, c.l2, c.l3 = "R1", "R2", "R3", "L1", "L2", "L3"


def _xbox_mapping(c: PadConfig, a: str, b: str, x: str, y: str) -> None:
    c.ls_left, c.ls_down, c.ls_right, c.ls_up = "LS X-", "LS Y-", "LS X+", "LS Y+"
    c.rs_left, c.rs_down, c.rs_right, c.rs_up = "RS X-", "RS Y-", "RS X+", "RS Y+"
    c.start, c.select, c.ps = "Start", "Back", join_buttons([["Guide"], ["Start", "Back"]])
    c.square, c.cross, c.circle, c.triangle = x, a, b, y
    c.left, c.down, c.right, c.up = "Left", "Down", "Right", "Up"
    c.r1, c.r2, c.r3, c.l1, c.l2, c.l3 = "RB", "RT", "RS", "LB", "LT", "LS"


def defaults_for(handler: Handler) -> PadConfig:
    """The handler's defaults (RPCS3 init_config): mappings, deadzones in the handler's units, LED colour..."""
    c = PadConfig()
    anti = int(0.13 * thumb_max(handler))
    if handler is Handler.keyboard:
        c.ls_left, c.ls_down, c.ls_right, c.ls_up = "A", "S", "D", "W"
        c.rs_left, c.rs_down, c.rs_right, c.rs_up = "Del", "End", "PgDown", "Home"
        c.start, c.select, c.ps = "Return", "Space", "Backspace"
        c.square, c.cross, c.circle, c.triangle = "Z", "X", "C", "V"
        c.left, c.down, c.right, c.up = "Left", "Down", "Right", "Up"
        c.r1, c.r2, c.r3, c.l1, c.l2, c.l3 = "E", "T", "G", "Q", "R", "F"
    elif handler is Handler.ds3:
        _ps_mapping(c, "Start", "Select", "PS Button")
        c.lstickdeadzone = c.rstickdeadzone = 40
        c.lpadsquircling = c.rpadsquircling = 0
        c.vibration_threshold = 0
    elif handler in (Handler.ds4, Handler.dualsense):
        _ps_mapping(c, "Options", "Share", "PS Button")
        c.lstickdeadzone = c.rstickdeadzone = 40
        c.lstick_anti_deadzone = c.rstick_anti_deadzone = anti
        c.color_b = 20
        c.led_battery_indicator_brightness = 10
    elif handler is Handler.skateboard:
        _ps_mapping(c, "Start", "Select", "PS")
        c.ls_left = c.ls_down = c.ls_right = c.ls_up = c.rs_left = c.rs_down = c.rs_right = c.rs_up = ""
        c.l1 = c.l2 = c.l3 = c.r1 = c.r2 = c.r3 = ""
        c.ir_nose, c.ir_tail, c.ir_left, c.ir_right = "IR Nose", "IR Tail", "IR Left", "IR Right"
        c.tilt_left, c.tilt_right = "Tilt Left", "Tilt Right"
        c.lstickdeadzone = c.rstickdeadzone = 40
    elif handler is Handler.move:
        c.start, c.select, c.ps = "Start", "Select", join_buttons([["PS"], ["Start", "Select"]])
        c.square, c.cross, c.circle, c.triangle = "Square", "Cross", "Circle", "Triangle"
        c.r1, c.r2 = "Move", "T"
        c.lstickdeadzone = c.rstickdeadzone = 40
        c.orientation_enabled = True
    elif handler is Handler.xinput:
        _xbox_mapping(c, "A", "B", "X", "Y")
        c.lstickdeadzone = 7849  # XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE
        c.rstickdeadzone = 8689  # XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE
        c.lstick_anti_deadzone = c.rstick_anti_deadzone = anti
        c.ltriggerthreshold = c.rtriggerthreshold = 30  # XINPUT_GAMEPAD_TRIGGER_THRESHOLD
    elif handler is Handler.mm:
        c.ls_left, c.ls_down, c.ls_right, c.ls_up = "X-", "Y-", "X+", "Y+"
        c.rs_left, c.rs_down, c.rs_right, c.rs_up = "Z-", "R-", "Z+", "R+"
        c.start, c.select, c.ps = "Button 9", "Button 10", "Button 17"
        c.square, c.cross, c.circle, c.triangle = "Button 4", "Button 3", "Button 2", "Button 1"
        c.left, c.down, c.right, c.up = "POV Left", "POV Down", "POV Right", "POV Up"
        c.r1, c.r2, c.r3, c.l1, c.l2, c.l3 = "Button 8", "Button 6", "Button 12", "Button 7", "Button 5", "Button 11"
        c.lstick_anti_deadzone = c.rstick_anti_deadzone = anti
    elif handler is Handler.sdl:
        _xbox_mapping(c, "South", "East", "West", "North")
        c.lstickdeadzone = c.rstickdeadzone = 8000
        c.lstick_anti_deadzone = c.rstick_anti_deadzone = anti
        c.color_b = 20
        c.led_battery_indicator_brightness = 10
    elif handler is Handler.evdev:
        c.lstickdeadzone = c.rstickdeadzone = 30
        c.lstick_anti_deadzone = c.rstick_anti_deadzone = anti
    return c


def split_buttons(mapping: str) -> list[list[str]]:
    """Combos separated by ',' (any one presses the button), buttons in a combo joined by '&' (all together). A separator at
    the start of a name (or doubled) is part of the name, so ',' and '&' can be keyboard keys."""
    combos: list[list[str]] = []
    combo: list[str] = []
    name = ""
    for c in mapping:
        if c in ",&" and name:
            combo.append(name)
            name = ""
            if c == ",":
                combos.append(combo)
                combo = []
            continue
        name += c
    if name:
        combo.append(name)
    if combo:
        combos.append(combo)
    return combos


def join_buttons(combos: list[list[str]]) -> str:
    """Each combo's names sorted, the combos sorted (as RPCS3 writes them); duplicates and empty names dropped."""
    unique = {tuple(sorted(set(combo) - {""})) for combo in combos}
    unique.discard(())
    return ",".join("&".join(combo) for combo in sorted(unique))


@dataclass
class PlayerConfig:
    handler: Handler = Handler.null
    device: str = "Null"
    config: PadConfig = field(default_factory=PadConfig)
    buddy_device: str = "Null"
    saved_configurations: yaml.Node | None = None  # kept verbatim (RPCS3 PR #19289) and written back unchanged
    unknown_handler: str = ""                       # a Handler string this build does not know (treated as Null)

    def copy(self) -> "PlayerConfig":
        return copy.deepcopy(self)


MAX_PLAYERS = 7


@dataclass
class InputConfig:
    players: list[PlayerConfig] = field(default_factory=lambda: [PlayerConfig() for _ in range(MAX_PLAYERS)])
    warnings: list[str] = field(default_factory=list)  # unknown keys, out-of-range values, unknown handler / button names

    def copy(self) -> "InputConfig":
        return copy.deepcopy(self)

    def same_players(self, other: "InputConfig") -> bool:
        return self.players == other.players


def empty_file_config() -> InputConfig:
    """RPCS3's config for a missing or empty file: player 1 = Keyboard, the rest Null."""
    config = InputConfig()
    p = config.players[0]
    p.handler, p.device, p.config, p.buddy_device = Handler.keyboard, "Keyboard", defaults_for(Handler.keyboard), ""
    return config


def _parse_int(s: str) -> int | None:
    t = s[1:] if s[:1] == "-" else s
    if not t or not t.isascii() or not t.isdigit():
        return None
    return int(s)


def _parse_bool(s: str) -> bool | None:
    if s in ("true", "True", "TRUE"):
        return True
    if s in ("false", "False", "FALSE"):
        return False
    return None


def pad_config_from_yaml(handler: Handler, cfg: yaml.Node, warnings: list[str] | None = None) -> PadConfig:
    """One "Config" node -> PadConfig (keys the node leaves out take the handler's defaults). Warnings read 'line N: ...'."""
    out = defaults_for(handler)

    def warn(at: yaml.Node, what: str) -> None:
        if warnings is not None:
            warnings.append(f"line {at.line}: {what}")

    for k, v in cfg.items:
        f = FIELD_BY_KEY.get(k)
        if f is None:
            warn(v, f'unknown Config key "{k}" ignored')
            continue
        if f.kind == "str":
            if v.is_map:
                warn(v, f"{k} is not a string")
                continue
            if k == "Mouse Movement Mode" and v.scalar not in ("Relative", "Absolute"):
                warn(v, f'{k} must be Relative or Absolute, got "{v.scalar}" (default kept)')
                continue
            setattr(out, f.attr, v.scalar)
        elif f.kind == "int":
            n = None if v.is_map else _parse_int(v.scalar)
            if n is None or n < f.min or n > f.max:
                warn(v, f'{k} must be a whole number from {f.min} to {f.max}, got "{v.scalar}" (default kept)')
                continue
            setattr(out, f.attr, n)
        elif f.kind == "bool":
            b = None if v.is_map else _parse_bool(v.scalar)
            if b is None:
                warn(v, f'{k} must be true or false, got "{v.scalar}" (default kept)')
                continue
            setattr(out, f.attr, b)
        else:
            if not v.is_map:
                warn(v, f"{k} must have Axis / Mirrored / Shift")
                continue
            axis: MotionAxis = getattr(out, f.attr)
            a = v.find("Axis")
            if a is not None:
                axis.axis = a.scalar
            m = v.find("Mirrored")
            if m is not None:
                b = _parse_bool(m.scalar)
                if b is None:
                    warn(m, f"{k} Mirrored must be true or false")
                else:
                    axis.mirrored = b
            s = v.find("Shift")
            if s is not None:
                n = _parse_int(s.scalar)
                if n is not None and -1023 <= n <= 1023:
                    axis.shift = n
                else:
                    warn(s, f"{k} Shift must be from -1023 to 1023")
    return out


def pad_config_to_yaml(config: PadConfig) -> yaml.Node:
    cfg = yaml.Node(is_map=True)
    for f in FIELDS:
        value = getattr(config, f.attr)
        item = cfg.set(f.key)
        if f.kind == "str":
            item.scalar = value
        elif f.kind == "int":
            item.scalar = str(value)
        elif f.kind == "bool":
            item.scalar = "true" if value else "false"
        else:
            item.set("Axis").scalar = value.axis
            item.set("Mirrored").scalar = "true" if value.mirrored else "false"
            item.set("Shift").scalar = str(value.shift)
    return cfg


def parse_input_config(text: str) -> InputConfig:
    """An RPCS3 input config file's text. Raises yaml_lite.YamlError on YAML errors; key-level problems become warnings and
    keep the defaults, as RPCS3 does."""
    root = yaml.parse(text)
    config = InputConfig()
    for p in config.players:
        p.config = defaults_for(Handler.null)
    any_player = False
    for key, node in root.items:
        player = 0
        if key.startswith("Player ") and key.endswith(" Input"):
            number = _parse_int(key[7:-6])
            if number is not None and 1 <= number <= MAX_PLAYERS:
                player = number
        if not player:
            config.warnings.append(f'line {node.line}: unknown top-level key "{key}" ignored')
            continue
        any_player = True
        out = config.players[player - 1]

        def warn(at: yaml.Node, what: str, player: int = player) -> None:
            config.warnings.append(f"line {at.line}: Player {player}: {what}")

        if not node.is_map:
            warn(node, "expected a map")
            continue
        h = node.find("Handler")
        if h is not None:
            handler = handler_from_name(h.scalar)
            if handler is not None:
                out.handler = handler
            else:
                out.unknown_handler = h.scalar
                warn(h, f'unknown handler "{h.scalar}" (treated as Null)')
        out.config = defaults_for(out.handler)  # the handler's init_config defaults first, then the file's values
        out.device = default_device(Handler.null)
        d = node.find("Device")
        if d is not None:
            out.device = d.scalar
        b = node.find("Buddy Device")
        if b is not None:
            out.buddy_device = b.scalar
        s = node.find("Saved Configurations")
        if s is not None:
            out.saved_configurations = s.copy()
        for k, v in node.items:
            if k not in ("Handler", "Device", "Config", "Buddy Device", "Saved Configurations"):
                warn(v, f'unknown key "{k}" ignored')
        cfg = node.find("Config")
        if cfg is None:
            continue
        if not cfg.is_map:
            warn(cfg, "Config is not a map")
            continue
        field_warnings: list[str] = []
        out.config = pad_config_from_yaml(out.handler, cfg, field_warnings)
        for w in field_warnings:
            at = w.find(":") + 2
            config.warnings.append(w[:at] + f"Player {player}: " + w[at:])
    if not any_player:
        return empty_file_config()  # RPCS3: a missing or empty file gives player 1 the keyboard
    return config


def write_input_config(config: InputConfig) -> str:
    """The whole tree, every key of every player (as RPCS3 writes it)."""
    root = yaml.Node()
    for p, player in enumerate(config.players):
        node = root.set(f"Player {p + 1} Input")
        node.set("Handler").scalar = player.unknown_handler or handler_name(player.handler)
        node.set("Device").scalar = player.device
        node.items.append(("Config", pad_config_to_yaml(player.config)))
        node.set("Buddy Device").scalar = player.buddy_device
        if player.saved_configurations is not None:
            node.items.append(("Saved Configurations", player.saved_configurations.copy()))
    return yaml.emit(root)


# Skate 3's PS3 title ids (per-game config folders).
SKATE3_TITLE_IDS = ("BLUS30464", "BLES00760")


@dataclass
class ResolvedProfile:
    file: Path | None = None  # None: no file found (automatic mode)
    profile: str = ""         # the global profile name, or the title id for a per-game config
    title_id: str = ""        # set for a per-game config
    how: str = ""             # why this file was picked


def _read_text(path: Path) -> str | None:
    try:
        return path.read_bytes().decode("utf-8", errors="replace")
    except OSError:
        return None


def resolve_profile(input_configs: Path, override_profile: str = "") -> ResolvedProfile:
    """RPCS3's pick order (the game's own): 1. global\\<override>.yml  2. <title id>\\Default.yml  3. global\\<active>.yml
    (active_input_configurations.yml)  4. global\\Default.yml  5. a lone *.yml dropped straight into input_configs."""
    glob = input_configs / "global"
    if override_profile:
        file = glob / f"{override_profile}.yml"
        if file.is_file():
            return ResolvedProfile(file, override_profile, "", "config.ini controller_profile")
    for title in SKATE3_TITLE_IDS:
        file = input_configs / title / "Default.yml"
        if file.is_file():
            return ResolvedProfile(file, title, title, f"per-game config {title}")
    active = ""
    text = _read_text(input_configs / "active_input_configurations.yml")
    if text is not None:
        try:
            root = yaml.parse(text)
        except yaml.YamlError:
            root = None
        mapping = root.find("Active Configurations") if root else None
        if mapping is not None:
            for title in SKATE3_TITLE_IDS:
                entry = mapping.find(title)
                if entry is not None and entry.scalar and not active:
                    active = entry.scalar
            if not active:
                entry = mapping.find("global")
                if entry is not None:
                    active = entry.scalar
    if active:
        file = glob / f"{active}.yml"
        if file.is_file():
            return ResolvedProfile(file, active, "", "active_input_configurations.yml")
    if (glob / "Default.yml").is_file():
        return ResolvedProfile(glob / "Default.yml", "Default", "", "global\\Default.yml")
    try:
        loose = sorted(p for p in input_configs.iterdir()
                       if p.is_file() and p.suffix == ".yml" and p.name != "active_input_configurations.yml")
    except OSError:
        loose = []
    if len(loose) == 1:
        return ResolvedProfile(loose[0], loose[0].stem, "", "the only .yml in input_configs")
    return ResolvedProfile()


def list_profiles(input_configs: Path) -> list[str]:
    """Profile names in global\\ (Default first, then in name order), as the RPCS3 dialog lists them."""
    try:
        names = [p.stem for p in (input_configs / "global").iterdir() if p.is_file() and p.suffix == ".yml"]
    except OSError:
        names = []
    return sorted(names, key=lambda n: (n != "Default", n))


def _write_whole_file(file: Path, text: str) -> None:
    """<file>.tmp renamed over `file`, so a running game never reads half a file (it reloads on a change)."""
    temp = file.with_name(file.name + ".tmp")
    try:
        temp.write_bytes(text.encode("utf-8"))
        os.replace(temp, file)
    except OSError as exc:
        temp.unlink(missing_ok=True)
        raise OSError(f"cannot write {file}") from exc


def save_profile(input_configs: Path, file: Path, config: InputConfig, active_key: str, profile: str) -> None:
    """Writes `config` to `file` (creating folders) and sets Active Configurations[active_key] = profile. Raises OSError."""
    file.parent.mkdir(parents=True, exist_ok=True)
    _write_whole_file(file, write_input_config(config))
    if not active_key:
        return
    active_file = input_configs / "active_input_configurations.yml"
    root = yaml.Node(is_map=True)
    text = _read_text(active_file)
    if text is not None:
        try:
            root = yaml.parse(text)
        except yaml.YamlError:
            pass
    root.is_map = True
    mapping = root.set("Active Configurations")
    mapping.is_map = True
    mapping.set(active_key).scalar = profile
    _write_whole_file(active_file, yaml.emit(root))


def binding_field(key: str) -> Field | None:
    """The button field for a cfg_pad key ("Cross"); None for other keys."""
    f = FIELD_BY_KEY.get(key)
    return f if f is not None and f.is_button else None


def display_binding(mapping: str) -> str:
    """A mapping the way RPCS3's dialog shows it: ',' -> ', ' and '&' -> ' + '; '' -> '-'."""
    if not mapping:
        return "-"
    return ", ".join(" + ".join(combo) for combo in split_buttons(mapping))

