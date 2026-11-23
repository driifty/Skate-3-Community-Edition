// SPDX-License-Identifier: GPL-3.0-only
// ==== online ==== The scenes (NIS) a Skate 2 port game plays at a Skate 3 spot, and how long each runs.
//
// A game shared with the Skate 2 Rust port runs SKATE 2's script over the Skate 3 spot's data (online_challenge.hpp,
// missions/skate2_challenge.hpp). That port plays a scene the script asks for only when it is one of Skate 3's own
// camera-only scenes that Skate 2's scene directory does not have (its skate3.rs is_scene / nis/directory.rs
// add_new_camera_scenes: a record of Skate 3's directory with no characters whose name hash Skate 2's lacks); any other scene
// goes as "no scene" and its end is reported at once. Every game of the round has to take the same branch, so this port
// reads the same two directories at run time: data\scene\scene_000.bin of each game's miscboot.big
// (Sk8::Scene::SceneBinDirectory: a 16-byte header {magic, version, scene count, character count}, then 104-byte
// SceneBinProperties_t records, big-endian: name hash +0, type +4, length (seconds) +32, character count +36 (u16),
// name +40 (64 bytes)). The scene's end itself comes from the round's presentation leader (its facts' notes).
//
// HOST: the port does not film these scenes; the round waits the scene's length as if it had.
#pragma once
#include "skate3/assets/big_archive.hpp"
#include "skate3/io/long_path.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace online_scenes {

struct Scene {
    std::uint32_t hash = 0;
    float length = 0.f; // seconds
    std::uint16_t characters = 0;
    std::string name;
};

inline std::vector<Scene> parse_directory(const std::vector<std::uint8_t>& bytes) {
    const auto u32 = [&](std::size_t at) {
        return (std::uint32_t{bytes[at]} << 24) | (std::uint32_t{bytes[at + 1]} << 16) | (std::uint32_t{bytes[at + 2]} << 8) | bytes[at + 3];
    };
    std::vector<Scene> scenes;
    if (bytes.size() < 16) return scenes;
    const std::size_t count = u32(8);
    if (bytes.size() < 16 + 104 * count) return scenes;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t at = 16 + 104 * i;
        Scene scene;
        scene.hash = u32(at);
        const std::uint32_t bits = u32(at + 32);
        static_assert(sizeof(float) == 4);
        std::memcpy(&scene.length, &bits, 4);
        scene.characters = static_cast<std::uint16_t>((bytes[at + 36] << 8) | bytes[at + 37]);
        for (std::size_t k = 0; k < 64 && bytes[at + 40 + k]; ++k) scene.name.push_back(static_cast<char>(bytes[at + 40 + k]));
        scenes.push_back(std::move(scene));
    }
    return scenes;
}

// One file of an EA BIG4 archive (Skate 2's .big: a big-endian header {"BIG4", size, count, header size}, then per entry
// {u32 offset, u32 size, zero-terminated name}; an entry is stored or RefPack-compressed). Empty when it is not there.
inline std::vector<std::uint8_t> read_big4(const std::filesystem::path& big, std::string_view name) {
    skate3::io::ifstream in(big, std::ios::binary);
    std::vector<std::uint8_t> head(16);
    if (!in.read(reinterpret_cast<char*>(head.data()), 16) || std::string_view(reinterpret_cast<const char*>(head.data()), 4) != "BIG4") return {};
    const auto be = [](const std::uint8_t* p) { return (std::uint32_t{p[0]} << 24) | (std::uint32_t{p[1]} << 16) | (std::uint32_t{p[2]} << 8) | p[3]; };
    const std::uint32_t count = be(head.data() + 8), header_size = be(head.data() + 12);
    if (header_size < 16 || header_size > (64u << 20)) return {};
    std::vector<std::uint8_t> index(header_size - 16);
    if (!in.read(reinterpret_cast<char*>(index.data()), static_cast<std::streamsize>(index.size()))) return {};
    const auto same = [](std::string_view a, std::string_view b) {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
            const auto fold = [](char c) { return c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c))); };
            return fold(x) == fold(y);
        });
    };
    std::size_t at = 0;
    for (std::uint32_t i = 0; i < count && at + 8 < index.size(); ++i) {
        const std::uint32_t offset = be(index.data() + at), size = be(index.data() + at + 4);
        at += 8;
        std::size_t end = at;
        while (end < index.size() && index[end]) ++end;
        const std::string_view entry(reinterpret_cast<const char*>(index.data() + at), end - at);
        at = end + 1;
        if (!same(entry, name)) continue;
        std::vector<std::uint8_t> data(size);
        in.seekg(offset);
        if (!in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size))) return {};
        // an entry may be RefPack-compressed (0x10FB / 0x90FB ...: Skate 2's scene directory is)
        if (data.size() > 2 && data[1] == 0xFB && (data[0] & 0x3E) == 0x10) return skate3::assets::refpack_decompress(data);
        return data;
    }
    return {};
}

// The scenes a Skate 2 port game plays at a Skate 3 spot.
class Playable {
public:
    // `skate3_miscboot`: Skate 3's miscboot.big; `skate2_miscboot`: Skate 2's (BIG4). False (and `why`) when either
    // directory cannot be read: no scene counts as playable then.
    bool load(const std::filesystem::path& skate3_miscboot, const std::filesystem::path& skate2_miscboot, std::string& why) {
        lengths_.clear();
        try {
            const skate3::assets::BigArchive archive(skate3_miscboot);
            const auto* entry = archive.find("data/scene/scene_000.bin");
            if (!entry) {
                why = "no data/scene/scene_000.bin in " + skate3_miscboot.string();
                return false;
            }
            const auto skate3 = parse_directory(archive.read(*entry));
            const auto skate2 = parse_directory(read_big4(skate2_miscboot, "data\\scene\\scene_000.bin"));
            if (skate3.empty() || skate2.empty()) {
                why = skate3.empty() ? "Skate 3's scene directory is empty" : "no scene directory in " + skate2_miscboot.string();
                return false;
            }
            std::unordered_set<std::uint32_t> known;
            for (const auto& scene : skate2) known.insert(scene.hash);
            for (const auto& scene : skate3)
                if (scene.characters == 0 && !known.contains(scene.hash)) lengths_.emplace(lower(scene.name), scene.length);
            why = std::to_string(lengths_.size()) + " of Skate 3's " + std::to_string(skate3.size()) + " scenes are camera scenes Skate 2 lacks (" +
                  std::to_string(skate2.size()) + " scenes there)";
            return true;
        } catch (const std::exception& e) {
            why = e.what();
            return false;
        }
    }
    // The scene's length in seconds when a Skate 2 port game plays it at a Skate 3 spot; nullopt when it does not.
    std::optional<float> length(std::string_view scene) const {
        const auto found = lengths_.find(lower(scene));
        return found == lengths_.end() ? std::nullopt : std::optional<float>(found->second);
    }
    std::size_t count() const { return lengths_.size(); }

private:
    static std::string lower(std::string_view text) {
        std::string out(text);
        for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return out;
    }
    std::unordered_map<std::string, float> lengths_;
};

} // namespace online_scenes
