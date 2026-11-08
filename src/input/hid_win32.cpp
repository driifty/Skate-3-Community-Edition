// HOST input: Win32 HID access (SetupAPI + hid.dll). See include/skate3/input/hid.hpp.
#include "skate3/input/hid.hpp"

#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>

#include <algorithm>
#include <cwchar>
#include <cwctype>

namespace skate3::input::hid {
namespace {

OVERLAPPED* as_overlapped(std::vector<std::uint8_t>& storage) {
    if (storage.size() < sizeof(OVERLAPPED)) storage.assign(sizeof(OVERLAPPED), 0);
    return reinterpret_cast<OVERLAPPED*>(storage.data());
}

bool query(HANDLE handle, DeviceInfo& info) {
    HIDD_ATTRIBUTES attributes{};
    attributes.Size = sizeof(attributes);
    if (!HidD_GetAttributes(handle, &attributes)) return false;
    info.vendor = attributes.VendorID;
    info.product = attributes.ProductID;
    PHIDP_PREPARSED_DATA preparsed = nullptr;
    if (HidD_GetPreparsedData(handle, &preparsed)) {
        HIDP_CAPS caps{};
        if (HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS) {
            info.usage_page = caps.UsagePage;
            info.usage = caps.Usage;
            info.input_length = caps.InputReportByteLength;
            info.output_length = caps.OutputReportByteLength;
            info.feature_length = caps.FeatureReportByteLength;
        }
        HidD_FreePreparsedData(preparsed);
    }
    return true;
}

} // namespace

bool path_is_bluetooth(std::wstring_view path) {
    std::wstring lower(path);
    std::transform(lower.begin(), lower.end(), lower.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    // Bluetooth classic HID interfaces carry the HID service class GUID; their hardware id uses vendor id source 2
    // ("_vid&0002054c" for Sony) where USB interfaces read "vid_054c".
    return lower.find(L"{00001124-0000-1000-8000-00805f9b34fb}") != std::wstring::npos || lower.find(L"_vid&0002") != std::wstring::npos;
}

std::vector<DeviceInfo> enumerate(std::span<const std::pair<std::uint16_t, std::uint16_t>> ids) {
    std::vector<DeviceInfo> found;
    GUID guid{};
    HidD_GetHidGuid(&guid);
    const HDEVINFO set = SetupDiGetClassDevsW(&guid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return found;
    SP_DEVICE_INTERFACE_DATA interface_data{};
    interface_data.cbSize = sizeof(interface_data);
    for (DWORD index = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &guid, index, &interface_data); ++index) {
        DWORD size = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &interface_data, nullptr, 0, &size, nullptr);
        if (size < sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) continue;
        std::vector<std::uint8_t> storage(size);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(storage.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &interface_data, detail, size, nullptr, nullptr)) continue;
        DeviceInfo info;
        info.path = detail->DevicePath;
        // The interface path names the vendor ("vid_054c" over USB, "_vid&0002054c" over Bluetooth): skip other vendors'
        // devices without opening them.
        {
            std::wstring lower = info.path;
            std::transform(lower.begin(), lower.end(), lower.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
            const bool vendor_listed = std::any_of(ids.begin(), ids.end(), [&](const auto& id) {
                wchar_t vid[8];
                swprintf(vid, 8, L"%04x", id.first);
                return lower.find(std::wstring(L"vid_") + vid) != std::wstring::npos || lower.find(std::wstring(L"_vid&0002") + vid) != std::wstring::npos ||
                       lower.find(std::wstring(L"_vid&0001") + vid) != std::wstring::npos;
            });
            if (!vendor_listed) continue;
        }
        // No access rights: enough for attributes and caps, and works for devices other programs hold.
        const HANDLE handle = CreateFileW(info.path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (handle == INVALID_HANDLE_VALUE) continue;
        const bool ok = query(handle, info);
        CloseHandle(handle);
        if (!ok) continue;
        const bool wanted = std::any_of(ids.begin(), ids.end(), [&](const auto& id) { return id.first == info.vendor && id.second == info.product; });
        if (!wanted) continue;
        info.bluetooth = path_is_bluetooth(info.path);
        found.push_back(std::move(info));
    }
    SetupDiDestroyDeviceInfoList(set);
    std::sort(found.begin(), found.end(), [](const DeviceInfo& a, const DeviceInfo& b) { return a.path < b.path; });
    return found;
}

std::unique_ptr<Device> Device::open(const DeviceInfo& info) {
    HANDLE handle = CreateFileW(info.path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                FILE_FLAG_OVERLAPPED, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        handle = CreateFileW(info.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return {};
    std::unique_ptr<Device> device(new Device);
    device->info_ = info;
    device->handle_ = handle;
    device->read_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    device->write_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    device->read_buffer_.assign(std::max<std::size_t>(info.input_length, 64), 0);
    HidD_SetNumInputBuffers(handle, 64);
    return device;
}

Device::~Device() {
    if (handle_) {
        if (read_pending_) {
            OVERLAPPED* overlapped = as_overlapped(overlapped_);
            CancelIoEx(handle_, overlapped);
            DWORD ignored = 0;
            GetOverlappedResult(handle_, overlapped, &ignored, TRUE);
        }
        CloseHandle(handle_);
    }
    if (read_event_) CloseHandle(read_event_);
    if (write_event_) CloseHandle(write_event_);
}

Device::Read Device::read(std::vector<std::uint8_t>& report) {
    OVERLAPPED* overlapped = as_overlapped(overlapped_);
    DWORD bytes = 0;
    if (!read_pending_) {
        *overlapped = OVERLAPPED{};
        overlapped->hEvent = read_event_;
        ResetEvent(read_event_);
        if (ReadFile(handle_, read_buffer_.data(), static_cast<DWORD>(read_buffer_.size()), &bytes, overlapped)) {
            report.assign(read_buffer_.begin(), read_buffer_.begin() + std::min<std::size_t>(bytes, read_buffer_.size()));
            return Read::report;
        }
        if (GetLastError() != ERROR_IO_PENDING) return Read::error;
        read_pending_ = true;
    }
    if (!GetOverlappedResult(handle_, overlapped, &bytes, FALSE)) {
        if (GetLastError() == ERROR_IO_INCOMPLETE) return Read::none;
        read_pending_ = false;
        return Read::error;
    }
    read_pending_ = false;
    report.assign(read_buffer_.begin(), read_buffer_.begin() + std::min<std::size_t>(bytes, read_buffer_.size()));
    return Read::report;
}

bool Device::write(std::span<const std::uint8_t> report) {
    if (info_.output_length == 0 || report.empty()) return false;
    std::vector<std::uint8_t> buffer(info_.output_length, 0);
    std::copy_n(report.begin(), std::min<std::size_t>(report.size(), buffer.size()), buffer.begin());
    OVERLAPPED overlapped{};
    overlapped.hEvent = write_event_;
    ResetEvent(write_event_);
    DWORD bytes = 0;
    if (!WriteFile(handle_, buffer.data(), static_cast<DWORD>(buffer.size()), &bytes, &overlapped)) {
        if (GetLastError() != ERROR_IO_PENDING) return false;
        if (WaitForSingleObject(write_event_, 50) != WAIT_OBJECT_0) {
            CancelIoEx(handle_, &overlapped);
            GetOverlappedResult(handle_, &overlapped, &bytes, TRUE);
            return false;
        }
        if (!GetOverlappedResult(handle_, &overlapped, &bytes, FALSE)) return false;
    }
    return true;
}

bool Device::get_feature(std::uint8_t id, std::vector<std::uint8_t>& report) {
    report.assign(info_.feature_length ? info_.feature_length : 64, 0);
    report[0] = id;
    if (!HidD_GetFeature(handle_, report.data(), static_cast<ULONG>(report.size()))) return false;
    return true;
}

} // namespace skate3::input::hid
