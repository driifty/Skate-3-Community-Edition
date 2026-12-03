// SPDX-License-Identifier: GPL-3.0-only
// ==== TAS ==== memory_module.hpp: a PE32+ DLL mapped from memory.
#include "skate3/tas/memory_module.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstring>

namespace skate3::tas {
namespace {

using DllEntry = BOOL(WINAPI*)(HINSTANCE, DWORD, LPVOID);

bool fail(std::string* error, const std::string& why) {
    if (error) *error = why;
    return false;
}

DWORD protection_of(DWORD characteristics) {
    const bool x = characteristics & IMAGE_SCN_MEM_EXECUTE, r = characteristics & IMAGE_SCN_MEM_READ, w = characteristics & IMAGE_SCN_MEM_WRITE;
    if (x) return w ? PAGE_EXECUTE_READWRITE : r ? PAGE_EXECUTE_READ : PAGE_EXECUTE;
    if (w) return PAGE_READWRITE;
    return r ? PAGE_READONLY : PAGE_NOACCESS;
}

} // namespace

std::unique_ptr<MemoryModule> MemoryModule::load(std::span<const std::uint8_t> image, std::string* error) {
    const auto need = [&](std::size_t at, std::size_t n) { return at <= image.size() && n <= image.size() - at; };
    if (!need(0, sizeof(IMAGE_DOS_HEADER))) { fail(error, "not a DLL (too short)"); return nullptr; }
    IMAGE_DOS_HEADER dos;
    std::memcpy(&dos, image.data(), sizeof dos);
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 || !need(static_cast<std::size_t>(dos.e_lfanew), sizeof(IMAGE_NT_HEADERS64))) {
        fail(error, "not a DLL (no PE header)");
        return nullptr;
    }
    IMAGE_NT_HEADERS64 nt;
    std::memcpy(&nt, image.data() + dos.e_lfanew, sizeof nt);
    if (nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        !(nt.FileHeader.Characteristics & IMAGE_FILE_DLL)) {
        fail(error, "not an x64 DLL");
        return nullptr;
    }
    const auto& opt = nt.OptionalHeader;
    const auto dir = [&](int i) -> IMAGE_DATA_DIRECTORY { return i < static_cast<int>(opt.NumberOfRvaAndSizes) ? opt.DataDirectory[i] : IMAGE_DATA_DIRECTORY{}; };
    if (dir(IMAGE_DIRECTORY_ENTRY_TLS).Size) { fail(error, "the DLL uses thread-local storage (build it with /Zc:threadSafeInit- and no thread_local)"); return nullptr; }
    if (dir(IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT).Size) { fail(error, "the DLL has delay-loaded imports"); return nullptr; }
    const std::size_t sections_at = static_cast<std::size_t>(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    const std::size_t section_count = nt.FileHeader.NumberOfSections;
    if (!need(sections_at, section_count * sizeof(IMAGE_SECTION_HEADER)) || opt.SizeOfImage == 0 || opt.SizeOfHeaders > opt.SizeOfImage ||
        !need(0, opt.SizeOfHeaders)) {
        fail(error, "the DLL's headers are damaged");
        return nullptr;
    }

    std::unique_ptr<MemoryModule> m(new MemoryModule());
    m->size_ = opt.SizeOfImage;
    auto* base = static_cast<std::uint8_t*>(VirtualAlloc(reinterpret_cast<void*>(opt.ImageBase), m->size_, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!base) base = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, m->size_, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!base) { fail(error, "no memory for the DLL"); return nullptr; }
    m->base_ = base;
    const auto inside = [&](std::size_t rva, std::size_t n) { return rva <= m->size_ && n <= m->size_ - rva; };

    // headers and sections
    std::memcpy(base, image.data(), opt.SizeOfHeaders);
    std::vector<IMAGE_SECTION_HEADER> sections(section_count);
    std::memcpy(sections.data(), image.data() + sections_at, section_count * sizeof(IMAGE_SECTION_HEADER));
    for (const auto& s : sections) {
        const std::size_t raw = s.Misc.VirtualSize ? (std::min)(s.SizeOfRawData, s.Misc.VirtualSize) : s.SizeOfRawData; // (the rest is zero)
        if (!raw) continue;
        if (!need(s.PointerToRawData, raw) || !inside(s.VirtualAddress, raw)) { fail(error, "a section of the DLL is outside it"); return nullptr; }
        std::memcpy(base + s.VirtualAddress, image.data() + s.PointerToRawData, raw);
    }

    // base relocations
    if (const auto reloc = dir(IMAGE_DIRECTORY_ENTRY_BASERELOC); reloc.Size && reinterpret_cast<std::uintptr_t>(base) != opt.ImageBase) {
        if (!inside(reloc.VirtualAddress, reloc.Size)) { fail(error, "the DLL's relocations are damaged"); return nullptr; }
        const std::int64_t delta = static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(base) - opt.ImageBase);
        std::size_t at = reloc.VirtualAddress;
        const std::size_t end = reloc.VirtualAddress + reloc.Size;
        while (at + sizeof(IMAGE_BASE_RELOCATION) <= end) {
            IMAGE_BASE_RELOCATION block;
            std::memcpy(&block, base + at, sizeof block);
            if (block.SizeOfBlock < sizeof block || at + block.SizeOfBlock > end) break;
            const std::size_t entries = (block.SizeOfBlock - sizeof block) / sizeof(WORD);
            for (std::size_t i = 0; i < entries; ++i) {
                WORD e;
                std::memcpy(&e, base + at + sizeof block + i * sizeof(WORD), sizeof e);
                const int type = e >> 12;
                const std::size_t rva = block.VirtualAddress + (e & 0xFFF);
                if (type == IMAGE_REL_BASED_ABSOLUTE) continue;
                if (type == IMAGE_REL_BASED_DIR64 && inside(rva, 8)) {
                    std::uint64_t v;
                    std::memcpy(&v, base + rva, 8);
                    v += static_cast<std::uint64_t>(delta);
                    std::memcpy(base + rva, &v, 8);
                } else if (type == IMAGE_REL_BASED_HIGHLOW && inside(rva, 4)) {
                    std::uint32_t v;
                    std::memcpy(&v, base + rva, 4);
                    v += static_cast<std::uint32_t>(delta);
                    std::memcpy(base + rva, &v, 4);
                } else {
                    fail(error, "the DLL has a relocation this loader does not apply");
                    return nullptr;
                }
            }
            at += block.SizeOfBlock;
        }
    }

    // imports
    if (const auto imports = dir(IMAGE_DIRECTORY_ENTRY_IMPORT); imports.Size) {
        for (std::size_t at = imports.VirtualAddress; inside(at, sizeof(IMAGE_IMPORT_DESCRIPTOR)); at += sizeof(IMAGE_IMPORT_DESCRIPTOR)) {
            IMAGE_IMPORT_DESCRIPTOR d;
            std::memcpy(&d, base + at, sizeof d);
            if (!d.Name) break;
            if (!inside(d.Name, 1)) { fail(error, "the DLL's imports are damaged"); return nullptr; }
            const char* name = reinterpret_cast<const char*>(base + d.Name);
            HMODULE library = LoadLibraryA(name);
            if (!library) { fail(error, std::string("the DLL needs ") + name + ", which is not on this PC"); return nullptr; }
            m->libraries_.push_back(library);
            const std::size_t lookup = d.OriginalFirstThunk ? d.OriginalFirstThunk : d.FirstThunk;
            for (std::size_t i = 0;; ++i) {
                const std::size_t thunk_at = lookup + i * sizeof(std::uint64_t), iat_at = d.FirstThunk + i * sizeof(std::uint64_t);
                if (!inside(thunk_at, 8) || !inside(iat_at, 8)) { fail(error, "the DLL's imports are damaged"); return nullptr; }
                std::uint64_t thunk;
                std::memcpy(&thunk, base + thunk_at, 8);
                if (!thunk) break;
                FARPROC f = nullptr;
                std::string what;
                if (IMAGE_SNAP_BY_ORDINAL64(thunk)) {
                    f = GetProcAddress(library, reinterpret_cast<LPCSTR>(static_cast<std::uintptr_t>(IMAGE_ORDINAL64(thunk))));
                    what = "#" + std::to_string(IMAGE_ORDINAL64(thunk));
                } else {
                    const std::size_t by_name = static_cast<std::size_t>(thunk & 0x7FFFFFFF);
                    if (!inside(by_name, sizeof(WORD) + 1)) { fail(error, "the DLL's imports are damaged"); return nullptr; }
                    what = reinterpret_cast<const char*>(base + by_name + sizeof(WORD));
                    f = GetProcAddress(library, what.c_str());
                }
                if (!f) { fail(error, std::string("the DLL needs ") + name + " " + what + ", which this PC's " + name + " does not have"); return nullptr; }
                const auto address = reinterpret_cast<std::uint64_t>(f);
                std::memcpy(base + iat_at, &address, 8);
            }
        }
    }

    // page protection: the headers read-only, each section as it asks
    DWORD old = 0;
    VirtualProtect(base, opt.SizeOfHeaders, PAGE_READONLY, &old);
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    const std::size_t page = info.dwPageSize ? info.dwPageSize : 4096;
    for (const auto& s : sections) {
        const std::size_t size = (std::max)(s.Misc.VirtualSize, s.SizeOfRawData);
        if (!size || !inside(s.VirtualAddress, 1)) continue;
        const std::size_t from = s.VirtualAddress / page * page;
        const std::size_t to = (std::min)((s.VirtualAddress + size + page - 1) / page * page, m->size_);
        VirtualProtect(base + from, to - from, protection_of(s.Characteristics), &old);
    }
    FlushInstructionCache(GetCurrentProcess(), base, m->size_);

    // the exception table, so that unwinding through the core works
    if (const auto pdata = dir(IMAGE_DIRECTORY_ENTRY_EXCEPTION); pdata.Size && inside(pdata.VirtualAddress, pdata.Size)) {
        auto* table = reinterpret_cast<PRUNTIME_FUNCTION>(base + pdata.VirtualAddress);
        if (RtlAddFunctionTable(table, static_cast<DWORD>(pdata.Size / sizeof(RUNTIME_FUNCTION)), reinterpret_cast<DWORD64>(base))) m->function_table_ = table;
    }

    if (opt.AddressOfEntryPoint) {
        if (!inside(opt.AddressOfEntryPoint, 1)) { fail(error, "the DLL's entry point is outside it"); return nullptr; }
        m->entry_ = reinterpret_cast<std::uintptr_t>(base + opt.AddressOfEntryPoint);
        if (!reinterpret_cast<DllEntry>(m->entry_)(reinterpret_cast<HINSTANCE>(base), DLL_PROCESS_ATTACH, nullptr)) {
            m->entry_ = 0;
            fail(error, "the DLL refused to start");
            return nullptr;
        }
        m->attached_ = true;
    }
    return m;
}

void* MemoryModule::symbol(const char* name) const {
    if (!base_ || !name) return nullptr;
    IMAGE_DOS_HEADER dos;
    std::memcpy(&dos, base_, sizeof dos);
    IMAGE_NT_HEADERS64 nt;
    std::memcpy(&nt, base_ + dos.e_lfanew, sizeof nt);
    if (nt.OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_EXPORT) return nullptr;
    const auto exports = nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!exports.Size || exports.VirtualAddress + sizeof(IMAGE_EXPORT_DIRECTORY) > size_) return nullptr;
    IMAGE_EXPORT_DIRECTORY d;
    std::memcpy(&d, base_ + exports.VirtualAddress, sizeof d);
    for (DWORD i = 0; i < d.NumberOfNames; ++i) {
        DWORD name_rva;
        WORD ordinal;
        std::memcpy(&name_rva, base_ + d.AddressOfNames + i * sizeof(DWORD), sizeof name_rva);
        if (name_rva >= size_ || std::strcmp(reinterpret_cast<const char*>(base_ + name_rva), name) != 0) continue;
        std::memcpy(&ordinal, base_ + d.AddressOfNameOrdinals + i * sizeof(WORD), sizeof ordinal);
        if (ordinal >= d.NumberOfFunctions) return nullptr;
        DWORD function_rva;
        std::memcpy(&function_rva, base_ + d.AddressOfFunctions + ordinal * sizeof(DWORD), sizeof function_rva);
        if (function_rva >= exports.VirtualAddress && function_rva < exports.VirtualAddress + exports.Size) return nullptr; // a forwarder
        return function_rva < size_ ? base_ + function_rva : nullptr;
    }
    return nullptr;
}

MemoryModule::~MemoryModule() {
    if (attached_ && entry_) reinterpret_cast<DllEntry>(entry_)(reinterpret_cast<HINSTANCE>(base_), DLL_PROCESS_DETACH, nullptr);
    if (function_table_) RtlDeleteFunctionTable(static_cast<PRUNTIME_FUNCTION>(function_table_));
    for (auto it = libraries_.rbegin(); it != libraries_.rend(); ++it) FreeLibrary(static_cast<HMODULE>(*it));
    if (base_) VirtualFree(base_, 0, MEM_RELEASE);
}

} // namespace skate3::tas
