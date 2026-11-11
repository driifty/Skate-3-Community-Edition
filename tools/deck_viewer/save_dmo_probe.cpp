// Lists (and optionally removes) the world-object records in a profile's SKATER.P (DynamicObjectsBackEnd::Data 0x42159EA4 v4,
// assets/save_components.hpp). Console only; never starts the game. Used to find props placed while testing (research/PCU_TOUR_DMOS.md).
// Usage: skate3_save_dmo_probe PROFILE_DIR                         list every record (model id, locator id, position, initial position)
//        skate3_save_dmo_probe PROFILE_DIR --remove-model HEX ...    drop the records with these model ids, back up SKATER.P first, write
#define _CRT_SECURE_NO_WARNINGS
#include "skate3/assets/profile_save.hpp"
#include "skate3/assets/save_components.hpp"

#include <cstdio>
#include <filesystem>
#include <set>
#include <string>

namespace sa = skate3::assets;

int main(int argc, char** argv) {
    if (argc < 2) { std::printf("usage: %s PROFILE_DIR [--remove-model HEX ...]\n", argv[0]); return 2; }
    const std::filesystem::path dir = argv[1];
    std::set<std::uint64_t> remove;
    for (int a = 2; a + 1 < argc; ++a) if (std::string(argv[a]) == "--remove-model") remove.insert(std::stoull(argv[++a], nullptr, 16));
    sa::ProfileSave profile;
    profile.open(dir);
    if (!profile.from_file()) { std::printf("%s: no readable SKATER.P (%s)\n", dir.string().c_str(), profile.problem().c_str()); return 1; }
    const auto* leaf = profile.leaf(sa::save_tag::dynamic_objects_group, sa::kSaveDynamicObjectsTag);
    if (!leaf || leaf->tuples.empty()) { std::printf("%s: no DynamicObjectsBackEnd::Data records\n", profile.path().string().c_str()); return 0; }
    auto s = sa::decode_save_dynamic_objects(*leaf);
    std::printf("%s: %zu records, tick %u\n", profile.path().string().c_str(), s.locators.size(), s.tick);
    std::size_t kept = 0;
    decltype(s.locators) out;
    for (const auto& raw : s.locators) {
        const auto l = sa::read_dynamic_locator(raw);
        const bool drop = remove.count(l.model_id) != 0;
        std::printf("  %s model %016llX locator %016llX at (%.2f %.2f %.2f) initial (%.2f %.2f %.2f)\n", drop ? "REMOVE" : "keep  ",
                    static_cast<unsigned long long>(l.model_id), static_cast<unsigned long long>(l.locator_id), l.position[0], l.position[1], l.position[2],
                    l.initial_position[0], l.initial_position[1], l.initial_position[2]);
        if (!drop) { out.push_back(raw); ++kept; }
    }
    if (remove.empty() || kept == s.locators.size()) return 0;
    const auto backup = profile.path().string() + ".before-dmo-cleanup";
    std::filesystem::copy_file(profile.path(), backup, std::filesystem::copy_options::overwrite_existing);
    s.locators = std::move(out);
    auto& target = profile.ensure_component(sa::save_tag::dynamic_objects_group, sa::kSaveDynamicObjectsTag, 4);
    sa::encode_save_dynamic_objects(s, target);
    profile.mark_dirty();
    if (!profile.write()) { std::printf("write failed\n"); return 1; }
    std::printf("kept %zu records; backup %s\n", kept, backup.c_str());
    return 0;
}
