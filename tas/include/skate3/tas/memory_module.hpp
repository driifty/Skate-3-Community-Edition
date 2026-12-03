// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== TAS ==== A DLL loaded from memory (HOST): the opened TAS core is mapped here, never written to a file (a file would let anyone
// with the mod copy the core out in one step). x64 DLLs only; no thread-local storage, no delay-loaded imports (the core is built
// for this: tas/README.md). What it does: the sections at their addresses, the base relocations, the imports (LoadLibrary /
// GetProcAddress), each section's page protection, the exception table (RtlAddFunctionTable: stack walks and structured exceptions
// pass through the core), then the DLL's entry point. Unloading reverses it. NOT supported: C++ exceptions thrown inside the DLL (the
// loader does not know the module, so a throw cannot find its type information through RtlPcToFileHeader): the core is built
// without them (_HAS_EXCEPTIONS=0, /EHs-c-).
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace skate3::tas {

class MemoryModule {
public:
    // nullptr and `error` filled when the image cannot be loaded.
    static std::unique_ptr<MemoryModule> load(std::span<const std::uint8_t> image, std::string* error = nullptr);
    ~MemoryModule();
    MemoryModule(const MemoryModule&) = delete;
    MemoryModule& operator=(const MemoryModule&) = delete;

    // An exported function by name (nullptr: none).
    void* symbol(const char* name) const;
    const std::uint8_t* base() const { return base_; }
    std::size_t size() const { return size_; }

private:
    MemoryModule() = default;
    std::uint8_t* base_ = nullptr;
    std::size_t size_ = 0;
    void* function_table_ = nullptr; // RUNTIME_FUNCTION*, registered with RtlAddFunctionTable
    std::uintptr_t entry_ = 0;
    bool attached_ = false;
    std::vector<void*> libraries_; // HMODULEs of its imports
};

} // namespace skate3::tas
