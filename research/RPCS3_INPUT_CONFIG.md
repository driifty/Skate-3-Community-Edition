# RPCS3 input (pad) configuration: format and behaviour

Research notes for reimplementing the RPCS3 pad config format. RPCS3 is GPL-2.0, so this file describes formats, key names, defaults and formulas as facts; it contains no code blocks copied from RPCS3.

## 0. Provenance

- Repo: github.com/RPCS3/rpcs3, branch `master`.
- Master head read: commit `47599599a4cea37f350eb0936d7c5e4de6f7bf57`, committer date 2026-11-08T15:14:21Z. Latest release tag at that time: v0.0.43 (2026-09-30).
- The pad config is recent-ish: the `Saved Configurations` node (PR #19289, 2026-03-18 merge) and `&` button combos (Dec 2025 to Mar 2026) are newer than most RPCS3 builds. Older files will not contain them.
- Files read (all `https://raw.githubusercontent.com/RPCS3/rpcs3/master/` + path):
  - `rpcs3/Emu/Io/pad_config.h`, `rpcs3/Emu/Io/pad_config.cpp`
  - `rpcs3/Emu/Io/pad_config_types.h`, `rpcs3/Emu/Io/pad_config_types.cpp`
  - `rpcs3/Emu/Io/pad_types.h`
  - `rpcs3/Emu/Io/PadHandler.h`, `rpcs3/Emu/Io/PadHandler.cpp`
  - `rpcs3/Emu/Io/Null/NullPadHandler.h`
  - `rpcs3/Emu/system_utils.cpp`, `rpcs3/Emu/system_utils.hpp`
  - `rpcs3/Input/pad_thread.cpp`
  - `rpcs3/Input/hid_pad_handler.cpp`
  - `rpcs3/Input/ds3_pad_handler.cpp`, `ds4_pad_handler.cpp`, `dualsense_pad_handler.cpp`, `skateboard_pad_handler.cpp`, `ps_move_handler.cpp` (all under `rpcs3/Input/`)
  - `rpcs3/Input/xinput_pad_handler.cpp`, `mm_joystick_handler.cpp`, `sdl_pad_handler.cpp`, `evdev_joystick_handler.cpp`, `keyboard_pad_handler.cpp`, `keyboard_pad_handler.h`
  - `rpcs3/Input/product_info.h`, `product_info.cpp`
  - `rpcs3/rpcs3qt/pad_settings_dialog.cpp`, `rpcs3/rpcs3qt/pad_settings_dialog.ui`, `rpcs3/rpcs3qt/game_list_actions.cpp`
  - `rpcs3/rpcs3.cpp` (command line), `Utilities/Config.cpp`, `Utilities/Config.h`, `Utilities/File.cpp` (config dir)
  - Commit history via the GitHub API for `pad_config.cpp` and `system_utils.cpp`.
- Not read (marked UNVERIFIED where relevant): wiki pages, `pad_led_settings_dialog`, `pad_motion_settings_dialog`, `pad_skateboard_settings_dialog` internals, `Pad` class (`pad_types.cpp`), hid device code, evdev button/axis name tables, `Utilities/Config.h` scalar from_string details.

## 1. File locations

### 1.1 Roots

- "Config dir" `fs::get_config_dir(true)`:
  - Windows: `<dir of rpcs3.exe>/config/`. If an `<exe dir>/portable/` folder exists, that folder is used instead. Env var `RPCS3_CONFIG_DIR` can replace the exe dir (the `config/` subfolder is still appended). Windows portable case: whether `config/` is appended on top of `portable/` was not traced (UNVERIFIED); code returns `portable/` + `config/` since subdir is appended to the same base.
  - Linux: `$XDG_CONFIG_HOME/rpcs3/` else `~/.config/rpcs3/`. macOS: `~/Library/Application Support/rpcs3/`. No extra `config/` subfolder on those.
- Input config root `get_input_config_root()` = `<config dir>/input_configs/`
- Active-profile file: `<config dir>/input_configs/active_input_configurations.yml` (the code appends `/active_input_configurations.yml` to the root, so a doubled slash can appear internally; harmless).
- Profile directory `get_input_config_dir(title_id)`:
  - `title_id` empty: `<config dir>/input_configs/global/`
  - else: `<config dir>/input_configs/<title_id>/` (title id passes through a path-component escaper; `.` and `..` get replaced by fullwidth dots; normal serials such as `BLES01234` are unchanged)
- Global profile file: `<config dir>/input_configs/global/<profile>.yml` (profile name = file stem; default profile name is `Default`, so `global/Default.yml`).
- Per-game ("custom") config: `<config dir>/input_configs/<title_id>/Default.yml` (constant name `Default` regardless of anything else).

### 1.2 Active-profile file (`active_input_configurations.yml`)

Top-level key `Active Configurations` is a string-to-string map. Key `global` gives the global profile stem; other keys are title ids. Example layout:

```
Active Configurations:
  global: Default
  BLES01234: BLES01234
```

(In the dialog, for a per-game config the "profile name" used when saving is the title id string itself, so a game entry's value equals its title id. The loader does not use that value for per-game files; it only checks the custom file exists. See 1.3.)

The map is a dynamic `map_entry` (arbitrary keys). If the file is missing, defaults apply (`from_default()`, empty map).

### 1.3 Which file is loaded (runtime, `pad_thread::Init`)

1. Load `active_input_configurations.yml`. `active_config = Active Configurations[<running title id>]`; if empty then `Active Configurations[global]`.
2. `cfg_input::load(title_id, active_config, strict=false)` picks the first existing file in this order:
   1. command line override: `<global dir>/<override>.yml` (CLI option `--input-config <name>`, "only useful with no-gui"), only when not strict and override non-empty;
   2. if `title_id` non-empty and file not yet chosen: the custom file `input_configs/<title_id>/Default.yml`;
   3. else the active global: `input_configs/global/<active_config>.yml` (used when `title_id` empty or not strict);
   4. (non-strict) fallback `input_configs/global/Default.yml`.
3. All cfg values are reset to defaults first (`from_default()`), then the YAML overlays them. Keys absent from the file keep their default. The defaults are per-handler: the runtime first loads once to learn each player's `Handler`, calls the handler's `init_config` to rewrite the per-handler defaults, then loads the file again. So omitted keys mean "the handler's default", not the generic default.
4. If the chosen file is missing or empty: player 1 becomes `Handler: Keyboard`, `Device: Keyboard`, `Buddy Device: ""`; others stay `Null`.

Dialog (strict) mode: global config uses `load(title_id="", profile, strict=true)` -> exactly `global/<profile>.yml`. Per-game dialog uses the custom file only.

Removing a per-game config (game list action) deletes the `input_configs/<serial>/` dir and erases `Active Configurations[serial]`.

### 1.4 Saving

- No title id: write `input_configs/global/<profile>.yml`. With title id: `input_configs/<title_id>/Default.yml`. Parent dirs are created.
- Then (dialog Save) `Active Configurations[global or title_id] = <profile>` is written to the active file.
- Whole tree is written (every key of every player, including defaults), emitted by yaml-cpp in block style.

### 1.5 Legacy layouts and migration

- No pad-config migration code was found in the files read. Commit history (system_utils.cpp): "input: redesign pad profiles" (2021-08-10 to 08-15) introduced the `input_configs` + active-profile design; "Qt: rename pad profiles to config files" (2023-06-12 to 06-15) renamed UI wording "profile" to "config file"; "System: remove deprecated custom config location" removed an older per-game location (date and old path not traced, UNVERIFIED). The old location was probably under `custom_configs/` (UNVERIFIED); current code reads only `input_configs/<id>/Default.yml`.
- The only migration seen in these sources is `config.yml` (emulator settings, not pads) moved from the exe dir to `config/` on Windows.
- The `global/` subfolder is the current layout; very old files (`config/input_configs/Default.yml` without `global/`) are not read by this code (UNVERIFIED that they were ever migrated).

## 2. Top-level file structure

Order of top-level keys: `Player 1 Input` ... `Player 7 Input` (seven players; PS3 has max 7 ports). Each player node has, in this order:

| Key | Type | Default |
|---|---|---|
| `Handler` | enum string (section 4) | `Null` |
| `Device` | string | default = the Handler's name string at construction time (`Null`) |
| `Config` | node (section 3) | defaults of the handler |
| `Buddy Device` | string | `Null` at construction (the dialog normally writes `""` when unused) |
| `Saved Configurations` | node, optional | absent |

`Saved Configurations` (PR #19289): a map whose keys are Handler names (never `Null`), each value having `Device`, `Buddy Device`, `Config` (full cfg_pad). Holds the settings of handlers the player is not currently using, so switching handler in the dialog does not lose them. Only written if that handler's config differs from defaults (ignoring `Vendor ID`/`Product ID`) or has a non-default device/buddy. Parsers should accept it and ignore it, unless emulating the swap behaviour.

Unknown keys: ignored in normal loading (an error only in strict mode). Unknown handler names in `Saved Configurations` are dropped.

### 2.1 Example: DualShock 4, player 1 (all keys, serialization order, DS4 defaults)

```
Player 1 Input:
  Handler: DualShock 4
  Device: DS4 Pad #1
  Config:
    Left Stick Left: LS X-
    Left Stick Down: LS Y-
    Left Stick Right: LS X+
    Left Stick Up: LS Y+
    Right Stick Left: RS X-
    Right Stick Down: RS Y-
    Right Stick Right: RS X+
    Right Stick Up: RS Y+
    Start: Options
    Select: Share
    PS Button: Options&Share,PS Button
    Square: Square
    Cross: Cross
    Circle: Circle
    Triangle: Triangle
    Left: Left
    Down: Down
    Right: Right
    Up: Up
    R1: R1
    R2: R2
    R3: R3
    L1: L1
    L2: L2
    L3: L3
    IR Nose: ""
    IR Tail: ""
    IR Left: ""
    IR Right: ""
    Tilt Left: ""
    Tilt Right: ""
    Motion Sensor X:
      Axis: ""
      Mirrored: false
      Shift: 0
    Motion Sensor Y:
      Axis: ""
      Mirrored: false
      Shift: 0
    Motion Sensor Z:
      Axis: ""
      Mirrored: false
      Shift: 0
    Motion Sensor G:
      Axis: ""
      Mirrored: false
      Shift: 0
    Orientation Reset Button: ""
    Orientation Enabled: false
    Pressure Intensity Button: ""
    Pressure Intensity Percent: 50
    Pressure Intensity Toggle Mode: false
    Pressure Intensity Deadzone: 0
    Analog Limiter Button: ""
    Analog Limiter Toggle Mode: false
    Left Stick Multiplier: 100
    Right Stick Multiplier: 100
    Left Stick Deadzone: 40
    Right Stick Deadzone: 40
    Left Stick Anti-Deadzone: 33
    Right Stick Anti-Deadzone: 33
    Left Trigger Threshold: 0
    Right Trigger Threshold: 0
    Left Pad Squircling Factor: 4000
    Right Pad Squircling Factor: 4000
    Color Value R: 0
    Color Value G: 0
    Color Value B: 20
    Blink LED when battery is below 20%: true
    Use LED as a battery indicator: false
    LED battery indicator brightness: 10
    Player LED enabled: true
    Large Vibration Motor Multiplier: 100
    Small Vibration Motor Multiplier: 100
    Switch Vibration Motors: false
    Vibration Threshold: 63
    Mouse Movement Mode: Relative
    Mouse Deadzone X Axis: 60
    Mouse Deadzone Y Axis: 60
    Mouse Acceleration X Axis: 200
    Mouse Acceleration Y Axis: 250
    Left Stick Lerp Factor: 100
    Right Stick Lerp Factor: 100
    Analog Button Lerp Factor: 100
    Trigger Lerp Factor: 100
    Device Class Type: 0
    Vendor ID: 1356
    Product ID: 616
  Buddy Device: ""
```

Notes on the example:
- Empty strings are emitted as `""`. Real files may quote some other strings; any valid YAML scalar is accepted on read.
- Anti-deadzone 33 = `(u32)(0.13 * 255)`.
- `Vendor ID`/`Product ID`: the schema default is 0. The pad dialog on save writes the ids of the product chosen in its "Device Class" box (Standard class default product "PS3 Controller" = Sony 0x054C / 0x0268 = 1356 / 616). A file made by hand or by an older build may have 0/0.
- The `PS Button` default is a two-combo string, see 3.1.
- Key order above equals the order of the `cfg_pad` members, the order yaml-cpp emits.

### 2.2 Unused player (`Null` handler)

```
Player 2 Input:
  Handler: Null
  Device: Null
  Config:
    Left Stick Left: ""
    ... every button key "" ...
    (numeric keys at generic defaults: multipliers 100, deadzones 0, anti-deadzones 0, thresholds 0, squircling 4000, colour 0/0/0, "Blink LED..." true, brightness 50, Player LED true, vibration 100/100, threshold 63, lerp 100, class 0, ids 0)
  Buddy Device: Null
```

`NullPadHandler::init_config` sets every mapping default to `""` and leaves the numeric values at the generic defaults of section 3. (Its tail was not displayed; the first 38 lines resetting mappings were seen. UNVERIFIED for any numeric overrides.) Files written by the dialog may show `Buddy Device: ""`.

## 3. The `Config` node (`cfg_pad`)

Order and strings verbatim from `pad_config.h`. "Def" = generic default; per-handler overrides in section 4. Ranges are inclusive. Integers are written as decimal. Bools as `true`/`false`. A value outside range or unparsable is rejected by from_string and the default stays (UNVERIFIED: exact reject semantics).

### 3.1 Button strings

All mapping keys are strings holding a list of "combos":
- Combos are separated by `,` (comma). Any one pressed combo presses the button.
- Inside a combo, buttons are joined by `&`; all of them must be pressed together.
- Each button name is the handler's own name (e.g. `Cross`, `LS X-`, `Mouse Left`, keyboard key names).
- Whitespace is not trimmed. The parser treats the separator literally; a separator char at the start of a name or doubled is treated as part of a name (special case so `,` can be a keyboard key). Buttons inside a combo and combos in the list are stored in `std::set` (sorted, de-duplicated): when RPCS3 writes a string it sorts the buttons in each combo by byte order, sorts the combos (set comparison, lexicographic over the sorted names) and removes duplicates. A reader should accept any order.
- Empty/unbound: the empty string `""`.
- Defaults involving a combo: PS Button defaults for DS3/DS4/DualSense/XInput/SDL/Skateboard/Move/Evdev are `<PS/Guide button> and <Start & Select equivalents>`. Sorted result: DS4 `Options&Share,PS Button`; DualSense same; DS3 `PS Button,Select&Start` ("PS Button" < "Select" in byte order, but sorting compares the first elements of the sets: `PS Button` < `Select`, so DS3 is `PS Button,Select&Start`); XInput `Back&Start,Guide`; SDL `Back&Start,Guide`; Skateboard `PS,Select&Start`; Move `PS,Select&Start`.
  - Exact-order caveat: the order was derived from the sort rule, not from a real file (UNVERIFIED); a reader should not depend on it.
- Multiple key codes for one button (comma list) were introduced by the commit "input: allow multiple key codes per button" (2023-06-06). `&` combos are from Dec 2025 / Mar 2026.

### 3.2 Table

| YAML key | Type | Def | Range / values | Meaning |
|---|---|---|---|---|
| `Left Stick Left` | string | "" | button list | Left stick, negative X |
| `Left Stick Down` | string | "" | " | Left stick, negative Y (stick toward user) |
| `Left Stick Right` | string | "" | " | Left stick, positive X |
| `Left Stick Up` | string | "" | " | Left stick, positive Y |
| `Right Stick Left` / `Down` / `Right` / `Up` | string | "" | " | Same for right stick (4 keys, names `Right Stick Left`, `Right Stick Down`, `Right Stick Right`, `Right Stick Up`) |
| `Start` | string | "" | | PS3 Start |
| `Select` | string | "" | | PS3 Select |
| `PS Button` | string | "" | | PS button (opens in-game home menu) |
| `Square`, `Cross`, `Circle`, `Triangle` | string | "" | | Face buttons |
| `Left`, `Down`, `Right`, `Up` | string | "" | | D-pad |
| `R1`, `R2`, `R3`, `L1`, `L2`, `L3` | string | "" | | Shoulders, triggers (R2/L2 analog), stick clicks |
| `IR Nose`, `IR Tail`, `IR Left`, `IR Right` | string | "" | | RIDE skateboard infrared sensors (used only when Device Class Type = 0x8001). Map to cellPad piggyback pressure of Triangle, Circle, Cross, Square respectively |
| `Tilt Left`, `Tilt Right` | string | "" | | Skateboard tilt; map to piggyback pressure of L1, R1 |
| `Motion Sensor X` / `Y` / `Z` / `G` | node | | | Each has `Axis` (string, ""), `Mirrored` (bool, false), `Shift` (int -1023..1023, 0). Used by the evdev handler / motion dialog to pick source axes; other handlers ignore them |
| `Orientation Reset Button` | string | "" | | Button to reset gyro orientation (handlers with orientation) |
| `Orientation Enabled` | bool | false | | Enable orientation (quaternion) tracking; Move defaults true |
| `Pressure Intensity Button` | string | "" | | While held (or toggled) all pressed buttons report the fixed pressure below |
| `Pressure Intensity Percent` | uint | 50 | 0..100 | The fixed pressure for the mode above |
| `Pressure Intensity Toggle Mode` | bool | false | | Button toggles instead of hold |
| `Pressure Intensity Deadzone` | uint | 0 | 0..255 | Digital/analog button values at or below this read 0, rest rescaled (not applied to triggers) |
| `Analog Limiter Button` | string | "" | | While active, stick multipliers apply |
| `Analog Limiter Toggle Mode` | bool | false | | Toggle instead of hold |
| `Left Stick Multiplier` | uint | 100 | 0..200 | Percent. Applied only while the analog limiter is active |
| `Right Stick Multiplier` | uint | 100 | 0..200 | Same |
| `Left Stick Deadzone` | uint | 0 | 0..1000000 | In the handler's stick units (0..thumb_max); default per handler |
| `Right Stick Deadzone` | uint | 0 | 0..1000000 | |
| `Left Stick Anti-Deadzone` | uint | 0 | 0..1000000 | Same units; per-handler default `13% of thumb_max` for most |
| `Right Stick Anti-Deadzone` | uint | 0 | 0..1000000 | |
| `Left Trigger Threshold` | uint | 0 | 0..1000000 | In trigger units (0..trigger_max) |
| `Right Trigger Threshold` | uint | 0 | 0..1000000 | |
| `Left Pad Squircling Factor` | uint | 4000 | 0..1000000 | 0 disables. Divided by 1000 in the formula |
| `Right Pad Squircling Factor` | uint | 4000 | 0..1000000 | |
| `Color Value R` / `G` / `B` | uint | 0 | 0..255 | LED colour (DS4, DualSense, SDL, Move); DS4/DualSense/SDL default 0,0,20 |
| `Blink LED when battery is below 20%` | bool | true | | |
| `Use LED as a battery indicator` | bool | false | | |
| `LED battery indicator brightness` | uint | 50 | 0..100 | DS4/DualSense/SDL default 10 |
| `Player LED enabled` | bool | true | | Player-number LEDs (DS3, DualSense, SDL) |
| `Large Vibration Motor Multiplier` | uint | 100 | 0..200 | Percent |
| `Small Vibration Motor Multiplier` | uint | 100 | 0..200 | Percent |
| `Switch Vibration Motors` | bool | false | | Swap which game motor drives which physical motor |
| `Vibration Threshold` | uint | 63 (`MOTOR_THRESHOLD`) | 0..255 | Motor values at or below are ignored; DS3 default 0 |
| `Mouse Movement Mode` | enum | `Relative` | `Relative`, `Absolute` | Keyboard handler only |
| `Mouse Deadzone X Axis` | uint | 60 | 0..255 | Keyboard handler mouse-as-stick |
| `Mouse Deadzone Y Axis` | uint | 60 | 0..255 | |
| `Mouse Acceleration X Axis` | uint | 200 | 0..999999 | Percent (200 = 2.00 in dialog) |
| `Mouse Acceleration Y Axis` | uint | 250 | 0..999999 | |
| `Left Stick Lerp Factor` | uint | 100 | 0..100 | Keyboard handler only. 100 = no smoothing |
| `Right Stick Lerp Factor` | uint | 100 | 0..100 | |
| `Analog Button Lerp Factor` | uint | 100 | 0..100 | Keyboard only, no GUI control |
| `Trigger Lerp Factor` | uint | 100 | 0..100 | Keyboard only, no GUI control |
| `Device Class Type` | uint | 0 | 0 .. `CELL_PAD_PCLASS_TYPE_MAX` | cellPad device class: 0 Standard, 1 Guitar, 2 Drum, 3 DJ, 4 Dance mat, 5 PS Move Navigation, 0x8001 (32769) Skateboard, 0xA000 GunCon3, 0xA001 Top Shot Elite, 0xA002 Top Shot Fearmaster, 0xA003 uDraw GameTablet, 0xA004..0xA00A copilot for player 1..7. Upper bound is the enum item after the fake types (about 0xA00C). |
| `Vendor ID` | uint | 0 | 0..65535 | USB VID reported to the game |
| `Product ID` | uint | 0 | 0..65535 | USB PID reported to the game |

Skateboard (RIDE) product entry: class 0x8001, vendor 0x12BA (Sony CEA, 4794), product 0x0400 (1024). Standard PS3 pad: 0x054C / 0x0268. The runtime looks up (class, vid, pid) in the product table to set the reported profile and capability flags; if no match, capabilities default to PS3-conformity | press-mode | HP-analog | actuator | sensor-mode and profile 0.

## 4. Handlers

`Handler` values (string form from `fmt_class_string<pad_handler>`):

| Enum | String | Built when |
|---|---|---|
| null | `Null` | always |
| keyboard | `Keyboard` | always |
| ds3 | `DualShock 3` | always |
| ds4 | `DualShock 4` | always |
| dualsense | `DualSense` | always |
| skateboard | `Skateboard` | always |
| move | `PS Move` | always |
| xinput | `XInput` | Windows |
| mm | `MMJoystick` | Windows |
| sdl | `SDL` | built with SDL3 |
| evdev | `Evdev` | Linux with libevdev |

### 4.1 Device strings

- Keyboard: `Keyboard`.
- HID handlers (DS3, DS4, DualSense, Skateboard, Move): name prefix plus slot number 1..N: `DS3 Pad #1`, `DS4 Pad #1`, `DualSense Pad #1`, `Skateboard #1`, `PS Move #1`. Slots 1..7 (Move: 1..4). The slot is not the physical pad; devices are assigned to free slots in discovery order.
- XInput: `XInput Pad #1`..`#4`. MMJoystick: `Joystick #1`.. (index+1).
- SDL: `<SDL device name> <n>` where n is a device counter (e.g. `Xbox Wireless Controller 1`).
- Evdev: the device name from the kernel; duplicates become `2. <name>`, `3. <name>`.
- `Buddy Device`: an extra device (used for motion data with evdev; the dialog's Motion Controls "Configure" button picks it). Empty when unused.

### 4.2 Default mappings (button names are exactly the handler's names)

Common blocks:
- DS3: names `Triangle Circle Cross Square Left Right Up Down R1 R2 R3 Start Select PS Button L1 L2 L3` + sticks `LS X-`, `LS X+`, `LS Y+`, `LS Y-`, `RS X-`, `RS X+`, `RS Y+`, `RS Y-`; "none" is `""`. Default: all 1:1 (Start=Start, Select=Select, PS Button as in 3.1).
- DS4: DS3 names but Options/Share instead of Start/Select (`Options`, `Share`), plus `Touch Pad`, `Touch Left`, `Touch Right`, `Touch Up`, `Touch Down`. Defaults: Start=Options, Select=Share, PS Button = `Options&Share,PS Button`, face/dpad/shoulders 1:1, sticks 1:1 (`Left Stick Left`=`LS X-`, `Left Stick Down`=`LS Y-`, `Left Stick Right`=`LS X+`, `Left Stick Up`=`LS Y+`; same RS).
- DualSense: as DS4 plus `Mic`, touch names, `FN L`, `FN R`, `LB`, `RB` (Edge buttons). Defaults as DS4.
- XInput: names `A B X Y Left Right Up Down LB RB Back Start LS RS Guide LT RT LT+ LT- RT+ RT-` and sticks `LS X-` etc. Defaults: Square=`X`, Cross=`A`, Circle=`B`, Triangle=`Y`, L1=`LB`, R1=`RB`, L2=`LT`, R2=`RT`, L3=`LS`, R3=`RS`, Start=`Start`, Select=`Back`, PS Button = `Back&Start,Guide`, dpad=`Left/Down/Right/Up`, sticks `LS X-`, `LS Y-`, `LS X+`, `LS Y+`, `RS ...`.
- SDL: names `South East West North Left Right Up Down LB RB Back Start LS RS Guide Misc 1..6 R Paddle 1 L Paddle 1 R Paddle 2 L Paddle 2 Touchpad Touch Left/Right/Up/Down LT RT` + `LS X-`... Defaults: Square=`West`, Cross=`South`, Circle=`East`, Triangle=`North`, L1=`LB`, R1=`RB`, L2=`LT`, R2=`RT`, L3=`LS`, R3=`RS`, Start=`Start`, Select=`Back`, PS Button=`Back&Start,Guide`.
- MMJoystick: names `Button 1`..`Button 32`, `X+ X- Y+ Y- Z+ Z- R+ R- U+ U- V+ V-`, `POV Up/Right/Down/Left`. Defaults: Left stick `X-`,`Y-`,`X+`,`Y+`; right stick `Z-`,`R-`,`Z+`,`R+`; Start=`Button 9`, Select=`Button 10`, PS=`Button 17` (single, no combo), Square=`Button 4`, Cross=`Button 3`, Circle=`Button 2`, Triangle=`Button 1`, dpad `POV Left/Down/Right/Up`, R1=`Button 8`, R2=`Button 6`, R3=`Button 12`, L1=`Button 7`, L2=`Button 5`, L3=`Button 11`. (Left stick Down is `Y-`, Up is `Y+`.)
- Skateboard: names `Left Right Up Down Cross Square Circle Triangle Start Select PS IR Left IR Right IR Nose IR Tail Tilt Left Tilt Right`. Defaults: face/dpad/Start/Select 1:1, PS Button=`PS,Select&Start`, sticks/L1/L2/L3/R1/R2/R3 = `""`, `IR Nose`=`IR Nose`, `IR Tail`=`IR Tail`, `IR Left`=`IR Left`, `IR Right`=`IR Right`, `Tilt Left`=`Tilt Left`, `Tilt Right`=`Tilt Right`. Hardware read: D-pad and buttons are 0 or 255; the six IR/tilt "buttons" carry the raw 8-bit pressure bytes of the report (Triangle, Circle, Cross, Square, L1, R1 pressure fields); the four 10-bit "large axes" feed the 4 motion sensor values (X, Y, Z, G).
- PS Move: names `Cross Square Circle Triangle Start Select PS Move T Firing Mode 1/2/3 Reload D-Pad Up/Down/Left/Right L1 R1 L2 R2 Throttle Paddle Left Paddle Right`. Defaults: Start/Select/PS(`PS,Select&Start`)/face 1:1, R1=`Move`, R2=`T`, rest `""`; `Orientation Enabled` true.
- Keyboard: names are Qt key text (NativeText) e.g. `A`, `Return`, `Space`, `Backspace`, `Left`, `PgDown`, `Home`, `End`, `Delete`; modifiers `Shift`, `Ctrl`, `Alt`, `AltGr`, `Meta`, side-specific `Shift Left`, `Shift Right`, `Ctrl Left`... and Windows numpad names `Num+0`..; mouse names `Mouse Left`, `Mouse Right`, `Mouse Middle`, `Mouse Back`, `Mouse Fwd`, `Mouse Task`, `Mouse 4`..`Mouse 24`, `Mouse MLeft/MRight/MUp/MDown` (mouse motion), `Wheel Up/Down/Left/Right`. Defaults: LS = A (left), S (down), D (right), W (up); RS = Delete (left), End (down), PageDown (right), Home (up) (written as `Delete`, `End`, `PgDown`, `Home` on Qt Windows; exact Qt text UNVERIFIED); Start=Return, Select=Space, PS=Backspace, Square=Z, Cross=X, Circle=C, Triangle=V, dpad = arrow keys, R1=E, R2=T, R3=G, L1=Q, L2=R, L3=F. Pressure/analog limiter button `""`. Deadzones/thresholds 0. Keyboard PS default is a single key (no combo).
- Evdev (Linux): mapping uses kernel names (UNVERIFIED names); axes defaults `ABS_X/Y/RX/RY`, buttons `BTN_START`, `BTN_SELECT`, `BTN_X/A/B/Y`, `BTN_TR/TL/THUMBR/THUMBL`, triggers `ABS_Z/RZ`, dpad `ABS_HAT0X/Y`, PS = `BTN_MODE` or `BTN_START&BTN_SELECT`; motion axes defaults `ABS_X`, `ABS_Y`, `ABS_Z`, `ABS_RY`.

### 4.3 Per-handler numeric defaults and units

`thumb_max` / `trigger_max` set the unit of stick deadzones and trigger thresholds.

| Handler | thumb_max | trigger_max | Stick deadzone (L, R) | Anti-deadzone | Trigger threshold | Squircling | Other |
|---|---|---|---|---|---|---|---|
| Keyboard | 255 | 255 | 0 | 0 | 0 | 4000 (generic) | generic everything |
| DualShock 3 | 255 | 255 | 40 | 0 | 0 | 0 | Vibration Threshold 0; Blink low battery true; LED indicator false |
| DualShock 4 | 255 | 255 | 40 | 33 (13%) | 0 | 4000 | colour 0,0,20; battery indicator brightness 10 |
| DualSense | 255 | 255 | 40 | 33 | 0 | 4000 | colour 0,0,20; brightness 10 |
| XInput | 32767 | 255 | 7849 (left) / 8689 (right) (Windows SDK constants) | 4259 (13%) | 30 (SDK constant) | 4000 | |
| MMJoystick | 255 | 255 | 0 | 33 | 0 | 4000 | |
| SDL | 32767 | 32767 | 8000 | 4259 | 0 | 4000 | colour 0,0,20; brightness 10 |
| Skateboard | 255 | 255 | 40 | 0 | 0 | 4000 | no rumble/deadzone UI; class selected via dialog |
| PS Move | 255 | 255 | 40 | 0 | 0 | 4000 | Orientation Enabled true |
| Evdev | (default 255) | (default 255) | 30 | 33 | 0 | 4000 | |

XInput numeric constants (7849, 8689, 30) are standard XInput.h values; the source uses the macro names `XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE`, `..._RIGHT_...`, `XINPUT_GAMEPAD_TRIGGER_THRESHOLD`, so the numbers themselves are UNVERIFIED in-repo. DS3/DS4/DualSense thumb_max: DS4 and DualSense set 255 explicitly; DS3 and others use the base default 255.

Evdev thumb_max (base default 255) UNVERIFIED if the handler sets another value.

Other per-handler flags that gate the dialog: `has_rumble`, `has_deadzones`, `has_led`, `has_rgb`, `has_player_led`, `has_battery(_led)`, `has_motion`, `has_orientation`, `has_pressure_intensity_button` (false for DS3 and Skateboard and Move), `has_analog_limiter_button`.

## 5. Input processing math

Quantities: button "values" are 0..255 for buttons and 0..255 (or thumb_max/trigger_max) for axes as supplied by the handler's `get_button_values`. Output to the game is 0..255.

### 5.1 Per-source translation (`TranslateButtonPress`)

For every key code in a combo, depending on what the code is:

- Left/right trigger code (`LT`, `L2` etc., the handler decides):
  - pressed = raw > threshold (`Left/Right Trigger Threshold`); the threshold is forced to 0 only where the caller asks.
  - value = 0 if raw <= threshold or threshold >= trigger_max; else 255 * (raw - threshold) / (trigger_max - trigger_min), taking trigger_min as the threshold when threshold > trigger_min. In plain terms: rescale [threshold, trigger_max] to [0, 255].
- Left/right stick axis code (`LS X-`, etc.) used as a plain button (D-pad/face/shoulder bound to a stick direction):
  - pressed = raw > stick deadzone (units of thumb_max)
  - value = 255 * clamp(multiplied, deadzone, thumb_max) mapped as (x - deadzone) / (thumb_max - deadzone), where multiplied = raw * multiplier / 100 using integer division, and multiplier = `Left/Right Stick Multiplier` only while the analog limiter is active, else 100.
- Any other code (digital button, hat, mouse): pressed = raw > 0, value = raw.

### 5.2 Buttons

For each PS3 button the config's combo list is evaluated:
1. For each combo, every member must be pressed; the combo value is the minimum of its members' values (member values are first modified by 5.3).
2. The button value is the maximum of the pressed combos' values; pressed if that is > 0.

### 5.3 Pressure modifiers

- If "pressure intensity" mode is active (button held, or toggled when `Pressure Intensity Toggle Mode`): every pressed member's value is replaced by the stored pressure (`Pressure Intensity Percent`, converted to 0..255 by the Pad class; conversion UNVERIFIED but expected to be percent * 255 / 100).
- Otherwise, if `Pressure Intensity Deadzone` d > 0, and the member is not a trigger: value = 0 if value <= d, else 255 * (value - d) / (255 - d); d >= 255 gives 0.

### 5.4 Sticks (shared for all non-keyboard handlers)

Each of the four axes (LX, LY, RX, RY) has a "min" side (Left or Down) and a "max" side (Right or Up).
1. Each side's value = same combo logic as buttons but with the stick deadzone not applied during translation (axes are translated with deadzone ignored): axis codes become 255 * clamp(raw * mult/100, 0, thumb_max) / thumb_max (the multiplier only when analog limiter active). Digital codes keep their 0..255 value.
2. Axis signed value s = max_side - min_side (range -255..255), so two opposing mappings combine by subtraction (`Left Stick Left` and `Left Stick Right` together form one axis).
3. Deadzone / anti-deadzone, done on the pair (sX, sY), in normalized units:
   - X = sX / 255, Y = sY / 255, m = min(sqrt(X^2 + Y^2), 1).
   - dz = Deadzone / thumb_max, adz = Anti-Deadzone / thumb_max.
   - If m == 0 nothing changes. Otherwise pos = adz + (1 - adz) * (m - dz) / (1 - dz) when dz <= 0 or m > dz; else pos = adz * m / dz. Scale X and Y by pos / m. (So inside the deadzone the stick output magnitude ramps from 0 up to adz, i.e. the deadzone is a soft zone that maps to the anti-deadzone floor; the DS3 hardware has about 13%.)
   - Axis output byte = trunc((v + 1) * 127.5), centre 127/128.
4. Squircling (if factor f != 0), in 0..255 coordinates with centre 127.5: x = (X8 - 127.5)/127.5, y likewise; angle = atan2(y, x); d = min(1, hypot(x, y)); new length = (1 + sin(2*angle)^2 / (f/1000)) * d; X8 = clamp(round((newlen*cos(angle) + 1) * 127.5), 0, 255), same for Y with sin. f = 4000 means the diagonal can reach 1.25 of the unit circle before clamping. The angle and d are also kept for the "angle" byte: if d < 0.5 then 0 else round((-angle mod 2pi) / (2pi) * 256) (as u8).
5. Final values: LX = X8; LY = 255 - Y8 (game Y axis points down). Same for the right stick.
   - DS4 only: the final value of each axis is averaged with the previous output ((new + previous) / 2, integer) to hide flicker.

### 5.5 Keyboard handler

The keyboard handler has its own path: a key press drives a stick toward 128 + 127 (255) or 0, scaled by value of the pressed combo, and the mouse can drive sticks (`Mouse Movement Mode`, deadzone, acceleration/100 as multiplier). Stick lerp: each ~update, stick = ceil-or-floor(lerp(current, target, factor/100)) with rounding in the direction of the target (ceil when rising, floor when falling) so small factors never stall; factor >= 100 (1.0) writes the target immediately. Analog buttons and triggers have the same lerp with `Analog Button Lerp Factor` and `Trigger Lerp Factor`. The lerp factors do nothing for other handlers. Full keyboard details otherwise UNVERIFIED.

### 5.6 Vibration

The game sets a large and a small motor value (0..255). For the small motor the value is first made binary (any nonzero becomes 255); the large keeps its value.
1. Rescale [Vibration Threshold t, 255] to [0, 255]: adjusted = 0 if v <= t else 255 * (v - t) / (255 - t).
2. Multiply by the motor's multiplier / 100 (`Large Vibration Motor Multiplier` or `Small ...`) and clamp to 0..255, truncate to u8.
3. `Switch Vibration Motors` false: large game motor feeds the large multiplier output, small feeds the small. True: the roles of the two game motor values are swapped (physical "large" gets the small motor value and vice versa), each still scaled by the multiplier of the physical slot it names.
4. Motor values are cleared if no rumble command arrives for 3 seconds.

### 5.7 Special buttons

- Analog limiter: while active (held, or toggled), stick multipliers (5.1) apply; otherwise 100%.
- Orientation reset: resets the gyro AHRS (only handlers with orientation).

## 6. Pad Settings dialog (Qt, `pad_settings_dialog`)

Window title `Gamepad Settings` (per-game: `Gamepad Settings: [<serial>] <game name>`). One `QTabWidget` with seven tabs `Player 1` .. `Player 7` (a single layout is moved to the current tab). Bottom `QDialogButtonBox`: `Save`, `Cancel`, `Filter Noise` (the Reset button; scans for noisy inputs and blacklists them), `Restore Defaults` (reset parameters). Controls (group box title, widget) and the key they edit:

- **Handlers** (`gb_handlers`): combo `chooseHandler` -> `Handler`; button `Refresh` (`b_refresh`) rescans devices/handlers. Changing handler saves the old handler's settings into `Saved Configurations`, applies the new handler's defaults, and restores a saved config for it if any.
- **Devices** (`gb_devices`): combo `chooseDevice` -> `Device`. Device list refreshed every 1000 ms. HID handlers always list their fixed slots.
- **Motion Controls** (`gb_motion_controls`): `Configure` -> motion dialog (edits `Motion Sensor X/Y/Z/G` and `Buddy Device`).
- **Configuration Files** (`gb_config_files`): combo `chooseConfig` (profile list = `*.yml` stems in `input_configs/global/`, `Default` first then natural order); `Add New` (name must be non-empty, contain no `.`, not exist; creates an empty `<name>.yml`); `Remove` (not for `Default`; asks to confirm; deletes the file; if it was the active one, switches to the shown one and saves). Disabled in per-game mode; the combo then shows just the serial.
- **D-Pad** `Up/Left/Right/Down` buttons -> `Up`, `Left`, `Right`, `Down`.
- **Left Stick** `Up/Left/Right/Down` -> `Left Stick Up/Left/Right/Down`. **Right Stick** same -> `Right Stick ...`.
- **Face Buttons** `Triangle/Square/Circle/Cross` -> same keys.
- **L1 / L2 / L3 / R1 / R2 / R3 / Select / Start / PS Button** -> `L1 L2 L3 R1 R2 R3 Select Start PS Button`.
- **Orientation Reset** button -> `Orientation Reset Button`; checkbox `Orientation` -> `Orientation Enabled`.
- **Analog Limiter** button -> `Analog Limiter Button`; checkbox `Toggle` -> `Analog Limiter Toggle Mode`.
- **Pressure Sensitivity Mode** button -> `Pressure Intensity Button`; spin `%` -> `Pressure Intensity Percent`; checkbox `Toggle` -> `Pressure Intensity Toggle Mode`.
- **Pressure Sensitivity Deadzone** slider (0..255) -> `Pressure Intensity Deadzone`.
- **Trigger Thresholds** two sliders (0..trigger_max) -> `Left/Right Trigger Threshold`, with live preview bars.
- **Analog Stick Deadzones** sliders (0..thumb_max) -> `Left/Right Stick Deadzone`; **Analog Stick Anti-Deadzones** sliders -> `Left/Right Stick Anti-Deadzone`; **Stick Preview** shows the stick position with the deadzone, anti-deadzone, squircling and multiplier overlay; checkbox `Show Emulated Values`.
- **Stick Multipliers** two double spin boxes (value = key/100, range 0.00..2.00) -> `Left/Right Stick Multiplier`.
- **Squircle Values** two spin boxes -> `Left/Right Pad Squircling Factor`.
- **Enable Vibration** (only handlers with rumble): spin boxes (%) -> `Small/Large Vibration Motor Multiplier`; spin `Threshold` -> `Vibration Threshold`; checkbox `Switch` -> `Switch Vibration Motors`. Changing a spin or the checkbox fires a short test rumble (about 300 ms; the switch checkbox plays a two-step 200 ms test) at forces 0..255.
- **Mouse Acceleration** (keyboard only) x/y double spins (key/100) -> `Mouse Acceleration X/Y Axis`; **Mouse Deadzone** x/y -> `Mouse Deadzone X/Y Axis`; **Mouse Movement Mode** combo -> `Mouse Movement Mode`.
- **Stick Interpolation** (keyboard only) left/right double spins (key/100, 0.00..1.00) -> `Left/Right Stick Lerp Factor`. No GUI for `Analog Button Lerp Factor` / `Trigger Lerp Factor`.
- **Device Class** (`gb_choose_class`): combos `chooseClass` (Standard (Pad), Guitar, Drum, DJ, Dance Mat, PS Move Navigation, Skateboard, GunCon 3, Top Shot Elite, Top Shot Fearmaster, uDraw GameTablet, Copilot for Player 1..7) -> `Device Class Type`; `chooseProduct` (PS3 Controller, Guitar Hero, Rock Band, RIDE Skateboard, etc.) -> `Vendor ID` and `Product ID`.
- **Battery status and LED** (`gb_battery`): progress bar `pb_battery` shows battery level; `LED Settings` -> modal LED dialog editing `Color Value R/G/B`, `Use LED as a battery indicator`, `LED battery indicator brightness`, `Blink LED when battery is below 20%`, `Player LED enabled` (colour picker via the dialog; widgets depend on `has_rgb`, `has_player_led`, `has_battery`, `has_battery_led`). Applies live to the pad while open.
- **Skateboard** (`gb_skateboard`): `Infrared and Tilt Settings` -> sub-dialog editing `IR Nose/Tail/Left/Right`, `Tilt Left/Right`. Shown for the skateboard class.
- **Description** label: tooltip text for the control under the cursor.

Button remapping behaviour: click a mapping button, press an input on the chosen device (countdown `[ Waiting n ]` seconds); right-click clears to `""`; pressing multiple inputs builds an `&` combo; adding more gives `,` alternatives (binding modes single / alternative / combo, exact gestures UNVERIFIED). Display replaces `,` with `, ` and `&` with ` + `. On save, a warning is raised if the same button or combo is assigned twice (ignoring special keys for non-keyboard handlers and skateboard keys unless the skateboard class is selected). `Save` writes the config + active-profile file (1.4); `Cancel` reloads from file.

If a game is running with a custom (LDD) pad, that player's tab shows handler `Reserved`.

## 7. Notes for the native parser

- Treat any missing key as the handler default from section 4.3, not the generic default.
- Handle `Handler` strings only from section 4; unknown handler -> treat as `Null`.
- Parse button strings by splitting on `,` then `&`.
- Ignore `Saved Configurations`.
- For the Skate 3 port the relevant key facts: `Device Class Type` 32769 (0x8001) with `Vendor ID` 4794 / `Product ID` 1024 identifies a RIDE skateboard; `IR *`/`Tilt *` keys feed its six pressure channels; a regular pad profile has class 0.

## 8. Unverified list

- Legacy/removed per-game config location and date; old `input_configs` layouts.
- Windows portable-dir + `config/` composition.
- Real-world quoting of strings in emitted YAML, exact sorted order of default `PS Button` combos.
- Pad class conversion of `Pressure Intensity Percent` to 0..255.
- Keyboard-handler stick generation details, Qt key-name text on non-Windows, evdev name tables, SDL controller naming details, motion/LED/skateboard sub-dialog internals, wiki content (not consulted).
- XInput macro numeric values (standard SDK numbers given).
- Upper bound of `Device Class Type` (enum item after the fake types).
