// SPDX-License-Identifier: GPL-3.0-only
// ==== TAS ==== A stand-in core for tas_lock_tests: built like the real one (static C runtime, no thread-local storage), sealed with a
// throwaway key and loaded from memory. It has the core's export; its API answers `version` and counts calls of `info`, and it allocates
// and runs its static initializers, so the test proves those work in a DLL mapped by memory_module.cpp. Like the core it has no C++
// exceptions: a module mapped from memory is unknown to Windows' loader, and a throw inside it cannot find its type information.
#include "skate3/tas/core_abi.h"

#include <cstring>
#include <string>
#include <vector>

namespace {

int g_calls = 0;
std::vector<std::string> g_strings; // heap use inside the DLL

const std::string g_static_name = std::string("test-core-") + std::to_string(1); // a dynamic initializer (the CRT's start-up ran)

const char* version() {
    g_strings.push_back("test core " + std::to_string(g_strings.size()));
    return g_static_name.c_str();
}

void info(S3TasCore*, S3TasInfo* out) {
    std::memset(out, 0, sizeof *out);
    out->takes = static_cast<std::uint32_t>(++g_calls);
    std::strncpy(out->name, g_strings.empty() ? "" : g_strings.back().c_str(), sizeof out->name - 1);
}

S3TasApi make_api() {
    S3TasApi a{};
    a.abi = S3TAS_ABI_VERSION;
    a.size = sizeof(S3TasApi);
    a.version = version;
    a.info = info;
    return a;
}
const S3TasApi g_api = make_api();

} // namespace

extern "C" __declspec(dllexport) const S3TasApi* s3tas_core_api(std::uint32_t abi) { return abi == S3TAS_ABI_VERSION ? &g_api : nullptr; }
