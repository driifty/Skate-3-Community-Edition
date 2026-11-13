// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/io/long_path.hpp"
#include "retail_tu3.hpp"
#include "skate3/assets/stfs_package.hpp"
#include <atomic>
#include <chrono>
#include <fstream>
#include <stdexcept>

#if defined(_MSC_VER) && !defined(__clang__)
#include <cmath>
// Same SDK compatibility shim as tools/xex_dump.cpp.
#define __builtin_isnan std::isnan
#endif
#include <rex/runtime.h>
#include <rex/system/user_module.h>
#include <rex/system/xex_module.h>

namespace skate3::viewer {
namespace {
struct LoaderInputs {
    std::filesystem::path directory;
    ~LoaderInputs() {
        std::error_code ignored;
        skate3::io::remove(directory / "default.xex", ignored);
        skate3::io::remove(directory / "default.xexp", ignored);
        skate3::io::remove(directory, ignored);
    }
};
std::vector<std::uint8_t> read_file(const std::filesystem::path& path) {
    skate3::io::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("TU3: cannot open " + path.string());
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
}
std::vector<std::uint8_t> load_tu3_image(const std::filesystem::path& xex, const std::filesystem::path& update) {
    if (!skate3::io::is_regular_file(xex)) throw std::runtime_error("TU3: default.xex missing");
    auto patch = read_file(update);
    if (assets::StfsPackage::looks_like(patch)) {
        const assets::StfsPackage package(std::move(patch));
        const auto* entry = package.find("default.xexp");
        if (!entry) throw std::runtime_error("TU3: default.xexp missing from the update package");
        patch = package.read(*entry);
    }
    if (patch.size() < 4 || std::string_view(reinterpret_cast<const char*>(patch.data()), 4) != "XEX2")
        throw std::runtime_error("TU3: invalid default.xexp header");

    // The existing ReXGlue loader resolves a title update through the game's
    // VFS as a same-directory sidecar. Give it a temporary private mount with
    // the original bytes and leave the owner's game directory read-only.
    static std::atomic<unsigned> serial{};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto directory = std::filesystem::temp_directory_path() /
        ("skate3-xex-" + std::to_string(stamp) + "-" + std::to_string(serial++));
    if (!skate3::io::create_directory(directory)) throw std::runtime_error("TU3: could not create private mount");
    const LoaderInputs inputs{directory};
    skate3::io::copy_file(xex, directory / "default.xex");
    {
        skate3::io::ofstream output(directory / "default.xexp", std::ios::binary);
        output.write(reinterpret_cast<const char*>(patch.data()), static_cast<std::streamsize>(patch.size()));
        if (!output) throw std::runtime_error("TU3: could not stage the update bytes");
    }
    rex::Runtime runtime(directory);
    rex::RuntimeConfig config;
    config.tool_mode = true;
    if (runtime.Setup(std::move(config)) != 0 || runtime.LoadXexImage("game:\\default.xex") != 0)
        throw std::runtime_error("TU3: executable mapping failed");
    auto module = runtime.kernel_state()->GetExecutableModule();
    if (!module || !module->xex_module()) throw std::runtime_error("TU3: no executable image");
    const auto* mapped = module->xex_module();
    if (mapped->base_address() != 0x82000000u || mapped->image_size() < 0x1044000u)
        throw std::runtime_error("TU3: unsupported executable layout");
    const auto* bytes = runtime.memory()->TranslateVirtual(mapped->base_address());
    return {bytes, bytes + mapped->image_size()};
}
}
