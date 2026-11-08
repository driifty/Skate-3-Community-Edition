#pragma once
// HOST input (Windows): the game's pads. Replaces the deck viewer's per-slot XInputGetState loop and fills the same four
// slots with the same Xbox 360 pad word, from
//   - automatic mode (no controller config file in input_configs): every XInput pad exactly as before (XInputGetState
//     from Xinput9_1_0, its own slot, empty slots re-polled once a second), and every DualShock 3 / DualShock 4 / DualSense
//     found over HID in the next free slot with RPCS3's default config for its handler;
//   - config mode (an RPCS3 input config, pad_config.hpp resolve_profile): RPCS3 players 1..4 = slots 0..3, each through
//     its handler (DS3 / DS4 / DualSense over HID, XInput, MMJoystick, Keyboard; SDL players through the native handler of
//     the same pad) and RPCS3's mapping (pad_mapping.hpp).
// HID pads are read on a worker thread (like RPCS3's pad thread); poll() only maps the latest reports.
#include "skate3/input/pad_config.hpp"
#include "skate3/input/pad_mapping.hpp"
#include "skate3/input/ps_pads.hpp"

#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

namespace skate3::input::pad {

inline constexpr std::size_t game_slots = 4;

struct SlotState {
    XboxPad pad;
    bool subtype_7 = false; // XInputGetCapabilities SubType == 7 (XInput pads only)
};

struct ManagerOptions {
    std::filesystem::path input_configs; // _internal\input_configs (RPCS3's folder layout)
    std::string profile;                 // config.ini controller_profile: a global profile name (RPCS3's --input-config)
    bool real_devices = true;            // false with --no-controller: no XInput / HID / joystick / keyboard reads
    std::optional<ps::Model> virtual_pad; // --virtual-pad: a scripted pad of this model (hidden tests)
    bool virtual_bluetooth = false;
    bool trace = false;                  // PAD_STATE lines whenever a slot's pad word changes
    std::ostream* log = nullptr;
};

// A device a handler can see right now (the settings page lists these).
struct DeviceListing {
    Handler handler = Handler::null;
    std::string name;      // RPCS3's device name ("DS4 Pad #1")
    std::string detail;    // "USB" / "Bluetooth" / "battery 80%" ...
};

class Manager {
public:
    explicit Manager(ManagerOptions options);
    ~Manager();
    Manager(const Manager&) = delete;
    Manager& operator=(const Manager&) = delete;

    // Once per frame: slots[i] = the pad in game slot i (nullopt = none).
    void poll(std::array<std::optional<SlotState>, game_slots>& slots, double seconds);

    bool automatic() const { return automatic_; }
    const InputConfig& config() const { return config_; }
    const ResolvedProfile& profile() const { return profile_; }
    const std::filesystem::path& input_configs() const { return options_.input_configs; }
    // Replaces the active config (the settings page); `save` writes it to the profile file (creating global\<name>.yml for
    // automatic mode) and makes it the active configuration.
    bool apply(const InputConfig& config, bool save, const std::string& profile_name, std::string* error = nullptr);
    // Back to automatic mode (no file is deleted).
    void use_automatic();
    std::vector<DeviceListing> devices() const;
    // The raw input values of one device in its handler's key table (key_table(handler)): the settings page's "press an input"
    // capture. Empty when the device is not connected.
    std::vector<std::uint16_t> raw_values(Handler handler, const std::string& device);
    // What drives game slot i now ("DualSense Pad #1 (USB)", "XInput Pad #1", "") and its battery (-1 unknown).
    std::string slot_source(std::size_t slot) const;
    int slot_battery(std::size_t slot) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool automatic_ = true;
    InputConfig config_{};
    ResolvedProfile profile_{};
    ManagerOptions options_;
    void rebuild_mappers();
};

} // namespace skate3::input::pad
