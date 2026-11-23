// SPDX-License-Identifier: GPL-3.0-only
// ==== skater setups ==== A command-line look at a profile's skaters and the setups folder (research/SKATER_SETUPS.md).
//
//   skate3_skater_setup_tool list <profile dir>                     the profile's five CAC slots
//   skate3_skater_setup_tool setups <setups dir>                    the saved setups
//   skate3_skater_setup_tool export <profile dir> <slot> <setups dir> <name> [--wear <part slot> <owned index>]
//       saves CAC slot <slot> of the profile as a new setup; --wear puts the record's <owned index>th owned part of that part
//       slot (0..25, cac::Slot order) on instead of the worn one, --morph <zone> <value> sets a body morph (customizations
//       zone 0..18, the raw slider value): a look that differs, for tests. The profile is only read.
#include "skate3/assets/profile_save.hpp"
#include "skate3/assets/skater_setups.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

using namespace skate3::assets;

namespace {

int usage() {
    std::cerr << "usage: skate3_skater_setup_tool list <profile dir> | setups <setups dir> |\n"
                 "       export <profile dir> <slot> <setups dir> <name> [--wear <part slot> <owned index>] [--morph <zone> <value>]\n";
    return 2;
}

std::optional<CacBackEndData> skaters(const std::string& dir) {
    ProfileSave profile;
    profile.open(dir);
    if (!profile.from_file()) {
        std::cerr << "no profile save in " << dir << (profile.problem().empty() ? std::string() : ": " + profile.problem()) << '\n';
        return std::nullopt;
    }
    return profile.skaters();
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return usage();
    const std::string command = argv[1];
    try {
        if (command == "list") {
            const auto cac = skaters(argv[2]);
            if (!cac) return 1;
            for (std::size_t slot = 0; slot < cac->records.size(); ++slot) {
                const auto& r = cac->records[slot];
                std::cout << "slot " << slot << ": ";
                if (!r) { std::cout << "empty\n"; continue; }
                if (!r->unparsed.empty()) { std::cout << "does not parse (" << r->unparsed.size() << " bytes kept)\n"; continue; }
                int worn = 0, owned = 0;
                for (std::size_t s = 0; s < r->installed.size(); ++s) {
                    worn += r->installed[s].valid() ? 1 : 0;
                    owned += static_cast<int>(r->owned[s].size());
                }
                std::cout << (cac_record_valid(*r) ? "a skater" : "not a skater the game takes") << ", " << (r->male ? "male" : "female")
                          << ", body " << r->body() << ", " << worn << " parts worn, " << owned << " owned, style " << r->style << ", stance "
                          << r->stance << ", recipe " << r->recipe.size() << " bytes\n        morphs";
                for (const float m : r->custom.morphs) std::cout << ' ' << m;
                std::cout << '\n';
            }
            return 0;
        }
        if (command == "recipe") { // a CAC recipe file (miscload.big data/cacrecipes/*.bin): its worn parts, model / material
            std::ifstream in(argv[2], std::ios::binary);
            const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
            const auto r = decode_cac_record(bytes);
            std::cout << (cac_record_valid(r) ? "a skater" : "not a skater the game takes") << ", " << (r.male ? "male" : "female") << '\n';
            for (std::size_t s = 0; s < r.installed.size(); ++s)
                if (r.installed[s].valid()) {
                    char line[64];
                    std::snprintf(line, sizeof line, "slot %2zu %016llx %016llx", s, static_cast<unsigned long long>(r.installed[s].model),
                                  static_cast<unsigned long long>(r.installed[s].material));
                    std::cout << line << '\n';
                }
            return 0;
        }
        if (command == "setups") {
            std::vector<std::string> problems;
            for (const auto& s : SkaterSetups(argv[2]).list(&problems)) std::cout << s.id << '\t' << s.name << '\n';
            for (const auto& p : problems) std::cout << "not read: " << p << '\n';
            return 0;
        }
        if (command == "export" && argc >= 6) {
            const auto cac = skaters(argv[2]);
            if (!cac) return 1;
            const int slot = std::atoi(argv[3]);
            if (slot < 0 || slot > 4 || !cac->records[static_cast<std::size_t>(slot)]) {
                std::cerr << "slot " << slot << " holds no record\n";
                return 1;
            }
            SkaterSetupData setup;
            setup.record = *cac->records[static_cast<std::size_t>(slot)];
            setup.name = argv[5];
            if (setup.name.size() > SkaterSetups::kMaxName) setup.name.resize(SkaterSetups::kMaxName);
            for (int i = 6; i + 2 < argc; ++i)
                if (std::string(argv[i]) == "--wear") {
                    const int part_slot = std::atoi(argv[i + 1]), index = std::atoi(argv[i + 2]);
                    if (part_slot < 0 || part_slot >= static_cast<int>(setup.record.installed.size())) { std::cerr << "no part slot " << part_slot << '\n'; return 1; }
                    const auto& owned = setup.record.owned[static_cast<std::size_t>(part_slot)];
                    if (index < 0 || index >= static_cast<int>(owned.size())) { std::cerr << "part slot " << part_slot << " owns " << owned.size() << " parts\n"; return 1; }
                    setup.record.installed[static_cast<std::size_t>(part_slot)] = owned[static_cast<std::size_t>(index)];
                    i += 2;
                } else if (std::string(argv[i]) == "--morph") {
                    const int zone = std::atoi(argv[i + 1]);
                    auto& morphs = setup.record.custom.morphs;
                    if (zone < 0 || zone >= static_cast<int>(morphs.size())) { std::cerr << "the record has " << morphs.size() << " morph zones\n"; return 1; }
                    morphs[static_cast<std::size_t>(zone)] = static_cast<float>(std::atof(argv[i + 2]));
                    i += 2;
                }
            const auto id = SkaterSetups(argv[4]).add(setup);
            if (id.empty()) { std::cerr << "not written\n"; return 1; }
            std::cout << id << '\t' << setup.name << '\n';
            return 0;
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return usage();
}
