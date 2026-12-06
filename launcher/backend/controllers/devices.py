"""The pads the controller page can see, read live (Windows, ctypes only): port of the device side of src/input/pad_manager.cpp
and src/input/hid_win32.cpp.

  - XInput pads (xinput1_4's XInputGetStateEx for the Guide button, else XInputGetState): "XInput Pad #1".."#4"
  - DualShock 3 / DualShock 4 / DualSense over HID (SetupAPI + hid.dll): "DS4 Pad #1"..., numbered per model in path order
    as the game numbers them; each pad is read on its own thread (a blocking ReadFile; the DS3 is polled as a feature report,
    DsHidMini SXS mode)
  - winmm joysticks: "Joystick #1".."#16"
  - the keyboard (GetAsyncKeyState, only while one of this process's windows has the focus)

raw_values(handler, device) gives the device's inputs in pad_mapping.key_table(handler) order, as the C++ Manager does.
Devices are opened shared: the game can read the same pads at the same time. Nothing is written to a pad.
"""
from __future__ import annotations

import ctypes
import os
import sys
import threading
import time
from ctypes import wintypes
from dataclasses import dataclass

from . import ps_pads as ps
from .pad_config import Handler
from .pad_mapping import KEYBOARD_UNSUPPORTED, MM_AXIS, MM_POV, XInputKey, key_table

WINDOWS = sys.platform == "win32"


@dataclass(frozen=True)
class DeviceListing:
    handler: Handler
    name: str         # RPCS3's device name ("DS4 Pad #1")
    detail: str = ""  # "USB" / "Bluetooth, battery 80%" ...


def device_number(name: str) -> int:
    """The trailing number of a device name ("DS4 Pad #2" -> 2); 0 when there is none."""
    stripped = name.rstrip(" ")
    digits = len(stripped) - len(stripped.rstrip("0123456789"))
    return int(stripped[-digits:]) if digits else 0


_HANDLER_OF = {ps.Model.ds3: Handler.ds3, ps.Model.ds4: Handler.ds4, ps.Model.dualsense: Handler.dualsense}
_MODEL_OF = {v: k for k, v in _HANDLER_OF.items()}

# Winmm joysticks (RPCS3's MMJoystick handler) are read through the joystick driver, and a bad driver can fault inside the call: a
# tester's launcher died at start-up with "OSError: exception: access violation writing 0x0000000000000000" from joyGetPosEx
# (2026-12-05). ctypes turns that fault into an OSError; the first one switches winmm joysticks off for the rest of the run, so
# the launcher (the Controllers page, its automatic draft) still opens with the keyboard, XInput and PlayStation pads.
_winmm_broken = False


def _winmm_call(function, *args):
    """function(*args), or None once a winmm call has faulted (this one or an earlier one)."""
    global _winmm_broken
    if _winmm_broken:
        return None
    try:
        return function(*args)
    except OSError as error:
        _winmm_broken = True
        print(f"controllers: winmm joysticks switched off, the joystick driver faulted ({error})", file=sys.stderr)
        return None


# ---------------------------------------------------------------------------------------------------------------- Win32
if WINDOWS:
    _kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    _user32 = ctypes.WinDLL("user32", use_last_error=True)
    _setupapi = ctypes.WinDLL("setupapi", use_last_error=True)
    _hid = ctypes.WinDLL("hid", use_last_error=True)
    _winmm = ctypes.WinDLL("winmm")

    class GUID(ctypes.Structure):
        _fields_ = [("Data1", wintypes.DWORD), ("Data2", wintypes.WORD), ("Data3", wintypes.WORD), ("Data4", ctypes.c_ubyte * 8)]

    class SP_DEVICE_INTERFACE_DATA(ctypes.Structure):
        _fields_ = [("cbSize", wintypes.DWORD), ("InterfaceClassGuid", GUID), ("Flags", wintypes.DWORD), ("Reserved", ctypes.c_size_t)]

    class HIDD_ATTRIBUTES(ctypes.Structure):
        _fields_ = [("Size", wintypes.ULONG), ("VendorID", wintypes.USHORT), ("ProductID", wintypes.USHORT), ("VersionNumber", wintypes.USHORT)]

    class HIDP_CAPS(ctypes.Structure):
        _fields_ = [("Usage", wintypes.USHORT), ("UsagePage", wintypes.USHORT), ("InputReportByteLength", wintypes.USHORT),
                    ("OutputReportByteLength", wintypes.USHORT), ("FeatureReportByteLength", wintypes.USHORT),
                    ("Reserved", wintypes.USHORT * 17), ("Fields", wintypes.USHORT * 10)]

    class XINPUT_GAMEPAD(ctypes.Structure):
        _fields_ = [("wButtons", wintypes.WORD), ("bLeftTrigger", ctypes.c_ubyte), ("bRightTrigger", ctypes.c_ubyte),
                    ("sThumbLX", ctypes.c_short), ("sThumbLY", ctypes.c_short), ("sThumbRX", ctypes.c_short), ("sThumbRY", ctypes.c_short)]

    class XINPUT_STATE(ctypes.Structure):
        _fields_ = [("dwPacketNumber", wintypes.DWORD), ("Gamepad", XINPUT_GAMEPAD)]

    class JOYINFOEX(ctypes.Structure):
        _fields_ = [("dwSize", wintypes.DWORD), ("dwFlags", wintypes.DWORD), ("dwXpos", wintypes.DWORD), ("dwYpos", wintypes.DWORD),
                    ("dwZpos", wintypes.DWORD), ("dwRpos", wintypes.DWORD), ("dwUpos", wintypes.DWORD), ("dwVpos", wintypes.DWORD),
                    ("dwButtons", wintypes.DWORD), ("dwButtonNumber", wintypes.DWORD), ("dwPOV", wintypes.DWORD),
                    ("dwReserved1", wintypes.DWORD), ("dwReserved2", wintypes.DWORD)]

    class JOYCAPSW(ctypes.Structure):
        _fields_ = [("wMid", wintypes.WORD), ("wPid", wintypes.WORD), ("szPname", wintypes.WCHAR * 32), ("wXmin", wintypes.UINT),
                    ("wXmax", wintypes.UINT), ("wYmin", wintypes.UINT), ("wYmax", wintypes.UINT), ("wZmin", wintypes.UINT),
                    ("wZmax", wintypes.UINT), ("wNumButtons", wintypes.UINT), ("wPeriodMin", wintypes.UINT), ("wPeriodMax", wintypes.UINT),
                    ("wRmin", wintypes.UINT), ("wRmax", wintypes.UINT), ("wUmin", wintypes.UINT), ("wUmax", wintypes.UINT),
                    ("wVmin", wintypes.UINT), ("wVmax", wintypes.UINT), ("wCaps", wintypes.UINT), ("wMaxAxes", wintypes.UINT),
                    ("wNumAxes", wintypes.UINT), ("wMaxButtons", wintypes.UINT), ("szRegKey", wintypes.WCHAR * 32),
                    ("szOEMVxD", wintypes.WCHAR * 260)]

    INVALID_HANDLE_VALUE = wintypes.HANDLE(-1).value
    _kernel32.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID, wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE]
    _kernel32.CreateFileW.restype = wintypes.HANDLE
    _kernel32.ReadFile.argtypes = [wintypes.HANDLE, wintypes.LPVOID, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]
    _kernel32.ReadFile.restype = wintypes.BOOL
    _kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
    _kernel32.CancelIoEx.argtypes = [wintypes.HANDLE, wintypes.LPVOID]
    _setupapi.SetupDiGetClassDevsW.argtypes = [ctypes.POINTER(GUID), wintypes.LPCWSTR, wintypes.HWND, wintypes.DWORD]
    _setupapi.SetupDiGetClassDevsW.restype = wintypes.HANDLE
    _setupapi.SetupDiEnumDeviceInterfaces.argtypes = [wintypes.HANDLE, wintypes.LPVOID, ctypes.POINTER(GUID), wintypes.DWORD,
                                                      ctypes.POINTER(SP_DEVICE_INTERFACE_DATA)]
    _setupapi.SetupDiGetDeviceInterfaceDetailW.argtypes = [wintypes.HANDLE, ctypes.POINTER(SP_DEVICE_INTERFACE_DATA), wintypes.LPVOID,
                                                           wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]
    _setupapi.SetupDiDestroyDeviceInfoList.argtypes = [wintypes.HANDLE]
    _hid.HidD_GetHidGuid.argtypes = [ctypes.POINTER(GUID)]
    _hid.HidD_GetAttributes.argtypes = [wintypes.HANDLE, ctypes.POINTER(HIDD_ATTRIBUTES)]
    _hid.HidD_GetPreparsedData.argtypes = [wintypes.HANDLE, ctypes.POINTER(ctypes.c_void_p)]
    _hid.HidD_FreePreparsedData.argtypes = [ctypes.c_void_p]
    _hid.HidP_GetCaps.argtypes = [ctypes.c_void_p, ctypes.POINTER(HIDP_CAPS)]
    _hid.HidP_GetCaps.restype = ctypes.c_long
    _hid.HidD_GetFeature.argtypes = [wintypes.HANDLE, wintypes.LPVOID, wintypes.ULONG]
    _hid.HidD_SetNumInputBuffers.argtypes = [wintypes.HANDLE, wintypes.ULONG]
    _user32.GetAsyncKeyState.argtypes = [ctypes.c_int]
    _user32.GetAsyncKeyState.restype = ctypes.c_short
    _user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
    _winmm.joyGetPosEx.argtypes = [wintypes.UINT, ctypes.POINTER(JOYINFOEX)]
    _winmm.joyGetDevCapsW.argtypes = [ctypes.c_size_t, ctypes.POINTER(JOYCAPSW), wintypes.UINT]

    _XINPUT_GET_STATE = None
    _XINPUT_GET_STATE_EX = None
    for _dll in ("xinput1_4", "xinput9_1_0", "xinput1_3"):
        try:
            _x = ctypes.WinDLL(_dll)
        except OSError:
            continue
        _XINPUT_GET_STATE = _x.XInputGetState
        _XINPUT_GET_STATE.argtypes = [wintypes.DWORD, ctypes.POINTER(XINPUT_STATE)]
        _XINPUT_GET_STATE.restype = wintypes.DWORD
        try:  # XInputGetStateEx (ordinal 100: the Guide button), as RPCS3's XInput handler loads it
            _ex = ctypes.WINFUNCTYPE(wintypes.DWORD, wintypes.DWORD, ctypes.POINTER(XINPUT_STATE))((100, _x))
            _XINPUT_GET_STATE_EX = _ex
        except (AttributeError, OSError):
            _XINPUT_GET_STATE_EX = None
        break

GENERIC_READ, GENERIC_WRITE = 0x80000000, 0x40000000
FILE_SHARE_READ, FILE_SHARE_WRITE, OPEN_EXISTING = 1, 2, 3
DIGCF_PRESENT, DIGCF_DEVICEINTERFACE = 0x2, 0x10
HIDP_STATUS_SUCCESS = 0x00110000
JOY_RETURNALL, JOY_POVCENTERED, JOYERR_NOERROR = 0xFF, 0xFFFF, 0
JOYCAPS_HASZ, JOYCAPS_HASR, JOYCAPS_HASU, JOYCAPS_HASV, JOYCAPS_HASPOV = 0x1, 0x2, 0x4, 0x8, 0x10


@dataclass
class HidInfo:
    path: str
    vendor: int = 0
    product: int = 0
    input_length: int = 0
    feature_length: int = 0
    bluetooth: bool = False


def path_is_bluetooth(path: str) -> bool:
    """Bluetooth classic HID interfaces carry the HID service class GUID; their hardware id uses vendor id source 2."""
    lower = path.lower()
    return "{00001124-0000-1000-8000-00805f9b34fb}" in lower or "_vid&0002" in lower


def _hid_enumerate(ids: list[tuple[int, int]]) -> list[HidInfo]:
    found: list[HidInfo] = []
    if not WINDOWS:
        return found
    guid = GUID()
    _hid.HidD_GetHidGuid(ctypes.byref(guid))
    dev_set = _setupapi.SetupDiGetClassDevsW(ctypes.byref(guid), None, None, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE)
    if dev_set in (None, INVALID_HANDLE_VALUE):
        return found
    vendors = {f"{vid:04x}" for vid, _ in ids}
    try:
        index = 0
        while True:
            iface = SP_DEVICE_INTERFACE_DATA()
            iface.cbSize = ctypes.sizeof(SP_DEVICE_INTERFACE_DATA)
            if not _setupapi.SetupDiEnumDeviceInterfaces(dev_set, None, ctypes.byref(guid), index, ctypes.byref(iface)):
                break
            index += 1
            size = wintypes.DWORD(0)
            _setupapi.SetupDiGetDeviceInterfaceDetailW(dev_set, ctypes.byref(iface), None, 0, ctypes.byref(size), None)
            if size.value < 8:
                continue
            buffer = ctypes.create_string_buffer(size.value)
            ctypes.cast(buffer, ctypes.POINTER(wintypes.DWORD))[0] = 8 if ctypes.sizeof(ctypes.c_void_p) == 8 else 6  # cbSize
            if not _setupapi.SetupDiGetDeviceInterfaceDetailW(dev_set, ctypes.byref(iface), buffer, size, None, None):
                continue
            path = ctypes.wstring_at(ctypes.addressof(buffer) + 4)
            lower = path.lower()
            # the interface path names the vendor: skip other vendors' devices without opening them
            if not any(f"vid_{v}" in lower or f"_vid&0002{v}" in lower or f"_vid&0001{v}" in lower for v in vendors):
                continue
            handle = _kernel32.CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, None, OPEN_EXISTING, 0, None)
            if handle in (None, INVALID_HANDLE_VALUE):
                continue
            try:
                attributes = HIDD_ATTRIBUTES()
                attributes.Size = ctypes.sizeof(HIDD_ATTRIBUTES)
                if not _hid.HidD_GetAttributes(handle, ctypes.byref(attributes)):
                    continue
                info = HidInfo(path, attributes.VendorID, attributes.ProductID)
                preparsed = ctypes.c_void_p()
                if _hid.HidD_GetPreparsedData(handle, ctypes.byref(preparsed)):
                    caps = HIDP_CAPS()
                    if _hid.HidP_GetCaps(preparsed, ctypes.byref(caps)) == HIDP_STATUS_SUCCESS:
                        info.input_length, info.feature_length = caps.InputReportByteLength, caps.FeatureReportByteLength
                    _hid.HidD_FreePreparsedData(preparsed)
            finally:
                _kernel32.CloseHandle(handle)
            if (info.vendor, info.product) not in ids:
                continue
            info.bluetooth = path_is_bluetooth(path)
            found.append(info)
    finally:
        _setupapi.SetupDiDestroyDeviceInfoList(dev_set)
    found.sort(key=lambda i: i.path)
    return found


class _HidPad:
    """One PlayStation pad: its own reader thread keeps `state` fresh."""

    def __init__(self, model: ps.Model, number: int, info: HidInfo):
        self.model, self.number, self.info = model, number, info
        self.state = ps.State(edge=model is ps.Model.dualsense and info.product == 0x0DF2)
        self.has_state = False
        self.dead = False
        self.lock = threading.Lock()
        self.handle = None
        self.ds3_report_id = 0
        self._stop = False
        self._thread: threading.Thread | None = None

    def open(self) -> bool:
        handle = _kernel32.CreateFileW(self.info.path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, None, OPEN_EXISTING, 0, None)
        if handle in (None, INVALID_HANDLE_VALUE):
            handle = _kernel32.CreateFileW(self.info.path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, None, OPEN_EXISTING, 0, None)
        if handle in (None, INVALID_HANDLE_VALUE):
            return False
        self.handle = handle
        _hid.HidD_SetNumInputBuffers(handle, 64)
        if self.model is ps.Model.ds3:
            for report_id in ps.DS3_FEATURE_IDS:
                if self._feature(report_id) is not None:
                    self.ds3_report_id = report_id
                    break
            else:
                self.close()
                return False  # Windows needs the DsHidMini driver in SXS mode for a DS3's input
        elif self.model is ps.Model.dualsense:
            self._feature(0x09)  # pairing info: switches a Bluetooth DualSense to full reports
        self._thread = threading.Thread(target=self._run, daemon=True, name=f"pad-{ps.DEVICE_PREFIX[self.model]}{self.number}")
        self._thread.start()
        return True

    def _feature(self, report_id: int) -> bytes | None:
        length = self.info.feature_length or 64
        buffer = (ctypes.c_ubyte * length)()
        buffer[0] = report_id
        if not _hid.HidD_GetFeature(self.handle, buffer, length):
            return None
        return bytes(buffer)

    def _run(self) -> None:
        length = max(self.info.input_length, 64)
        buffer = (ctypes.c_ubyte * length)()
        last_full_mode = 0.0
        while not self._stop:
            if self.model is ps.Model.ds3:
                report = self._feature(self.ds3_report_id)
                if report is None:
                    self.dead = True
                    return
                with self.lock:
                    state = ps.State(list(self.state.values), self.state.battery_percent, self.state.cable, self.state.edge)
                if ps.parse_ds3(report[1:], state):
                    with self.lock:
                        self.state, self.has_state = state, True
                time.sleep(0.004)
                continue
            read = wintypes.DWORD(0)
            if not _kernel32.ReadFile(self.handle, buffer, length, ctypes.byref(read), None):
                if not self._stop:
                    self.dead = True
                return
            report = bytes(buffer[:read.value])
            with self.lock:
                state = ps.State(list(self.state.values), self.state.battery_percent, self.state.cable, self.state.edge)
            parsed = ps.parse_input(self.model, self.info.bluetooth, report, state)
            # the DS4 wireless adapter reports without a paired pad: byte 31 bit 0x04 = not connected
            unpaired = self.info.product == 0x0BA0 and not self.info.bluetooth and len(report) > 31 and bool(report[31] & 0x04)
            if parsed == ps.STATE:
                with self.lock:
                    self.state, self.has_state = state, not unpaired
            elif parsed == ps.NEED_FULL_MODE and time.monotonic() - last_full_mode > 1.0:
                last_full_mode = time.monotonic()
                self._feature(ps.full_mode_feature(self.model))

    def close(self) -> None:
        self._stop = True
        if self.handle is not None:
            _kernel32.CancelIoEx(self.handle, None)
            if self._thread is not None:
                self._thread.join(timeout=0.5)
            _kernel32.CloseHandle(self.handle)
            self.handle = None

    def values(self) -> list[int]:
        """The pad's inputs in its handler's key table order; [] before the first report."""
        with self.lock:
            if not self.has_state:
                return []
            state_values = list(self.state.values)
        return [state_values[k.native] if i else 0 for i, k in enumerate(key_table(_HANDLER_OF[self.model]).keys)]

    def detail(self) -> str:
        text = "Bluetooth" if self.info.bluetooth else "USB"
        with self.lock:
            battery = self.state.battery_percent
        return text + (f", battery {battery}%" if battery >= 0 else "")


class DeviceManager:
    """The pads, read while start()ed (the controller page shows); stop() closes them."""

    def __init__(self) -> None:
        self._pads: list[_HidPad] = []
        self._lock = threading.Lock()
        self._stop = threading.Event()
        self._thread: threading.Thread | None = None
        self._xinput_retry = [0.0] * 4
        self._joystick_retry = [0.0] * 16

    # ------------------------------------------------------------------------------------------------ lifetime
    def start(self) -> None:
        if not WINDOWS or (self._thread and self._thread.is_alive()):
            return
        self._stop.clear()
        self._thread = threading.Thread(target=self._enumerate_loop, daemon=True, name="pad-enumeration")
        self._thread.start()

    def stop(self) -> None:
        self._stop.set()
        if self._thread is not None:
            self._thread.join(timeout=1.0)
            self._thread = None
        with self._lock:
            pads, self._pads = self._pads, []
        for pad in pads:
            pad.close()

    def refresh(self) -> None:
        """RPCS3's Refresh: look for pads again now."""
        if WINDOWS:
            threading.Thread(target=self._enumerate, daemon=True).start()

    def _enumerate_loop(self) -> None:
        while not self._stop.is_set():
            self._enumerate()
            self._stop.wait(2.0)  # RPCS3 re-enumerates HID pads every 2 s

    def _enumerate(self) -> None:
        ids = [i for model in ps.Model for i in ps.DEVICE_IDS[model]]
        found = _hid_enumerate(ids)
        paths = {f.path for f in found}
        with self._lock:
            lost = [p for p in self._pads if p.dead or p.info.path not in paths]
            self._pads = [p for p in self._pads if p not in lost]
            known = {p.info.path for p in self._pads}
        for pad in lost:
            pad.close()
        for info in found:
            if info.path in known or self._stop.is_set():
                continue
            model = ps.model_for(info.vendor, info.product)
            if model is None:
                continue
            with self._lock:
                number = 1
                while any(p.model is model and p.number == number for p in self._pads):
                    number += 1
            pad = _HidPad(model, number, info)
            if pad.open():
                with self._lock:
                    self._pads.append(pad)

    # ------------------------------------------------------------------------------------------------ reading
    def devices(self) -> list[DeviceListing]:
        out = [DeviceListing(Handler.keyboard, "Keyboard")]
        if not WINDOWS:
            return out
        for user in range(4):
            if self._xinput(user, False) is not None:
                out.append(DeviceListing(Handler.xinput, f"XInput Pad #{user + 1}"))
        with self._lock:
            pads = [p for p in self._pads if not p.dead]
        for pad in pads:
            out.append(DeviceListing(_HANDLER_OF[pad.model], f"{ps.DEVICE_PREFIX[pad.model]}{pad.number}", pad.detail()))
        for joystick in range(min(_winmm_call(_winmm.joyGetNumDevs) or 0, 16)):
            info = JOYINFOEX(dwSize=ctypes.sizeof(JOYINFOEX), dwFlags=JOY_RETURNALL)
            if _winmm_call(_winmm.joyGetPosEx, joystick, ctypes.byref(info)) == JOYERR_NOERROR:
                out.append(DeviceListing(Handler.mm, f"Joystick #{joystick + 1}"))
        return out

    def raw_values(self, handler: Handler, device: str) -> list[int]:
        """The device's inputs in key_table(handler) order; [] when it is not connected."""
        if not WINDOWS:
            return []
        number = max(1, device_number(device))
        if handler is Handler.xinput:
            state = self._xinput(number - 1, True)
            return self._xinput_values(state) if state is not None else []
        if handler in _MODEL_OF:
            model = _MODEL_OF[handler]
            with self._lock:
                pad = next((p for p in self._pads if p.model is model and p.number == number and not p.dead), None)
            return pad.values() if pad else []
        if handler is Handler.mm:
            return self._joystick_values(number - 1)
        if handler is Handler.keyboard:
            return self._keyboard_values()
        return []

    def _xinput(self, user: int, with_guide: bool):
        if _XINPUT_GET_STATE is None or not 0 <= user < 4 or time.monotonic() < self._xinput_retry[user]:
            return None
        state = XINPUT_STATE()
        function = _XINPUT_GET_STATE_EX if with_guide and _XINPUT_GET_STATE_EX is not None else _XINPUT_GET_STATE
        if function(user, ctypes.byref(state)) != 0:
            self._xinput_retry[user] = time.monotonic() + 1.0  # an empty slot is asked again once a second
            return None
        return state

    @staticmethod
    def _xinput_values(state) -> list[int]:
        g = state.Gamepad
        X = XInputKey

        def pos(v: int) -> int:
            return v if v > 0 else 0

        def neg(v: int) -> int:
            return -(v + 1) if v < 0 else 0

        bits = {X.a: 0x1000, X.b: 0x2000, X.x: 0x4000, X.y: 0x8000, X.left: 0x0004, X.right: 0x0008, X.up: 0x0001, X.down: 0x0002,
                X.lb: 0x0100, X.rb: 0x0200, X.ls: 0x0040, X.rs: 0x0080, X.start: 0x0010, X.back: 0x0020, X.guide: 0x0400}
        lt, rt = g.bLeftTrigger, g.bRightTrigger
        analog = {X.lt: lt, X.rt: rt, X.lt_pos: (lt - 127) * 2 if lt > 127 else 0, X.lt_neg: (127 - lt) * 2 if lt < 128 else 0,
                  X.rt_pos: (rt - 127) * 2 if rt > 127 else 0, X.rt_neg: (127 - rt) * 2 if rt < 128 else 0,
                  X.lsx_neg: neg(g.sThumbLX), X.lsx_pos: pos(g.sThumbLX), X.lsy_neg: neg(g.sThumbLY), X.lsy_pos: pos(g.sThumbLY),
                  X.rsx_neg: neg(g.sThumbRX), X.rsx_pos: pos(g.sThumbRX), X.rsy_neg: neg(g.sThumbRY), X.rsy_pos: pos(g.sThumbRY)}
        values = []
        for i, key in enumerate(key_table(Handler.xinput).keys):
            native = XInputKey(key.native)
            if i == 0:
                values.append(0)
            elif native in bits:
                values.append(255 if g.wButtons & bits[native] else 0)
            else:
                values.append(analog.get(native, 0))
        return values

    def _joystick_values(self, joystick: int) -> list[int]:
        if not 0 <= joystick < 16 or time.monotonic() < self._joystick_retry[joystick]:
            return []
        caps = JOYCAPSW()
        info = JOYINFOEX(dwSize=ctypes.sizeof(JOYINFOEX), dwFlags=JOY_RETURNALL)
        if (_winmm_call(_winmm.joyGetDevCapsW, joystick, ctypes.byref(caps), ctypes.sizeof(caps)) != JOYERR_NOERROR
                or _winmm_call(_winmm.joyGetPosEx, joystick, ctypes.byref(info)) != JOYERR_NOERROR):
            self._joystick_retry[joystick] = time.monotonic() + 1.0
            return []
        axis_value = (info.dwXpos, info.dwYpos, info.dwZpos, info.dwRpos, info.dwUpos, info.dwVpos)
        axis_min = (caps.wXmin, caps.wYmin, caps.wZmin, caps.wRmin, caps.wUmin, caps.wVmin)
        axis_max = (caps.wXmax, caps.wYmax, caps.wZmax, caps.wRmax, caps.wUmax, caps.wVmax)
        present = (True, True, bool(caps.wCaps & JOYCAPS_HASZ), bool(caps.wCaps & JOYCAPS_HASR), bool(caps.wCaps & JOYCAPS_HASU),
                   bool(caps.wCaps & JOYCAPS_HASV))
        values = []
        for i, key in enumerate(key_table(Handler.mm).keys):
            code, v = key.native, 0
            if i == 0:
                pass
            elif code < MM_AXIS:
                v = 255 if (info.dwButtons >> code) & 1 else 0
            elif code < MM_POV:
                axis, negative = (code - MM_AXIS) // 2, (code - MM_AXIS) % 2 != 0
                if present[axis] and axis_max[axis] > axis_min[axis]:
                    centre = (axis_min[axis] + axis_max[axis]) / 2.0
                    half = (axis_max[axis] - axis_min[axis]) / 2.0
                    n = (axis_value[axis] - centre) / half
                    v = int(min(max((-n if negative else n) * 255.0, 0.0), 255.0))
            elif caps.wCaps & JOYCAPS_HASPOV and info.dwPOV != JOY_POVCENTERED:
                direction = (code - MM_POV) * 9000  # up 0, right 9000, down 18000, left 27000
                difference = abs(info.dwPOV - direction) % 36000
                difference = min(difference, 36000 - difference)
                v = 255 if difference <= 4500 else 0
            values.append(v)
        return values

    @staticmethod
    def _keyboard_values() -> list[int]:
        table = key_table(Handler.keyboard)
        values = [0] * len(table.keys)
        foreground = _user32.GetForegroundWindow()
        pid = wintypes.DWORD(0)
        if not foreground:
            return values
        _user32.GetWindowThreadProcessId(foreground, ctypes.byref(pid))
        if pid.value != os.getpid():
            return values  # the keyboard counts only while this window has the focus
        for i, key in enumerate(table.keys):
            if i and 0 < key.native < KEYBOARD_UNSUPPORTED and _user32.GetAsyncKeyState(key.native) & 0x8000:
                values[i] = 255
        return values
