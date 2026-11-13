// SPDX-License-Identifier: GPL-3.0-only
// Read-only: the saved skaters (CACBackEnd, save_cac.hpp) of one or more profile folders (<dir>/SKATER.P): per record the
// gender and every installed part id by PARTSLOT. Writes nothing. Usage: skate3_cac_dump <profile dir> [<profile dir> ...]
#include "skate3/assets/create_skater.hpp"
#include "skate3/assets/profile_save.hpp"
#include "skate3/assets/save_cac.hpp"
#include <cstdio>
#include <exception>

int main(int argc, char** argv) {
    using namespace skate3::assets;
    if (argc < 2) { std::fprintf(stderr, "usage: skate3_cac_dump <profile dir> [...]\n"); return 2; }
    for (int a = 1; a < argc; ++a) {
        try {
            ProfileSave save;
            save.open(argv[a]);
            std::printf("== %s (read %s%s%s)\n", argv[a], save.from_file() ? "yes" : "no", save.problem().empty() ? "" : ": ",
                        save.problem().c_str());
            const auto cac = save.skaters();
            if (!cac) { std::printf("  no CACBackEnd component\n"); continue; }
            for (std::size_t r = 0; r < cac->records.size(); ++r) {
                const auto& rec = cac->records[r];
                if (!rec) { std::printf("  record %zu: empty\n", r); continue; }
                int parts = 0;
                for (const auto& p : rec->installed) parts += p.valid() ? 1 : 0;
                std::printf("  record %zu: %s, %d installed parts%s\n", r, rec->male ? "male" : "female", parts,
                            rec->unparsed.empty() ? "" : " (unparsed bytes)");
                if (r == 0)
                    for (int s = 0; s < cac::slot_count; ++s)
                        if (const auto& p = rec->installed[static_cast<std::size_t>(s)]; p.valid())
                            std::printf("    %-12s %016llx %016llx\n", cac::slot_name(s), static_cast<unsigned long long>(p.model),
                                        static_cast<unsigned long long>(p.material));
            }
        } catch (const std::exception& e) {
            std::printf("== %s: %s\n", argv[a], e.what());
        }
    }
    return 0;
}
