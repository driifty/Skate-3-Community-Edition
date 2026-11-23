#include "patch_engine.h"

#include <Windows.h>

#include <algorithm>
#include <cstring>
#include <cwctype>
#include <limits>
#include <map>
#include <sstream>

namespace sce {
namespace {

std::wstring lower(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return value;
}

std::wstring basename(std::wstring value) {
    const std::size_t slash = value.find_last_of(L"\\/");
    if (slash != std::wstring::npos) value.erase(0, slash + 1);
    return value;
}

bool main_module_alias(const std::wstring& module) {
    const std::wstring name = lower(basename(module));
    if (name == L"$exe" || name == L"exe") return true;
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    return length > 0 && length < MAX_PATH && name == lower(basename(std::wstring(path, length)));
}

std::string hex_address(std::uintptr_t value) {
    std::ostringstream stream;
    stream << "0x" << std::hex << value;
    return stream.str();
}

bool safe_copy_from(void* destination, std::uintptr_t source, std::size_t size) {
    __try {
        std::memcpy(destination, reinterpret_cast<const void*>(source), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool safe_copy_to(std::uintptr_t destination, const void* source, std::size_t size) {
    __try {
        std::memcpy(reinterpret_cast<void*>(destination), source, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::string key_for(const PatchAddress& address) {
    std::wstring module = lower(address.module);
    std::string module_ascii;
    module_ascii.reserve(module.size());
    for (const wchar_t character : module)
        module_ascii.push_back(static_cast<char>(character));
    return module_ascii + "+" + std::to_string(address.offset);
}

} // namespace

PatchEngine::PatchEngine(Logger& logger) : logger_(logger) {}

bool PatchEngine::resolve(const PatchAddress& address, std::size_t size, std::uintptr_t& output, std::string& error) const {
    HMODULE module = main_module_alias(address.module) ? GetModuleHandleW(nullptr) : GetModuleHandleW(address.module.c_str());
    if (!module) {
        error = "module is not loaded";
        return false;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        error = "module has an invalid DOS header";
        return false;
    }
    const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + static_cast<std::uintptr_t>(dos->e_lfanew));
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        error = "module is not a valid 64-bit PE image";
        return false;
    }
    const std::uint64_t image_size = nt->OptionalHeader.SizeOfImage;
    if (size == 0 || size > kMaxWriteBytes || address.offset > image_size || size > image_size - address.offset) {
        error = "patch range falls outside the loaded module image";
        return false;
    }
    if (address.offset > static_cast<std::uint64_t>((std::numeric_limits<std::uintptr_t>::max)() - base)) {
        error = "resolved address overflowed";
        return false;
    }
    output = base + static_cast<std::uintptr_t>(address.offset);
    return true;
}

bool PatchEngine::read(std::uintptr_t address, std::size_t size, std::vector<std::uint8_t>& output) const {
    output.resize(size);
    return safe_copy_from(output.data(), address, size);
}

bool PatchEngine::write(std::uintptr_t address, const std::vector<std::uint8_t>& bytes, std::string& error) const {
    DWORD old_protection = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(address), bytes.size(), PAGE_EXECUTE_READWRITE, &old_protection)) {
        error = "VirtualProtect failed with error " + std::to_string(GetLastError());
        return false;
    }
    const bool copied = safe_copy_to(address, bytes.data(), bytes.size());
    if (copied)
        FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<const void*>(address), bytes.size());
    DWORD ignored = 0;
    const bool restored = VirtualProtect(reinterpret_cast<void*>(address), bytes.size(), old_protection, &ignored) != FALSE;
    if (!copied) error = "memory write caused a structured exception";
    else if (!restored) error = "memory was written but page protection could not be restored";
    return copied && restored;
}

bool PatchEngine::overlaps_existing(std::uintptr_t address, std::size_t size) const {
    const std::uintptr_t end = address + size;
    return std::any_of(applied_.begin(), applied_.end(), [address, end](const ResolvedWrite& item) {
        const std::uintptr_t item_end = item.address + item.enabled.size();
        return address < item_end && item.address < end;
    });
}

bool PatchEngine::apply_file(const std::filesystem::path& path) {
    std::lock_guard<std::mutex> lock(mutex_);
    const ParseResult parsed = parse_patch_file(path);
    if (!parsed.ok) {
        logger_.write("Rejected patch file: " + parsed.error);
        return false;
    }

    std::map<std::string, const Assertion*> assertions;
    std::map<std::string, const PatchWrite*> disables;
    for (const auto& item : parsed.script.enable.assertions) assertions.emplace(key_for(item.address), &item);
    for (const auto& item : parsed.script.disable.writes) disables.emplace(key_for(item.address), &item);

    std::vector<ResolvedWrite> pending;
    for (const auto& patch : parsed.script.enable.writes) {
        const Assertion& assertion = *assertions.at(key_for(patch.address));
        const PatchWrite& disable = *disables.at(key_for(patch.address));
        std::uintptr_t resolved = 0;
        std::string error;
        if (!resolve(patch.address, patch.bytes.size(), resolved, error)) {
            logger_.write("Rejected " + path.string() + ": " + error);
            return false;
        }
        if (overlaps_existing(resolved, patch.bytes.size()) || std::any_of(pending.begin(), pending.end(), [resolved, &patch](const ResolvedWrite& item) {
                return resolved < item.address + item.enabled.size() && item.address < resolved + patch.bytes.size();
            })) {
            logger_.write("Rejected " + path.string() + ": patch overlaps an already applied range");
            return false;
        }
        std::vector<std::uint8_t> actual;
        if (!read(resolved, assertion.expected.size(), actual) || actual != assertion.expected) {
            logger_.write("Rejected " + path.string() + ": assertion failed at " + hex_address(resolved));
            return false;
        }
        pending.push_back({resolved, patch.bytes, disable.bytes, path.string()});
    }

    std::size_t completed = 0;
    for (; completed < pending.size(); ++completed) {
        std::string error;
        if (!write(pending[completed].address, pending[completed].enabled, error)) {
            logger_.write("Write failed for " + path.string() + ": " + error + "; rolling back file");
            break;
        }
    }
    if (completed != pending.size()) {
        while (completed > 0) {
            --completed;
            std::string ignored;
            write(pending[completed].address, pending[completed].disabled, ignored);
        }
        return false;
    }
    applied_.insert(applied_.end(), pending.begin(), pending.end());
    logger_.write("Applied " + path.string() + " (" + std::to_string(pending.size()) + " write(s))");
    return true;
}

bool PatchEngine::disable_all() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<ResolvedWrite> remaining;
    for (auto item = applied_.rbegin(); item != applied_.rend(); ++item) {
        std::vector<std::uint8_t> current;
        if (!read(item->address, item->enabled.size(), current) || current != item->enabled) {
            logger_.write("Skipped restore for " + item->source + ": patched bytes changed after application");
            remaining.push_back(*item);
            continue;
        }
        std::string error;
        if (!write(item->address, item->disabled, error)) {
            logger_.write("Restore failed for " + item->source + ": " + error);
            remaining.push_back(*item);
        }
    }
    std::reverse(remaining.begin(), remaining.end());
    applied_ = std::move(remaining);
    return applied_.empty();
}

} // namespace sce
