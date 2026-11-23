"""The controller page's model: RPCS3's Gamepad Settings without the drawing. Port of src/input/pad_editor.cpp.

It edits one RPCS3 input config file (a global profile, or Skate 3's per-game config) for players 1..7, binds a button by
pressing an input on the player's device, shows the input live, and saves the file. The game is a separate process: it
reloads the file when it changes.
"""
from __future__ import annotations

import os
from dataclasses import dataclass, field
from pathlib import Path
from typing import Protocol

from . import yaml_lite as yaml
from .devices import DeviceListing
from .pad_config import (MAX_PLAYERS, SKATE3_TITLE_IDS, Handler, InputConfig, PlayerConfig, binding_field, default_device, defaults_for,
                         display_binding, empty_file_config, handler_name, handler_supported, join_buttons, list_profiles,
                         pad_config_from_yaml, pad_config_to_yaml, parse_input_config, resolve_profile, save_profile, split_buttons,
                         write_input_config)
from .pad_mapping import KEYBOARD_UNSUPPORTED, MM_AXIS, MM_POV, KeyKind, Mapper, Ps3Pad, XboxPad, XInputKey, key_table, sdl_native_handler, to_xbox, translate_sdl_config

GAME_SLOTS = 4
CAPTURE_SECONDS = 5.0


class Pads(Protocol):
    def devices(self) -> list[DeviceListing]: ...
    def raw_values(self, handler: Handler, device: str) -> list[int]: ...


class BindingCapture:
    """Binding by pressing: the inputs pressed within 5 s become the binding (several held together = an '&' combo). Inputs
    already "pressed" when it starts are ignored until let go (XInput's "LT-" reads fully pressed at rest, a worn stick can
    rest past half way, the button that started the binding is still held)."""
    WAITING, DONE, TIMED_OUT = "waiting", "done", "timed_out"

    def __init__(self, key: str, alternative: bool):
        self.key, self.alternative = key, alternative
        self.remaining = CAPTURE_SECONDS
        self.held: list[str] = []  # the combo so far (the result once done)
        self._started = False
        self._resting: list[str] = []

    def update(self, pressed: list[str], seconds: float) -> str:
        self.remaining -= seconds
        if not self._started:
            self._started = True
            self._resting = list(pressed)  # held when the binding started: ignored until let go
        else:
            self._resting = [n for n in self._resting if n in pressed]  # let go: a normal input again
            fresh = False
            for name in pressed:
                if name not in self._resting:
                    fresh = True
                    if name not in self.held:
                        self.held.append(name)
            if not fresh and self.held:
                return self.DONE  # everything pressed for the binding was let go
        if self.remaining <= 0.0:
            return self.TIMED_OUT if not self.held else self.DONE
        return self.WAITING


@dataclass
class Live:
    connected: bool = False
    values: list[int] = field(default_factory=list)   # key_table(native_handler()) order
    pressed: list[str] = field(default_factory=list)  # input names held now (sticks / triggers past half way)
    raw: Ps3Pad = field(default_factory=Ps3Pad)        # the bindings with no deadzone, anti-deadzone, multiplier or squircling
    emulated: Ps3Pad = field(default_factory=Ps3Pad)   # what the game gets (the RPCS3 maths)
    game: XboxPad = field(default_factory=XboxPad)     # to_xbox(emulated)


_PREFIX = {Handler.ds3: "DS3 Pad #", Handler.ds4: "DS4 Pad #", Handler.dualsense: "DualSense Pad #", Handler.xinput: "XInput Pad #",
           Handler.mm: "Joystick #"}


def _device_number_of(name: str) -> int:
    at = name.rfind("#")
    if at < 0:
        return 0
    digits = ""
    for c in name[at + 1:]:
        if not c.isdigit():
            break
        digits += c
    return int(digits) if digits else 0


def _default_for_handler(p: PlayerConfig) -> bool:
    """RPCS3 keeps a handler's settings in Saved Configurations only when they differ from its defaults."""
    a, b = p.config.copy(), defaults_for(p.handler)
    a.vendor_id, a.product_id = b.vendor_id, b.product_id
    return a == b and p.device == default_device(p.handler)


def _read_text(path: Path) -> str | None:
    try:
        return path.read_bytes().decode("utf-8", errors="replace")
    except OSError:
        return None


def _set_active_global(directory: Path, profile: str) -> None:
    root = yaml.Node(is_map=True)
    text = _read_text(directory / "active_input_configurations.yml")
    if text is not None:
        try:
            root = yaml.parse(text)
        except yaml.YamlError:
            pass
    root.is_map = True
    mapping = root.set("Active Configurations")
    mapping.is_map = True
    mapping.set("global").scalar = profile
    target = directory / "active_input_configurations.yml"
    temp = target.with_name(target.name + ".tmp")
    try:
        temp.write_bytes(yaml.emit(root).encode("utf-8"))
        os.replace(temp, target)
    except OSError:
        temp.unlink(missing_ok=True)


def _active_global(directory: Path) -> str:
    text = _read_text(directory / "active_input_configurations.yml")
    if text is None:
        return ""
    try:
        root = yaml.parse(text)
    except yaml.YamlError:
        return ""
    mapping = root.find("Active Configurations")
    entry = mapping.find("global") if mapping else None
    return entry.scalar if entry else ""


class Editor:
    def __init__(self, pads: Pads, input_configs: Path):
        self.pads = pads
        self.dir = Path(input_configs)
        self.status = ""  # the last action's message
        self.game_status = ""
        self.profiles: list[str] = []
        self.profile = ""
        self.title_id = ""
        self.file = Path()
        self.file_exists = False
        self.player = 0
        self.live = Live()
        self._lone_file: Path | None = None
        self._active_key = "global"
        self._active_name = ""
        self._draft = InputConfig()
        self._applied = InputConfig()
        self._capture: BindingCapture | None = None
        self._devices: list[DeviceListing] = []
        self._slow_timer = 1e9  # device list / game status / automatic layout, once a second
        self._mapped_key: tuple | None = None
        self._raw_mapper = Mapper()
        self._emulated_mapper = Mapper()
        self._refresh_profiles()
        resolved = resolve_profile(self.dir)
        pick = "Default"
        if resolved.file is not None:
            pick = resolved.title_id or resolved.profile
        self.select_profile(pick)
        self.status = ""

    # ------------------------------------------------------------------------------------------------ files
    @property
    def is_title_config(self) -> bool:
        return bool(self.title_id)

    def shown_path(self, file: Path) -> str:
        try:
            return str(Path(os.path.relpath(file, self.dir)))
        except ValueError:
            return str(file)

    def _refresh_profiles(self) -> None:
        self.profiles = list_profiles(self.dir)
        if "Default" not in self.profiles:
            self.profiles.insert(0, "Default")
        for title in SKATE3_TITLE_IDS:
            if (self.dir / title / "Default.yml").is_file():
                self.profiles.append(title)
        self._lone_file = None
        resolved = resolve_profile(self.dir)
        if resolved.how == "the only .yml in input_configs":
            self._lone_file = resolved.file
            if resolved.profile not in self.profiles:
                self.profiles.append(resolved.profile)

    def select_profile(self, name: str) -> None:
        """Loads it; unsaved changes are dropped (the page asks first)."""
        self._capture = None
        self.profile = name
        self.title_id = ""
        self._active_key, self._active_name = "global", name
        if name in SKATE3_TITLE_IDS:
            self.title_id = name  # the per-game config: <title id>\Default.yml, the active file is left alone
            self.file = self.dir / name / "Default.yml"
            self._active_key = ""
        elif self._lone_file is not None and self._lone_file.stem == name and not (self.dir / "global" / f"{name}.yml").exists():
            self.file = self._lone_file
            self._active_key = ""
        else:
            self.file = self.dir / "global" / f"{name}.yml"
        self._load()
        self._slow_timer = 1e9

    def _load(self) -> None:
        self.file_exists = self.file.is_file()
        self.status = ""
        if self.file_exists:
            text = _read_text(self.file) or ""
            if not text.strip():
                self._draft = empty_file_config()  # RPCS3 reads an empty file as player 1 = Keyboard
            else:
                try:
                    self._draft = parse_input_config(text)
                    if self._draft.warnings:
                        self.status = (f"{self.shown_path(self.file)}: {len(self._draft.warnings)} warning(s), the first: "
                                       f"{self._draft.warnings[0]}")
                except yaml.YamlError as exc:
                    self._draft = empty_file_config()
                    self.status = f"Could not read {self.shown_path(self.file)} ({exc}); Save replaces it."
        else:
            self._draft = self._automatic_draft()  # nothing saved yet: what the game does now, written as a config
        self._draft.warnings.clear()
        self._applied = self._draft.copy()
        self._mapped_key = None

    def _automatic_draft(self) -> InputConfig:
        """Automatic mode as a config: each XInput pad in its own slot, the PlayStation pads in the free slots, defaults."""
        c = InputConfig()
        for p in c.players:
            p.config = defaults_for(Handler.null)
        used = [False] * GAME_SLOTS

        def assign(slot: int, h: Handler, device: str) -> None:
            p = c.players[slot]
            p.handler, p.device, p.config, p.buddy_device = h, device, defaults_for(h), ""
            used[slot] = True

        devices = self.pads.devices()
        for d in devices:
            if d.handler is Handler.xinput:
                n = _device_number_of(d.name)
                if 1 <= n <= GAME_SLOTS and not used[n - 1]:
                    assign(n - 1, d.handler, d.name)
        for d in devices:
            if d.handler in (Handler.ds3, Handler.ds4, Handler.dualsense):
                for slot in range(GAME_SLOTS):
                    if not used[slot]:
                        assign(slot, d.handler, d.name)
                        break
        return c

    def add_profile(self, raw_name: str) -> str:
        """RPCS3's Add New: an empty global\\<name>.yml. Returns "" on success, else the problem."""
        name = raw_name.strip()
        problem = ""
        if not name:
            problem = "Enter a name."
        elif any(c in name for c in '.\\/:*?"<>|'):
            problem = 'A profile name can\'t contain . \\ / : * ? " < > |'
        elif any(p.lower() == name.lower() for p in self.profiles):
            problem = f'"{name}" already exists.'
        if not problem:
            try:
                (self.dir / "global").mkdir(parents=True, exist_ok=True)
                (self.dir / "global" / f"{name}.yml").write_bytes(b"")  # RPCS3 creates an empty file
            except OSError:
                problem = f"Could not create {self.shown_path(self.dir / 'global' / (name + '.yml'))}."
        if problem:
            self.status = problem
            return problem
        self._refresh_profiles()
        self.select_profile(name)
        self.status = (f'Added the profile "{name}" (RPCS3 starts a new profile with player 1 on the keyboard). '
                       "Save makes it the one the game uses.")
        return ""

    @property
    def removable(self) -> bool:
        return self.profile != "Default" and not self.is_title_config and self.file_exists and self.file != self._lone_file

    def remove_profile(self) -> str:
        """RPCS3's Remove (not Default / per-game). Returns "" on success, else the problem."""
        if not self.removable:
            self.status = "Default and the per-game configs can't be removed."
            return self.status
        try:
            self.file.unlink()
        except OSError:
            self.status = f"Could not remove {self.shown_path(self.file)}."
            return self.status
        removed = self.profile
        if _active_global(self.dir) == removed:
            _set_active_global(self.dir, "Default")
        self._refresh_profiles()
        self.select_profile("Default")
        self.status = f'Removed the profile "{removed}".'
        return ""

    # ------------------------------------------------------------------------------------------------ players
    def set_player(self, player: int) -> None:
        self._capture = None
        self.player = min(max(player, 0), MAX_PLAYERS - 1)
        self._mapped_key = None

    def current(self) -> PlayerConfig:
        return self._draft.players[self.player]

    def draft_player(self, player: int) -> PlayerConfig:
        return self._draft.players[min(max(player, 0), MAX_PLAYERS - 1)]

    def native_handler(self) -> Handler:
        """An SDL player: the native handler of the same pad."""
        p = self.current()
        return sdl_native_handler(p.device) if p.handler is Handler.sdl else p.handler

    def set_handler(self, handler: Handler) -> None:
        """RPCS3 (PR #19289): the old handler's settings go into Saved Configurations, the new handler's come back from
        there or start from its defaults."""
        p = self.current()
        if handler is p.handler:
            return
        self._capture = None
        if p.handler is not Handler.null:
            saved = p.saved_configurations if p.saved_configurations is not None else yaml.Node()
            saved.is_map = True
            if not _default_for_handler(p):
                entry = saved.set(handler_name(p.handler))
                entry.items.clear()
                entry.is_map = True
                entry.set("Device").scalar = p.device
                entry.set("Buddy Device").scalar = p.buddy_device
                entry.items.append(("Config", pad_config_to_yaml(p.config)))
            p.saved_configurations = saved if saved.items else None
        p.handler = handler
        p.unknown_handler = ""
        p.config = defaults_for(handler)
        p.device = default_device(handler)
        entry = p.saved_configurations.find(handler_name(handler)) if p.saved_configurations is not None else None
        if entry is not None:
            d = entry.find("Device")
            if d is not None:
                p.device = d.scalar
            cfg = entry.find("Config")
            if cfg is not None:
                p.config = pad_config_from_yaml(handler, cfg)
        if self.device_detail(p.device) == "not connected":  # a connected pad of the new type is the likelier pick
            for d in self._devices:
                if d.handler is handler:
                    p.device = d.name
                    break
        self._mapped_key = None

    def device_choices(self) -> list[str]:
        h = self.current().handler
        if h is Handler.null:
            return ["Null"]
        if h is Handler.keyboard:
            return ["Keyboard"]
        out = [f"{_PREFIX[h]}{n}" for n in range(1, 5)] if h in _PREFIX else []
        for d in self._devices:
            if d.handler is h and d.name not in out:
                out.append(d.name)
        if self.current().device not in out:
            out.insert(0, self.current().device)
        return out

    def device_detail(self, device: str) -> str:
        """"connected, USB, battery 80%" / "not connected" ("" for a Null player)."""
        h = self.native_handler()
        if self.current().handler is Handler.null:
            return ""
        sdl = self.current().handler is Handler.sdl
        for d in self._devices:
            if d.handler is h and (d.name == device or (sdl and _device_number_of(d.name) == max(1, _device_number_of(device)))):
                return "connected, " + d.detail if d.detail else "connected"
        return "not connected"

    def restore_defaults(self) -> None:
        p = self.current()
        p.config = defaults_for(p.handler)
        self.status = f"Player {self.player + 1}: the {handler_name(p.handler)} defaults."
        self._mapped_key = None

    # ------------------------------------------------------------------------------------------------ saving
    @property
    def dirty(self) -> bool:
        return write_input_config(self._draft) != write_input_config(self._applied)

    def save(self) -> bool:
        # RPCS3's dialog writes the Device Class product's ids on save: Standard (Pad) = PS3 Controller, 054C:0268
        for p in self._draft.players:
            if p.handler is not Handler.null and p.config.device_class_type == 0:
                p.config.vendor_id, p.config.product_id = 1356, 616
        try:
            save_profile(self.dir, self.file, self._draft, self._active_key, self._active_name)
        except OSError as exc:
            self.status = f"Could not save: {exc}"
            return False
        self._applied = self._draft.copy()
        self.file_exists = True
        self._refresh_profiles()
        self._slow_timer = 1e9
        self.status = f"Saved {self.shown_path(self.file)}. A running game picks it up within 2 seconds."
        return True

    def revert(self) -> None:
        self._capture = None
        self._load()
        if not self.status:
            self.status = f"Back to what {self.shown_path(self.file)} holds." if self.file_exists else "Back to the automatic layout."

    # ------------------------------------------------------------------------------------------------ binding
    def binding(self, key: str) -> str:
        f = binding_field(key)
        return getattr(self.current().config, f.attr) if f else ""

    def set_binding(self, key: str, mapping: str) -> None:
        f = binding_field(key)
        if f:
            setattr(self.current().config, f.attr, mapping)

    def start_capture(self, key: str, alternative: bool) -> bool:
        """Press the input(s) on the player's device within 5 s (hold several for an '&' combo); `alternative` adds a ','
        alternative instead of replacing. Escape is never captured (the page cancels with it)."""
        if binding_field(key) is None:
            return False
        if self.current().handler is Handler.sdl:
            self.status = "This player uses RPCS3's SDL handler: switch the handler to the pad's own type to bind here."
            return False
        h = self.native_handler()
        if h is Handler.null or not handler_supported(h) or len(key_table(h).keys) <= 1:
            self.status = "Choose a handler and a device first."
            return False
        self._capture = BindingCapture(key, alternative)
        device = self.current().device
        self.status = (f"Press the input(s) for {key} on {device}" + (" (adds an alternative)" if alternative else "")
                       + ". Hold several for a combo; Esc cancels." + ("" if self.live.connected else f" ({device} is not connected.)"))
        return True

    def cancel_capture(self) -> None:
        if self._capture is None:
            return
        self.status = f"{self._capture.key} unchanged."
        self._capture = None

    @property
    def capturing(self) -> bool:
        return self._capture is not None

    @property
    def capture_key(self) -> str:
        return self._capture.key if self._capture else ""

    @property
    def capture_seconds(self) -> int:
        return int(self._capture.remaining + 0.999) if self._capture else 0

    def clear_binding(self, key: str) -> None:
        if binding_field(key) is not None:
            self.set_binding(key, "")
            self.status = f"{key} cleared."

    def _pressed_names(self, values: list[int]) -> list[str]:
        h = self.native_handler()
        table = key_table(h)
        pressed: list[str] = []
        seen: set[int] = set()  # the keyboard table names some keys twice ("Ins" / "Insert"): the first name wins
        trigger_halves = (XInputKey.lt_pos, XInputKey.lt_neg, XInputKey.rt_pos, XInputKey.rt_neg)
        for i in range(1, min(len(table.keys), len(values))):
            key = table.keys[i]
            if h is Handler.keyboard:
                if key.native >= KEYBOARD_UNSUPPORTED or key.native == 0x1B:  # Esc cancels a binding
                    continue
                if key.native in seen:
                    continue
                seen.add(key.native)
            # XInput's "LT+" / "LT-" / "RT+" / "RT-" are halves of the same trigger: a trigger press binds as "LT" / "RT"
            if h is Handler.xinput and key.native in trigger_halves:
                continue
            threshold = 0
            if key.kind in (KeyKind.left_stick, KeyKind.right_stick):
                threshold = table.thumb_max // 2
            elif key.kind in (KeyKind.left_trigger, KeyKind.right_trigger):
                threshold = table.trigger_max // 2
            elif h is Handler.mm and MM_AXIS <= key.native < MM_POV:
                threshold = 127
            if values[i] > threshold:
                pressed.append(key.name)
        return pressed

    def binding_active(self, key: str) -> bool:
        """A combo bound to this key is held now."""
        if not self.live.pressed:
            return False
        mapping = self.binding(key)
        if not mapping:
            return False
        return any(combo and all(n in self.live.pressed for n in combo) for combo in split_buttons(mapping))

    # ------------------------------------------------------------------------------------------------ the frame
    def refresh(self) -> None:
        """RPCS3's Refresh: list the devices again on the next update."""
        self._slow_timer = 1e9

    def update(self, seconds: float) -> None:
        """Once per frame: the capture, the live preview, the device list and, with no file, the automatic layout."""
        self._slow_timer += seconds
        if self._slow_timer >= 1.0:
            self._slow_timer = 0.0
            self._devices = self.pads.devices()
            if not self.file_exists and self._capture is None and not self.dirty:  # follow the pads until the layout is edited
                layout = self._automatic_draft()
                if write_input_config(layout) != write_input_config(self._applied):
                    self._draft, self._applied = layout, layout.copy()
                    self._mapped_key = None
            resolved = resolve_profile(self.dir)
            if resolved.file is None:
                self.game_status = ("The game has no config file yet: automatic mode (Xbox pads as always, PlayStation pads "
                                    "with RPCS3's defaults).")
            else:
                same = os.path.normcase(os.path.abspath(resolved.file)) == os.path.normcase(os.path.abspath(self.file))
                self.game_status = f"The game reads {self.shown_path(resolved.file)}" + ("." if same else ", not the file shown here.")

        h = self.native_handler()
        values = self.pads.raw_values(h, self.current().device) if h is not Handler.null and handler_supported(h) else []
        live = self.live
        live.values, live.connected = values, bool(values)
        live.pressed = self._pressed_names(values)

        if self._capture is not None:
            step = self._capture.update(live.pressed, seconds)
            if step == BindingCapture.DONE:
                key = self._capture.key
                combos = split_buttons(self.binding(key)) if self._capture.alternative else []
                combos.append(self._capture.held)
                self.set_binding(key, join_buttons(combos))
                self.status = f"{key}: {display_binding(self.binding(key))}"
                self._capture = None
            elif step == BindingCapture.TIMED_OUT:
                key, device = self._capture.key, self.current().device
                self.status = (f"No input: {key} unchanged." if live.connected
                               else f"{device} is not connected: pick your pad under Devices ({key} unchanged).")
                self._capture = None

        p = self.current()
        mapped_key = (p.handler, p.device, write_input_config_fragment(p))
        if self._mapped_key != mapped_key:
            self._raw_mapper = self._emulated_mapper = Mapper()
            if h is not Handler.null and handler_supported(h):
                config = translate_sdl_config(p.config, h) if p.handler is Handler.sdl else p.config
                raw = config.copy()  # the stick preview's grey dot: the input before RPCS3's processing
                raw.lstickdeadzone = raw.rstickdeadzone = raw.lstick_anti_deadzone = raw.rstick_anti_deadzone = 0
                raw.lstickmultiplier = raw.rstickmultiplier = 100
                raw.lpadsquircling = raw.rpadsquircling = 0
                raw.ltriggerthreshold = raw.rtriggerthreshold = 0
                self._raw_mapper = Mapper(h, raw)
                self._emulated_mapper = Mapper(h, config)
            self._mapped_key = mapped_key
        if live.connected:
            live.raw = self._raw_mapper.update(values, seconds)
            live.emulated = self._emulated_mapper.update(values, seconds)
            live.game = to_xbox(live.emulated)
        else:
            live.raw, live.emulated, live.game = Ps3Pad(), Ps3Pad(), XboxPad()


def write_input_config_fragment(player: PlayerConfig) -> tuple:
    """A cheap, hashable picture of a player's config (to notice edits)."""
    c = player.config
    return tuple((k, (v.axis, v.mirrored, v.shift) if hasattr(v, "axis") else v) for k, v in vars(c).items())
