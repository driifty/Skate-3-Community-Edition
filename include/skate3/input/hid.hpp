#pragma once
// HOST input: a small Win32 HID layer (SetupAPI + hid.dll from the Windows SDK, no third-party library) for the native
// PlayStation pad handlers (ps_pads.hpp, pad_manager.hpp). Behaves like hidapi's Windows backend, which RPCS3's HID pad
// handlers use (research/RPCS3_PAD_HANDLERS.md): devices open shared (read / write), input reports are read with overlapped
// ReadFile and never block the caller, and buffers are sized from the device's HIDP_CAPS report lengths.
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace skate3::input::hid {

struct DeviceInfo {
    std::wstring path;
    std::uint16_t vendor = 0, product = 0;
    std::uint16_t usage_page = 0, usage = 0;
    std::uint16_t input_length = 0, output_length = 0, feature_length = 0; // HIDP_CAPS, report id byte included
    bool bluetooth = false; // HID over Bluetooth (the interface path carries the HID service class GUID 00001124-...)
};

// Every HID interface whose vendor / product id is in `ids` (pairs of vid, pid). Interfaces that cannot be opened for
// attributes (another program holding them exclusively, e.g. HidHide) are skipped.
std::vector<DeviceInfo> enumerate(std::span<const std::pair<std::uint16_t, std::uint16_t>> ids);

// True for paths of Bluetooth HID interfaces (exposed for the tests).
bool path_is_bluetooth(std::wstring_view path);

class Device {
public:
    enum class Read { none, report, error };
    static std::unique_ptr<Device> open(const DeviceInfo& info);
    ~Device();
    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;

    const DeviceInfo& info() const { return info_; }
    // The next queued input report (byte 0 = report id), without waiting. Call until it returns none to drain the queue.
    Read read(std::vector<std::uint8_t>& report);
    // An output report (byte 0 = report id), padded / cut to the interface's output report length; waits up to 50 ms.
    bool write(std::span<const std::uint8_t> report);
    // Feature report `id`; `report` is resized to the interface's feature length and byte 0 holds the id.
    bool get_feature(std::uint8_t id, std::vector<std::uint8_t>& report);
    // The event signalled when a read completes (for WaitForMultipleObjects), as a HANDLE.
    void* read_event() const { return read_event_; }

private:
    Device() = default;
    DeviceInfo info_;
    void* handle_ = nullptr;
    void* read_event_ = nullptr;
    void* write_event_ = nullptr;
    std::vector<std::uint8_t> read_buffer_;
    std::vector<std::uint8_t> overlapped_; // OVERLAPPED storage (kept opaque so this header needs no windows.h)
    bool read_pending_ = false;
};

} // namespace skate3::input::hid
