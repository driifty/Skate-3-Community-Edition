// SPDX-License-Identifier: GPL-3.0-only
#pragma once

// ==== weather ==== The Weather pack (research/modding/WEATHER.md "The Weather pack", docs/MODDING.md "Weather pack"): a plain .sce mod
// of type "weather" (no encryption) that holds what the weather needs and the exe does not carry (user, 2026-12-05: "add this as a sce
// pack where it stores the resources and shaders so that the exe doesnt grow too much"):
//
//   info.json            "type": "weather"
//   mod/shaders/         weather_fall.vert.spv, weather_fall.frag.spv, weather_bolt.vert.spv, weather_bolt.frag.spv (SPIR-V): the
//                        falling rain / snow and the lightning bolt (renderer/shaders/weather_*.vert/.frag); weather_splash.vert.spv,
//                        weather_splash.frag.spv (1.1.0 on): the spray off the wheels on wet ground (optional: none without them)
//   mod/sounds/          thunder_near_N.ogg, thunder_far_N.ogg, rain_loop.ogg (weather_sounds.hpp)
//   mod/textures/        footprint.png (1.2.0 on): the shoe print pressed into snow (tools/weather/make_footprint.py; optional: an oval
//                        sole without it)
//
// The launcher copies the enabled pack into gamedata\weather\<id> (launcher/backend/weather.py); the playtest layout passes that folder
// as --weather-dir. The game reads the first folder there (by name) whose info.json says "weather". Without a pack the overcast, the
// snow cover, the wet ground and the flashes still show (they are in the world shader); nothing falls, no bolt is drawn and it is silent.
#include "weather_sounds.hpp"

#include <skate3/assets/custom_cosmetics.hpp>
#include <skate3/io/long_path.hpp>
#include <skate3/render/host_sky.hpp>
#include <skate3/replay/studio/json.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace skate3::viewer::weather_pack {

struct Pack {
    std::filesystem::path folder;
    std::string id, name, version;
    std::filesystem::path sounds; // mod/sounds (empty when it has none)
    bool shaders = false;         // all four shaders read (render::host_weather_shaders)
};

// The folders a game looks in: the ones it was given (--weather-dir; the playtest layout passes gamedata\weather), else `weather` beside
// the exe (where the build copies the pack) and local\weather.
inline std::vector<std::filesystem::path> roots(const std::vector<std::filesystem::path>& given, const std::filesystem::path& exe_dir) {
    if (!given.empty()) return given;
    std::vector<std::filesystem::path> r;
    if (!exe_dir.empty()) r.push_back(exe_dir / "weather");
    r.push_back(std::filesystem::path("local") / "weather");
    return r;
}

namespace detail {
inline std::optional<std::vector<std::uint32_t>> spirv(const std::filesystem::path& file) {
    std::error_code ec;
    if (!skate3::io::is_regular_file(file, ec)) return std::nullopt;
    const auto size = skate3::io::file_size(file, ec);
    if (ec || size < 20 || size % 4 != 0 || size > (4u << 20)) return std::nullopt;
    skate3::io::ifstream in(file, std::ios::binary);
    std::vector<std::uint32_t> words(static_cast<std::size_t>(size / 4));
    if (!in.read(reinterpret_cast<char*>(words.data()), static_cast<std::streamsize>(size))) return std::nullopt;
    if (words[0] != 0x07230203u) return std::nullopt; // SPIR-V's magic number
    return words;
}
inline std::optional<Pack> read(const std::filesystem::path& folder, std::string& problem) {
    namespace json = skate3::replay::studio::json;
    std::error_code ec;
    const auto info_path = folder / "info.json";
    if (!skate3::io::is_regular_file(info_path, ec)) return std::nullopt;
    json::Value info;
    try {
        skate3::io::ifstream in(info_path, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        info = json::parse(text);
    } catch (const std::exception& e) { problem = "info.json " + std::string(e.what()); return std::nullopt; }
    if (!info.is_object() || info.string("type") != "weather") return std::nullopt; // (not a Weather pack)
    Pack p;
    p.folder = folder;
    p.id = info.string("id", folder.filename().string());
    p.name = info.string("name", p.id);
    p.version = info.string("version");
    if (skate3::io::is_directory(folder / "mod" / "sounds", ec)) p.sounds = folder / "mod" / "sounds";
    auto shaders = std::make_shared<render::HostWeatherShaders>();
    const auto dir = folder / "mod" / "shaders";
    const auto fv = spirv(dir / "weather_fall.vert.spv"), ff = spirv(dir / "weather_fall.frag.spv");
    const auto bv = spirv(dir / "weather_bolt.vert.spv"), bf = spirv(dir / "weather_bolt.frag.spv");
    if (fv && ff && bv && bf) {
        shaders->fall_vert = *fv; shaders->fall_frag = *ff; shaders->bolt_vert = *bv; shaders->bolt_frag = *bf;
        const auto sv = spirv(dir / "weather_splash.vert.spv"), sf = spirv(dir / "weather_splash.frag.spv");
        if (sv && sf) { shaders->splash_vert = *sv; shaders->splash_frag = *sf; }
        const auto print_file = folder / "mod" / "textures" / "footprint.png";
        if (skate3::io::is_regular_file(print_file, ec)) {
            try {
                if (auto image = skate3::assets::decode_image_file(print_file); image && image->width && image->height) {
                    shaders->print = std::move(image->rgba);
                    shaders->print_width = image->width;
                    shaders->print_height = image->height;
                } else problem = "mod/textures/footprint.png could not be read (an oval sole instead)";
            } catch (const std::exception& e) { problem = std::string("mod/textures/footprint.png: ") + e.what(); }
        }
        render::set_host_weather_shaders(std::move(shaders));
        p.shaders = true;
    } else {
        problem = "mod/shaders is missing a weather_fall / weather_bolt .vert.spv / .frag.spv (or one is not SPIR-V)";
    }
    return p;
}
} // namespace detail

// Finds and loads the Weather pack once a process (the first call's folders count): its shaders go to the renderer
// (render::set_host_weather_shaders), its sounds folder is returned for weather_sounds::load. nullopt without one.
inline const std::optional<Pack>& load(const std::vector<std::filesystem::path>& folders) {
    static const std::optional<Pack> found = [&]() -> std::optional<Pack> {
        for (const auto& root : folders) {
            std::error_code ec;
            if (root.empty() || !skate3::io::is_directory(root, ec)) continue;
            std::vector<std::filesystem::path> candidates;
            if (skate3::io::is_regular_file(root / "info.json", ec)) candidates.push_back(root); // the folder itself a pack
            std::vector<std::filesystem::path> sub;
            for (skate3::io::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
                std::error_code fe;
                if (skate3::io::is_directory(it->path(), fe)) sub.push_back(it->path());
            }
            std::sort(sub.begin(), sub.end());
            candidates.insert(candidates.end(), sub.begin(), sub.end());
            for (const auto& folder : candidates) {
                std::string problem;
                auto pack = detail::read(folder, problem);
                if (!problem.empty()) std::cout << "WEATHER pack " << folder.filename().string() << ": " << problem << '\n';
                if (!pack) continue;
                std::cout << "WEATHER pack \"" << pack->name << "\" " << pack->version << " from " << folder.string() << " (shaders "
                          << (pack->shaders ? "yes" : "no") << ", sounds " << (pack->sounds.empty() ? "no" : "yes") << ")\n";
                return pack;
            }
        }
        std::cout << "WEATHER no Weather pack (install Weather.sce in the launcher): no falling rain / snow, bolt or weather sounds\n";
        return std::nullopt;
    }();
    return found;
}

} // namespace skate3::viewer::weather_pack
