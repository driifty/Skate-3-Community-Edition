// Offline writer of the private physical-skater profile S3SKEL02
// (research/PHYSICAL_SKATER.md): the 24 stock PHYS_TPOSE bone records plus the
// raw retail Attribulator layouts the skater body construction reads.
// Usage: skate3_skater_profile DB.big PHYS_TPOSE.txt NEW_OUT
#include "skate3/assets/game_data.hpp"
#include "skate3/assets/attrib_vlt.hpp"
#include "skate3/skater_profile.hpp"
#include "skate3/skater_joints.hpp"
#include "skate3/skater_drives.hpp"
#include <algorithm>
#include <filesystem>
#include <optional>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>
using namespace skate3::assets;
int main(int argc, char** argv) {
    try {
        if (argc != 4) { std::cerr << "Usage: skate3_skater_profile DB.big PHYS_TPOSE.txt NEW_OUT\n"; return 2; }
        if (std::filesystem::exists(argv[3])) throw std::runtime_error("Refusing existing output profile");
        auto db = load_attrib_database(argv[1]);
        std::vector<char> bytes{'S','3','S','K','E','L','0','4'};
        const auto append = [&](std::uint32_t w) { for (unsigned j = 0; j < 4; ++j) bytes.push_back(static_cast<char>((w >> (j * 8)) & 255)); };
        // Bones: count, then per bone a 32-byte NUL-padded name and 28 raw words.
        std::ifstream in(argv[2]); std::string line;
        if (!std::getline(in, line) || line.rfind("S3BONES1", 0) != 0) throw std::runtime_error("Expected an S3BONES1 table");
        std::vector<std::pair<std::string, std::vector<std::uint32_t>>> bones;
        while (std::getline(in, line)) {
            std::istringstream w(line); std::string kind, name; std::uint64_t offset; w >> kind >> name >> offset;
            if (kind != "BONE" || name.size() >= 32) throw std::runtime_error("Bad bone line");
            std::vector<std::uint32_t> words(28); for (auto& x : words) { std::string h; w >> h; x = static_cast<std::uint32_t>(std::stoul(h, nullptr, 16)); }
            bones.emplace_back(name, words);
        }
        if (bones.size() != 24) throw std::runtime_error("PHYS_TPOSE must have 24 bones");
        append(static_cast<std::uint32_t>(bones.size()));
        for (const auto& [name, words] : bones) {
            for (unsigned i = 0; i < 32; ++i) bytes.push_back(i < name.size() ? name[i] : '\0');
            for (auto x : words) append(x);
        }
        // Raw layouts: each in-layout field's big-endian bytes at its own offset.
        const auto layout = [&](const char* cls, const char* key, std::size_t size) {
            const auto* c = db.find_class(attrib_hash64(cls)); const auto* col = db.find_collection(cls, key);
            if (!c || !col) throw std::runtime_error(std::string("Missing ") + cls + "/" + key);
            if (c->layout != size) throw std::runtime_error(std::string("Unexpected layout size for ") + cls);
            std::vector<unsigned char> raw(size, 0);
            for (const auto& f : c->fields) {
                if (!f.in_layout() || f.is_array()) continue;
                const auto r = db.resolve_field(*col, f.key);
                if (!r || !r->value) throw std::runtime_error(std::string("Unresolved field in ") + cls + "/" + key);
                const auto& v = r->value->raw;
                if (f.offset + v.size() > raw.size() || v.size() > f.size) throw std::runtime_error("Field outside layout");
                std::copy(v.begin(), v.end(), raw.begin() + f.offset);
            }
            std::cout << cls << '/' << key << " layout " << size << " bytes\n";
            for (std::size_t i = 0; i < size; i += 4)
                append(std::uint32_t(raw[i]) << 24 | std::uint32_t(raw[i + 1]) << 16 | std::uint32_t(raw[i + 2]) << 8 | raw[i + 3]);
        };
        layout("physics_skeleton", "default", 224);
        layout("physics_skeleton_bones", "default", 576);
        layout("physics_skeleton_joints", "default", 440);
        layout("physics_skeleton_drives", "default", 828);
        layout("animation_drives", "local", 16);
        layout("animation_drives", "root", 16);
        // Scalars read by body construction 82BE4900 outside those layouts.
        const auto scalar = [&](const char* cls, std::uint64_t key) {
            const auto* col = db.find_collection(cls, "default");
            const auto r = col ? db.resolve_field(*col, key) : std::nullopt;
            if (!r || !r->value || (r->value->raw.size() != 4 && r->value->raw.size() != 1)) throw std::runtime_error(std::string("Unresolved scalar in ") + cls);
            // Full Bool attributes may contain one guest byte, not a padded
            // word. Preserve native lbz at byte0 by placing it in the top byte.
            append(r->value->raw.size()==1?std::uint32_t(r->value->raw[0])<<24:r->value->as_u32());
        };
        scalar("physics_skeleton_bones", 0x07204F10DD937907ull); // [+68] lookup 82BE4940..4970 (capsule radius scalar)
        scalar("physics_wipeout", 0x3689013D7ADBDD2Aull);        // +312, f25 at 82BE4A74
        scalar("animation", 0x6DDD9384BE03A6EAull);              // +352 inertia multiply type (82BE4EDC)
        scalar("animation", 0x425C501754441F41ull);              // +356 inertia factor (82BE4EF4/4F0C)
        scalar("physics_skeleton_joints", 0x9CF0C7C389179E4Cull); // EnforceSwingFree, 82BE6674
        scalar("physics_skeleton_joints", 0x265499FAEA27836Aull); // EnforceTwistFree, 82BE6848
        // Explicit out-of-layout drive values: collision scalar, constructor
        // +216..228, transition +232..276, and invocation-count scalar.
        constexpr std::uint64_t drive_keys[]{0x057EDDFA341F9492ull,
            0xE1A7F2DCFAB0B8D0ull,0xF300FFD599E1709Eull,0xF508D452B962F68Dull,0x15A26B6143E7DF97ull,
            0x138976EAF99DF926ull,0xC313093118C7A83Full,0x1E6BDF62043784FCull,0xBD3E4F132848A588ull,
            0xD7652B4B19BB4747ull,0xC4B564DFD233CF04ull,0x14A2DDDD0A35C267ull,0x24D5AA7F214A901Cull,
            0x6C6CCD16A0A438ADull,0x7379F8AB250BF611ull,0x28446A9E25DCC04Cull,0xB59D493B3DB372C8ull,0xE1B89BB09D725EECull};
        for(auto key:drive_keys)scalar("physics_skeleton_drives",key);
        for(const char* name:{"Use_Drives","DriveStrengthLocal","DriveStrengthRootLocal"})scalar("animation",attrib_hash64(name));
        // 82BE7C20..7EC0 copies owner+172 + part*24 from a fixed layout offset
        // per part; require it to be PART_<bone> for that part's bone.
        const auto* bones_class = db.find_class(attrib_hash64("physics_skeleton_bones"));
        for (std::size_t i = 0; i < bones.size(); ++i) {
            const auto key = attrib_hash64("PART_" + bones[i].first);
            const auto it = std::find_if(bones_class->fields.begin(), bones_class->fields.end(), [&](const auto& f) { return f.key == key; });
            if (it == bones_class->fields.end() || it->offset != skate3::research::skeleton_bone_data_offsets[i] || it->size != 24)
                throw std::runtime_error("PART_" + bones[i].first + " is not at the 82BE7860 offset");
        }
        std::cout << "PART_<bone> offsets match 82BE7860\n";
        constexpr const char* joint_names[]{"JOINT_NECK_NECK1","JOINT_SPINE3_NECK","JOINT_LEFT_FOREARM_HAND",
            "JOINT_LEFT_ARM_FOREARM","JOINT_LEFT_SHOULDER_ARM","JOINT_SPINE3_LEFT_SHOULDER",
            "JOINT_RIGHT_FOREARM_HAND","JOINT_RIGHT_ARM_FOREARM","JOINT_RIGHT_SHOULDER_ARM","JOINT_SPINE3_RIGHT_SHOULDER",
            "JOINT_SPINE2_SPINE3","JOINT_SPINE1_SPINE2","JOINT_SPINE_SPINE1","JOINT_HIPS_SPINE",
            "JOINT_LEFT_FOOT_TOE_BASE","JOINT_LEFT_LEG_FOOT","JOINT_LEFT_UPLEG_LEG","JOINT_HIPS_LEFT_LEG",
            "JOINT_RIGHT_FOOT_TOE_BASE","JOINT_RIGHT_LEG_FOOT","JOINT_RIGHT_UPLEG_LEG","JOINT_HIPS_RIGHT_LEG"};
        const auto* joint_class=db.find_class(attrib_hash64("physics_skeleton_joints"));
        for(unsigned i=0;i<22;++i){const auto key=attrib_hash64(joint_names[i]);
            const auto it=std::find_if(joint_class->fields.begin(),joint_class->fields.end(),[&](const auto& f){return f.key==key;});
            if(it==joint_class->fields.end()||it->offset!=skate3::research::skeleton_joint_data_offsets[i]||it->size!=20)
                throw std::runtime_error(std::string(joint_names[i])+" is not at the 82BE7EC4 offset");
        }
        std::cout << "22 JOINT_<bone> offsets match 82BE7EC4..812C\n";
        const auto* drive_class=db.find_class(attrib_hash64("physics_skeleton_drives"));
        for(unsigned part=1;part<24;++part){const auto key=attrib_hash64("PART_"+bones[part].first);
            const auto it=std::find_if(drive_class->fields.begin(),drive_class->fields.end(),[&](const auto& f){return f.key==key;});
            if(it==drive_class->fields.end()||it->offset!=skate3::research::skeleton_drive_data_offsets[part-1]||it->size!=36)
                throw std::runtime_error("Drive PART_"+bones[part].first+" is not at the 82BE78C8 offset");
        }
        std::cout << "23 drive PART_<bone> offsets match 82BE78C8..7B40\n";
        std::ofstream out(argv[3], std::ios::binary); out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        if (!out) throw std::runtime_error("Profile write failed");
        std::cout << "Wrote S3SKEL04: S3SKEL03 data + 21 explicit drive words\n";
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
