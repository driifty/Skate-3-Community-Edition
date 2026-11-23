#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>

#include "logger.h"
#include "patch_engine.h"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <mutex>
#include <vector>

namespace {

sce::Logger g_logger;
std::unique_ptr<sce::PatchEngine> g_engine;
std::mutex g_engine_mutex;

std::filesystem::path module_path(HMODULE module) {
    std::vector<wchar_t> buffer(1024);
    for (;;) {
        const DWORD length = GetModuleFileNameW(module, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) return {};
        if (length < buffer.size() - 1) return std::filesystem::path(std::wstring(buffer.data(), length));
        buffer.resize(buffer.size() * 2);
    }
}

DWORD WINAPI runtime_worker(void* parameter) {
    const auto dll = static_cast<HMODULE>(parameter);
    const std::filesystem::path runtime_dir = module_path(dll).parent_path();
    const std::filesystem::path sce_root = runtime_dir.parent_path();
    const std::filesystem::path patches = sce_root / L"patches";
    g_logger.open(sce_root / L"patch-runtime.log");
    g_logger.write("SCE patch runtime started");

    auto engine = std::make_unique<sce::PatchEngine>(g_logger);
    {
        std::lock_guard<std::mutex> lock(g_engine_mutex);
        g_engine = std::move(engine);
    }

    std::vector<std::filesystem::path> files;
    std::error_code ec;
    if (std::filesystem::exists(patches, ec)) {
        for (std::filesystem::recursive_directory_iterator iterator(patches, std::filesystem::directory_options::skip_permission_denied, ec), end;
             iterator != end; iterator.increment(ec)) {
            if (ec) {
                g_logger.write("Patch directory scan error: " + ec.message());
                ec.clear();
                continue;
            }
            if (iterator->is_regular_file(ec) && _wcsicmp(iterator->path().extension().c_str(), L".cea") == 0)
                files.push_back(iterator->path());
        }
    }
    std::sort(files.begin(), files.end(), [](const auto& left, const auto& right) {
        return _wcsicmp(left.wstring().c_str(), right.wstring().c_str()) < 0;
    });

    std::size_t applied = 0;
    for (const auto& file : files) {
        std::lock_guard<std::mutex> lock(g_engine_mutex);
        if (g_engine && g_engine->apply_file(file)) ++applied;
    }
    g_logger.write("Patch startup complete: " + std::to_string(applied) + "/" + std::to_string(files.size()) + " file(s) applied");
    return 0;
}

} // namespace

extern "C" __declspec(dllexport) BOOL WINAPI SCEPatchRuntimeDisableAll() {
    std::lock_guard<std::mutex> lock(g_engine_mutex);
    return g_engine && g_engine->disable_all() ? TRUE : FALSE;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, void*) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(module);
        HANDLE thread = CreateThread(nullptr, 0, runtime_worker, module, 0, nullptr);
        if (thread) CloseHandle(thread);
    }
    return TRUE;
}
