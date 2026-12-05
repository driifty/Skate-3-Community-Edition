"""The controller settings port (backend/controllers) against the C++ tests' cases (tests/pad_input_tests.cpp) and their
RPCS3 fixture files (tests/data/input_configs): the launcher writes the files the game's C++ reader loads."""
from __future__ import annotations

from pathlib import Path

import pytest

from backend.controllers import ps_pads as ps
from backend.controllers import devices
from backend.controllers import yaml_lite as yaml
from backend.controllers.devices import DeviceListing, device_number, path_is_bluetooth
from backend.controllers.editor import BindingCapture, Editor
from backend.controllers.pad_config import (Handler, defaults_for, display_binding, handler_from_name, join_buttons, parse_input_config,
                                            resolve_profile, save_profile, split_buttons, write_input_config)
from backend.controllers.pad_mapping import (XBOX, Mapper, Ps3Button, convert_to_squircle_point, find_key, key_table,
                                             normalize_stick_deadzone, scaled_input, sdl_native_handler, to_xbox, translate_sdl_config)

FIXTURES = Path(__file__).resolve().parents[2] / "tests" / "data" / "input_configs"
needs_fixtures = pytest.mark.skipif(not FIXTURES.is_dir(), reason="the game repository's tests/data/input_configs")


def read(name: str) -> str:
    return (FIXTURES / name).read_bytes().decode("utf-8")


def load(name: str):
    return parse_input_config(read(name))


def has_warning(config, part: str) -> bool:
    return any(part in w for w in config.warnings)


def ps_values(model: ps.Model, handler: Handler, s: ps.Synthetic, bluetooth: bool = False) -> list[int]:
    state = ps.State()
    report = ps.synthetic_report(model, bluetooth, s)
    if model is ps.Model.ds3:
        assert ps.parse_ds3(report, state)
    else:
        assert ps.parse_input(model, bluetooth, report, state) == ps.STATE
    return [state.values[k.native] if i else 0 for i, k in enumerate(key_table(handler).keys)]


def test_yaml() -> None:
    root = yaml.parse("# c\nA:\n  B: \"x # not a comment\"\n  C: 'it''s'\n  D: plain value # comment\n  E: \"\\u00e9\\t\"\nF: {}\n")
    assert root.find("A").find("B").scalar == "x # not a comment"
    assert root.find("A").find("C").scalar == "it's"
    assert root.find("A").find("D").scalar == "plain value"
    assert root.find("A").find("E").scalar == "\u00e9\t"
    assert root.find("F").is_map and not root.find("F").items
    assert yaml.emit(yaml.parse(yaml.emit(root))) == yaml.emit(root)
    for bad in ("A:\n\tB: 1\n", "A:\n  - item\n", "A: \"open\n", "A: 1\nA: 2\n"):
        with pytest.raises(yaml.YamlError):
            yaml.parse(bad)
    assert yaml.quote_if_needed("Null") == '"Null"' and yaml.quote_if_needed("") == '""'
    assert yaml.quote_if_needed("LS X-") == "LS X-" and yaml.quote_if_needed("Options&Share,PS Button") == "Options&Share,PS Button"
    assert yaml.parse("\ufeffKey: v\r\n").find("Key").scalar == "v"


@needs_fixtures
def test_config_files_round_trip_like_the_game() -> None:
    ds4 = load("ds4_full.yml")
    assert not ds4.warnings
    p = ds4.players[0]
    assert p.handler is Handler.ds4 and p.device == "DS4 Pad #1" and p.config.ps == "Options&Share,PS Button"
    assert p.config.color_r == 255 and p.config.color_b == 128 and p.config.vendor_id == 1356 and p.config.product_id == 616
    assert p.buddy_device == "" and ds4.players[1].handler is Handler.null and ds4.players[1].device == "Null"
    # the writer reproduces RPCS3's Player 1 block byte for byte (as the C++ writer does)
    written = write_input_config(ds4)
    block = lambda s: s[:s.find("Player 2 Input:")]
    assert block(written) == block(read("ds4_full.yml").replace("\r\n", "\n"))
    assert parse_input_config(written).players[0].config == p.config


def test_handler_defaults() -> None:
    d4 = defaults_for(Handler.ds4)
    assert d4.lstickdeadzone == 40 and d4.lstick_anti_deadzone == 33 and d4.lpadsquircling == 4000 and d4.color_b == 20
    assert d4.start == "Options" and d4.select == "Share" and d4.ps == "Options&Share,PS Button"
    assert defaults_for(Handler.ds3).ps == "PS Button,Select&Start"
    assert defaults_for(Handler.ds3).lpadsquircling == 0 and defaults_for(Handler.ds3).vibration_threshold == 0
    assert defaults_for(Handler.xinput).ps == "Back&Start,Guide" and defaults_for(Handler.xinput).lstick_anti_deadzone == 4259
    assert defaults_for(Handler.sdl).cross == "South" and defaults_for(Handler.mm).ps == "Button 17"
    assert defaults_for(Handler.keyboard).cross == "X" and defaults_for(Handler.keyboard).ls_up == "W"
    assert defaults_for(Handler.null).cross == "" and defaults_for(Handler.null).led_battery_indicator_brightness == 50


@needs_fixtures
def test_hand_edited_and_bad_files() -> None:
    xi = load("xinput_only_handler.yml").players[0]
    assert xi.handler is Handler.xinput and xi.config.lstickdeadzone == 7849 and xi.config.rstickdeadzone == 8689
    assert xi.config.ltriggerthreshold == 30 and xi.config.cross == "A" and xi.buddy_device == "Null"
    ds = load("dualsense_remap.yml")
    assert not ds.warnings and ds.players[0].handler is Handler.dualsense
    assert ds.players[0].config.lstickdeadzone == 100 and ds.players[0].config.r2 == "R1,R2" and ds.players[0].config.rstickdeadzone == 40
    assert ds.players[0].saved_configurations is not None
    assert 'Saved Configurations:\n    XInput:\n      Device: "XInput Pad #1"' in write_input_config(ds)
    assert parse_input_config("Player 1 Input:\n  Handler: DualShock 4\n  Device: DS4 Pad #1\n").players[0].device == "DS4 Pad"
    ds3 = load("ds3.yml")
    assert ds3.players[0].handler is Handler.ds3 and ds3.players[2].device == "DS3 Pad #2" and ds3.players[1].handler is Handler.null
    bad = load("bad_values.yml")
    c = bad.players[0].config
    assert c.lstickmultiplier == 100 and has_warning(bad, "Left Stick Multiplier")
    assert c.color_r == 0 and has_warning(bad, "Color Value R")
    assert not c.orientation_enabled and has_warning(bad, "Orientation Enabled")
    assert c.mouse_move_mode == "Relative" and has_warning(bad, "Mouse Movement Mode")
    assert has_warning(bad, "Not A Real Key") and has_warning(bad, "Extra Key") and has_warning(bad, "Player 9 Input")
    assert bad.players[1].handler is Handler.null and bad.players[1].unknown_handler == "Skateboard Deluxe"
    assert "Handler: Skateboard Deluxe" in write_input_config(bad)
    warnings: list[str] = []
    Mapper(Handler.ds4, c, warnings)
    assert warnings and "Nonexistent" in warnings[0]
    with pytest.raises(yaml.YamlError, match="line 3"):
        parse_input_config(read("malformed.yml"))
    empty = parse_input_config("")
    assert empty.players[0].handler is Handler.keyboard and empty.players[0].device == "Keyboard"


def test_button_strings() -> None:
    assert split_buttons("Options&Share,PS Button") == [["Options", "Share"], ["PS Button"]]
    assert split_buttons("") == [] and split_buttons(",") == [[","]] and split_buttons("A,,") == [["A"], [","]]
    assert join_buttons([["PS Button"], ["Share", "Options"], ["PS Button"]]) == "Options&Share,PS Button"
    assert handler_from_name("DualShock 4") is Handler.ds4 and handler_from_name("PS Move") is Handler.move and handler_from_name("ds4") is None
    assert display_binding("") == "-" and display_binding("LS Y+&R2") == "LS Y+ + R2" and display_binding("Square,Up") == "Square, Up"


def test_mapping_ds4_defaults() -> None:
    m = Mapper(Handler.ds4, defaults_for(Handler.ds4))
    s = ps.Synthetic(cross=True, l2=200, lx=0)
    m.update(ps_values(ps.Model.ds4, Handler.ds4, s))
    x = to_xbox(m.update(ps_values(ps.Model.ds4, Handler.ds4, s)))
    assert x.buttons == XBOX.a and x.left_trigger == 200 and x.left_x == -32768
    assert abs(x.left_y) <= 256 and abs(x.right_x) <= 256
    c = to_xbox(m.update(ps_values(ps.Model.ds4, Handler.ds4, ps.Synthetic(start=True, select=True))))
    assert c.buttons & XBOX.guide and c.buttons & XBOX.start and c.buttons & XBOX.back
    assert to_xbox(m.update(ps_values(ps.Model.ds4, Handler.ds4, ps.Synthetic(start=True)))).buttons == XBOX.start


@needs_fixtures
def test_mapping_remap_file() -> None:
    m = Mapper(Handler.dualsense, load("dualsense_remap.yml").players[0].config)
    s = ps.Synthetic(square=True, r1=True, l2=64)
    x = to_xbox(m.update(ps_values(ps.Model.dualsense, Handler.dualsense, s)))
    assert x.buttons & XBOX.a and not x.buttons & XBOX.x
    assert x.buttons & XBOX.right_shoulder and x.right_trigger == 255 and x.left_trigger == 0
    s.l2 = 255
    assert to_xbox(m.update(ps_values(ps.Model.dualsense, Handler.dualsense, s))).left_trigger == 255
    s.l2 = 160  # 255 * (160 - 64) / (255 - 64) = 128
    assert to_xbox(m.update(ps_values(ps.Model.dualsense, Handler.dualsense, s))).left_trigger == 128
    assert abs(to_xbox(m.update(ps_values(ps.Model.dualsense, Handler.dualsense, ps.Synthetic(lx=168)))).left_x) <= 256


def test_stick_maths() -> None:
    assert normalize_stick_deadzone(0, 0, 40, 33, 255) == (127, 127)
    assert normalize_stick_deadzone(255, 0, 40, 33, 255) == (255, 127)
    assert normalize_stick_deadzone(20, 0, 40, 33, 255)[0] == int((1.0 + 33.0 / 255.0 / 2.0) * 127.5)
    sx, sy = convert_to_squircle_point(255, 127, 4000)
    assert sx == 255 and sy in (127, 128)
    dx, dy = convert_to_squircle_point(218, 218, 4000)
    assert dx > 218 and dy > 218
    assert scaled_input(128, 0, 255) == 128 and scaled_input(10, 0, 255, 20) == 0


def test_mapping_xinput_keyboard_mm() -> None:
    m = Mapper(Handler.xinput, defaults_for(Handler.xinput))
    t = key_table(Handler.xinput)
    v = [0] * len(t.keys)
    v[find_key(t, "RT")], v[find_key(t, "A")], v[find_key(t, "LS X+")] = 30, 255, 32767
    x = to_xbox(m.update(v))
    assert x.buttons == XBOX.a and x.right_trigger == 0 and x.left_x == 32767
    v[find_key(t, "RT")] = 255
    assert to_xbox(m.update(v)).right_trigger == 255


@needs_fixtures
def test_mapping_sdl_keyboard_mm_files() -> None:
    sdl = load("sdl_ps5.yml").players[0]
    assert sdl.handler is Handler.sdl and sdl_native_handler(sdl.device) is Handler.dualsense
    native = translate_sdl_config(sdl.config, Handler.dualsense)
    assert native.cross == "Cross" and native.square == "Square" and native.l2 == "L2" and native.ps == "Options&Share,PS Button"
    assert native.lstickdeadzone == 62 and native.ltriggerthreshold == 26
    assert sdl_native_handler("Xbox Wireless Controller 1") is Handler.xinput
    assert translate_sdl_config(sdl.config, Handler.xinput).cross == "A"
    warnings: list[str] = []
    m = Mapper(Handler.keyboard, load("keyboard.yml").players[0].config, warnings)
    assert warnings
    t = key_table(Handler.keyboard)
    v = [0] * len(t.keys)
    v[find_key(t, "Space")] = v[find_key(t, "A")] = 255
    pad = m.update(v, 0.010)
    assert (pad.pressed >> Ps3Button.cross) & 1 and not (pad.pressed >> Ps3Button.square) & 1 and pad.lx == 64
    assert m.update(v, 0.020).lx == 16
    v[find_key(t, "Shift Left")] = 255
    assert (m.update(v, 0.0).pressed >> Ps3Button.square) & 1
    mm = Mapper(Handler.mm, load("mmjoystick.yml").players[0].config)
    tm = key_table(Handler.mm)
    assert find_key(tm, "POV Up") > 0 and find_key(tm, "Button 32") > 0 and find_key(tm, "V-") > 0
    vm = [0] * len(tm.keys)
    vm[find_key(tm, "Z+")] = 20
    assert not (mm.update(vm).pressed >> Ps3Button.l2) & 1
    vm[find_key(tm, "Z+")] = 255
    assert mm.update(vm)[Ps3Button.l2] == 255


def test_reports_usb_and_bluetooth() -> None:
    for model, handler in ((ps.Model.ds4, Handler.ds4), (ps.Model.dualsense, Handler.dualsense), (ps.Model.ds3, Handler.ds3)):
        for bluetooth in ((False, True) if model is not ps.Model.ds3 else (False,)):
            v = ps_values(model, handler, ps.Synthetic(cross=True, lx=0, hat=2, r2=99), bluetooth)
            t = key_table(handler)
            assert v[find_key(t, "Cross")] == 255 and v[find_key(t, "LS X-")] == 255 and v[find_key(t, "Right")] == 255
            assert v[find_key(t, "R2")] == 99 and v[find_key(t, "Circle")] == 0
    state = ps.State()
    assert ps.parse_input(ps.Model.ds4, True, bytes([0x01] + [0] * 9), state) == ps.NEED_FULL_MODE
    broken = bytearray(ps.synthetic_report(ps.Model.dualsense, True, ps.Synthetic()))
    broken[10] ^= 0xFF  # the CRC no longer matches
    assert ps.parse_input(ps.Model.dualsense, True, bytes(broken), state) == ps.IGNORED
    assert ps.model_for(0x054C, 0x0CE6) is ps.Model.dualsense and ps.model_for(0x1234, 1) is None
    assert path_is_bluetooth(r"\\?\hid#{00001124-0000-1000-8000-00805f9b34fb}_vid&0002054c_pid&09cc") and not path_is_bluetooth(r"\\?\hid#vid_054c&pid_09cc")
    assert device_number("DS4 Pad #2") == 2 and device_number("Keyboard") == 0


def test_binding_capture() -> None:
    f = 1.0 / 60.0
    rest = ["LT-", "RT-"]
    c = BindingCapture("Cross", False)
    assert c.update(rest, f) == "waiting"
    for _ in range(20):
        assert c.update(rest, f) == "waiting"  # resting inputs never count
    assert c.update(rest + ["A"], f) == "waiting" and c.update(rest + ["A"], f) == "waiting"
    assert c.update(rest, f) == "done" and c.held == ["A"]
    c = BindingCapture("Cross", False)  # the button that started it is held: it counts once let go and pressed again
    assert c.update(["A"], f) == "waiting" and c.update(["A"], f) == "waiting"
    assert c.update([], f) == "waiting" and not c.held
    assert c.update(["A"], f) == "waiting" and c.update([], f) == "done" and c.held == ["A"]
    c = BindingCapture("Cross", False)  # a combo: held together, let go in any order
    c.update(rest, f); c.update(rest + ["LB"], f); c.update(rest + ["LB", "A"], f)
    assert c.update(rest + ["A"], f) == "waiting" and c.update(rest, f) == "done" and c.held == ["LB", "A"]
    c = BindingCapture("Cross", False)  # nothing within 5 s
    step = "waiting"
    for _ in range(400):
        if step != "waiting":
            break
        step = c.update(rest, f)
    assert step == "timed_out" and not c.held


class ScriptedDs4:
    """The C++ tests' virtual DualShock 4, by update: 0-59 neutral, 60-179 Cross, 180-239 Cross + left stick right, 240-269
    neutral, 270-329 R2 200 + left stick up, 330-359 neutral, 360-389 d-pad up, 390-419 neutral, 420-434 Circle."""

    def __init__(self) -> None:
        self.frame = 0

    def devices(self) -> list[DeviceListing]:
        return [DeviceListing(Handler.keyboard, "Keyboard"), DeviceListing(Handler.ds4, "DS4 Pad #1", "virtual, USB reports")]

    def raw_values(self, handler: Handler, device: str) -> list[int]:
        if handler is not Handler.ds4 or device != "DS4 Pad #1":
            return []
        f = self.frame % 480
        s = ps.Synthetic(cross=60 <= f < 240, lx=255 if 180 <= f < 240 else 128, circle=420 <= f < 435, hat=0 if 360 <= f < 390 else 8)
        if 270 <= f < 330:
            s.r2, s.ly = 200, 0
        return ps_values(ps.Model.ds4, Handler.ds4, s)


def test_editor_binds_saves_and_the_game_reads_it(tmp_path: Path) -> None:
    pads = ScriptedDs4()
    editor = Editor(pads, tmp_path)

    def step() -> None:
        pads.frame += 1
        editor.update(1.0 / 60.0)

    while pads.frame < 100:
        step()
    assert editor.profile == "Default" and not editor.file_exists and editor.profiles == ["Default"]
    assert editor.current().handler is Handler.ds4 and editor.current().device == "DS4 Pad #1" and editor.draft_player(1).handler is Handler.null
    assert editor.device_detail("DS4 Pad #1").startswith("connected") and editor.device_detail("DS4 Pad #2") == "not connected"
    assert editor.live.connected and editor.binding_active("Cross") and not editor.binding_active("Circle") and editor.live.game.buttons == XBOX.a
    assert not editor.dirty and "automatic" in editor.game_status
    while pads.frame < 245:
        step()
    assert editor.start_capture("Cross", False) and editor.capturing and editor.capture_seconds == 5
    while editor.capturing and pads.frame < 400:
        step()
    assert not editor.capturing and editor.current().config.cross == "LS Y+&R2" and display_binding(editor.current().config.cross) == "LS Y+ + R2"
    while pads.frame < 335:
        step()
    assert editor.start_capture("Square", True)
    while editor.capturing and pads.frame < 450:
        step()
    assert editor.current().config.square == "Square,Up"
    editor.clear_binding("Circle")
    assert editor.current().config.circle == ""
    assert not editor.start_capture("Battery", False)
    editor.set_handler(Handler.dualsense)
    assert editor.current().handler is Handler.dualsense and editor.current().saved_configurations is not None and editor.current().config.cross == "Cross"
    editor.set_handler(Handler.ds4)
    assert editor.current().config.cross == "LS Y+&R2" and editor.current().device == "DS4 Pad #1"
    assert editor.dirty
    editor.restore_defaults()
    assert editor.current().config.cross == "Cross"
    editor.revert()
    assert not editor.dirty and editor.current().config.cross == "Cross"
    editor.current().config.cross = "LS Y+&R2"
    editor.current().config.circle = ""
    assert editor.save()
    assert not editor.dirty and editor.file_exists and (tmp_path / "global" / "Default.yml").is_file()
    assert not (tmp_path / "global" / "Default.yml.tmp").exists()
    saved = parse_input_config((tmp_path / "global" / "Default.yml").read_text(encoding="utf-8"))
    p = saved.players[0]
    assert p.handler is Handler.ds4 and p.config.cross == "LS Y+&R2" and p.config.circle == "" and p.config.vendor_id == 1356
    assert resolve_profile(tmp_path).profile == "Default"
    assert editor.add_profile("Mine") == "" and editor.profile == "Mine" and editor.current().handler is Handler.keyboard
    assert editor.add_profile("mine") != "" and editor.add_profile("a/b") != ""
    assert editor.save() and resolve_profile(tmp_path).profile == "Mine"  # Save makes it the one the game uses
    assert editor.remove_profile() == "" and editor.profile == "Default" and resolve_profile(tmp_path).profile == "Default"


@needs_fixtures
def test_profile_files(tmp_path: Path) -> None:
    ds4 = read("ds4_full.yml")
    (tmp_path / "MyPad.yml").write_text(ds4)
    assert resolve_profile(tmp_path).how == "the only .yml in input_configs"
    (tmp_path / "global").mkdir()
    (tmp_path / "global" / "Default.yml").write_text(ds4)
    assert resolve_profile(tmp_path).profile == "Default"
    (tmp_path / "global" / "Skate.yml").write_text(ds4)
    (tmp_path / "active_input_configurations.yml").write_text("Active Configurations:\n  global: Skate\n")
    assert resolve_profile(tmp_path).profile == "Skate"
    (tmp_path / "BLES00760").mkdir()
    (tmp_path / "BLES00760" / "Default.yml").write_text(ds4)
    per_game = resolve_profile(tmp_path)
    assert per_game.title_id == "BLES00760" and per_game.file.name == "Default.yml"
    save_profile(tmp_path, tmp_path / "global" / "Mine.yml", parse_input_config(ds4), "global", "Mine")
    active = yaml.parse((tmp_path / "active_input_configurations.yml").read_text())
    assert active.find("Active Configurations").find("global").scalar == "Mine"


@pytest.mark.skipif(not devices.WINDOWS, reason="winmm joysticks are Windows only")
def test_a_faulting_joystick_driver_does_not_stop_the_launcher(monkeypatch) -> None:
    """A tester's launcher died at start-up: joyGetPosEx faulted inside the joystick driver ("access violation writing
    0x0000000000000000"), which ctypes raises as OSError. The listing goes on without winmm joysticks, and winmm is not called
    again in that run."""
    calls = {"count": 0, "pos": 0}

    class FaultingWinmm:
        def joyGetNumDevs(self):
            calls["count"] += 1
            return 16

        def joyGetPosEx(self, joystick, info):
            calls["pos"] += 1
            raise OSError("exception: access violation writing 0x0000000000000000")

        def joyGetDevCapsW(self, joystick, caps, size):
            return 0

    monkeypatch.setattr(devices, "_winmm", FaultingWinmm())
    monkeypatch.setattr(devices, "_winmm_broken", False)
    manager = devices.DeviceManager()  # not started: no HID thread
    listed = manager.devices()
    assert listed[0].handler is Handler.keyboard and not any(d.handler is Handler.mm for d in listed)
    assert devices._winmm_broken and calls == {"count": 1, "pos": 1}
    assert manager.devices()[0].handler is Handler.keyboard and calls == {"count": 1, "pos": 1}, "winmm is left alone afterwards"
    assert manager.raw_values(Handler.mm, "Joystick #1") == [] and calls["pos"] == 1
