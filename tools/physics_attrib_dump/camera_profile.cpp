// Offline writer of the private camera profile S3CAM01: every collection of the retail camera attribute classes
// (camera_shots, camera, camera_tracker, camera_lag_profile, camera_compass, camera_positioner) with inheritance resolved.
// One line per field: "F class collection layoutOffset fieldHash type hexWords..." ; reference fields: "R class collection
// layoutOffset fieldHash targetClass targetCollection". Field meaning is applied by the reader (research/CAMERA.md).
// Usage: skate3_camera_profile DB.big NEW_OUT [names.txt]   (names.txt = extra candidate collection names to resolve)
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
int main(int argc, char** argv) {
    using namespace skate3::assets;
    try {
        if (argc < 3) { std::cerr << "Usage: skate3_camera_profile DB.big NEW_OUT [names.txt]\n"; return 2; }
        if (std::filesystem::exists(argv[2])) throw std::runtime_error("Refusing existing output profile");
        auto db = load_attrib_database(argv[1]);
        if (argc > 3) { std::ifstream in(argv[3]); std::string l; while (std::getline(in, l)) { while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back(); if (!l.empty()) db.names().add(l); } }
        std::ofstream out(argv[2]);
        out << "S3CAM01\n";
        std::size_t lines = 0;
        for (const char* cls : {"camera_shots", "camera", "camera_tracker", "camera_lag_profile", "camera_compass", "camera_positioner", "camera_droppredictor", "camera_shake"}) {
            const auto* c = db.find_class(attrib_hash64(cls));
            if (!c) throw std::runtime_error(std::string("Missing class ") + cls);
            for (const auto& col : db.collections()) {
                if (col.class_key != c->key) continue;
                const std::string name = db.name(col.key);
                auto fields = db.resolve_all(col);
                std::sort(fields.begin(), fields.end(), [](const auto& a, const auto& b) {
                    const auto ao = a.value->def ? a.value->def->offset : 0, bo = b.value->def ? b.value->def->offset : 0;
                    return ao != bo ? ao < bo : a.value->field < b.value->field; });
                out << "C " << cls << ' ' << name << '\n';
                for (const auto& r : fields) {
                    const auto& v = *r.value;
                    const unsigned off = v.def ? v.def->offset : 0;
                    char head[96];
                    if (db.name(v.type) == "Attrib::RefSpec") {
                        const auto rs = v.refspec();
                        out << "R " << cls << ' ' << name << ' ' << off << ' ' << db.name(v.field) << ' ' << db.name(rs.class_key) << ' ' << db.name(rs.key) << '\n';
                    } else if (!v.is_text() && !v.raw.empty()) {
                        std::snprintf(head, sizeof head, "F %s %s %u %s", cls, name.c_str(), off, db.name(v.field).c_str());
                        out << head;
                        for (std::size_t i = 0; i < v.raw.size(); i += 4) {
                            char w[16];
                            if (v.raw.size() - i >= 4) std::snprintf(w, sizeof w, " %02x%02x%02x%02x", v.raw[i], v.raw[i + 1], v.raw[i + 2], v.raw[i + 3]);
                            else std::snprintf(w, sizeof w, " %02x", v.raw[i]);
                            out << w;
                        }
                        out << '\n';
                    } else continue;
                    ++lines;
                }
            }
        }
        std::cout << "Wrote " << argv[2] << " (" << lines << " fields)\n";
    } catch (const std::exception& e) { std::cerr << "ERROR " << e.what() << '\n'; return 1; }
    return 0;
}
