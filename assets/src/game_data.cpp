// SPDX-License-Identifier: GPL-3.0-only
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/big_archive.hpp"
#include <stdexcept>
#include <string>

namespace skate3::assets {

AttribDatabase load_attrib_database(const std::filesystem::path& db_big) {
    const BigArchive big(db_big);
    const auto read = [&](std::string_view path) {
        const BigEntry* e = big.find(path);
        if (!e) throw std::runtime_error("db.big: missing " + std::string(path));
        return big.read(*e);
    };
    NameTable names;
    if (const BigEntry* report = big.find("data/db/skaterschema_summaryreport.txt")) {
        const auto text = big.read(*report);
        names.add_summary_report({reinterpret_cast<const char*>(text.data()), text.size()});
    }
    const auto schema_vlt = read("data/db/skaterschema.vlt"), schema_bin = read("data/db/skaterschema.bin");
    const auto coll_vlt = read("data/db/skatercollections.vlt"), coll_bin = read("data/db/skatercollections.bin");
    return AttribDatabase::load(schema_vlt, schema_bin, coll_vlt, coll_bin, std::move(names));
}

} // namespace skate3::assets
