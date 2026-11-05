// Read-only diagnostic: prints an attribute class's field definitions (key, layout offset, size, flags) and one
// collection's values, so native code reading `instance + offset` can be matched to the hashed field keys.
// Usage: skate3_attrib_class_layout <db.big> <class name> [collection name]
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    if (argc < 3) return 2;
    try {
        const auto db = skate3::assets::load_attrib_database(argv[1]);
        const skate3::assets::AttribClass* cls = nullptr;
        for (const auto& c : db.classes()) if (db.name(c.key) == argv[2]) cls = &c;
        if (!cls) { std::printf("class %s not found\n", argv[2]); return 1; }
        std::printf("class %s static_size %u layout %u\n", argv[2], cls->static_size, cls->layout);
        const auto* coll = argc > 3 ? db.find_collection(argv[2], argv[3]) : nullptr;
        for (const auto& f : cls->fields) {
            std::printf("%016llX %-28s off %4u size %3u flags %u type %s", static_cast<unsigned long long>(f.key), db.name(f.key).c_str(), f.offset, f.size, f.flags,
                        db.name(f.type).c_str());
            if (coll)
                if (const auto* v = coll->own(f.key); v && v->raw.size() >= 4) std::printf("  = f%g i%d", v->as_float(), v->as_int32());
            std::printf("\n");
        }
    } catch (const std::exception& e) {
        std::printf("ERROR %s\n", e.what());
        return 1;
    }
    return 0;
}
