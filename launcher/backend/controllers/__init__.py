"""Controller settings (RPCS3's Gamepad Settings): the game's input_configs files, edited from the launcher.

A Python port of the game's C++ input library parts the old controller settings window used (src/input: yaml_lite,
pad_config, pad_mapping, pad_editor, ps_pads, hid_win32, pad_manager's device reading). The game still reads the files with
its own C++ code and reloads them when they change, so both sides must agree on the format: tests/test_controllers_*.py
hold the C++ tests' cases (tests/pad_input_tests.cpp). No Qt here.
"""
