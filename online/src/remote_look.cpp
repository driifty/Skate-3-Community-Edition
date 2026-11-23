#include "skate3/online/remote_look.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace skate3::online {
namespace {

struct LookError : std::runtime_error {
    explicit LookError(const std::string& what) : std::runtime_error(what) {}
};

// The Rust port's replay-archive `Store` codec and the game's recipe stream are both big-endian.
class BigEndian {
public:
    explicit BigEndian(ByteSpan data) : data_(data) {}
    std::size_t position() const { return at_; }
    std::size_t remaining() const { return data_.size() - at_; }
    ByteSpan raw(std::size_t count) {
        if (count > remaining()) throw LookError("truncated");
        const auto slice = data_.subspan(at_, count);
        at_ += count;
        return slice;
    }
    std::uint8_t u8() { return raw(1)[0]; }
    std::uint32_t u32() {
        const auto b = raw(4);
        return (std::uint32_t(b[0]) << 24) | (std::uint32_t(b[1]) << 16) | (std::uint32_t(b[2]) << 8) | std::uint32_t(b[3]);
    }
    std::uint64_t u64() {
        const std::uint64_t high = u32();
        return (high << 32) | u32();
    }
    float f32() {
        const std::uint32_t bits = u32();
        float value;
        std::memcpy(&value, &bits, sizeof value);
        return value;
    }
    // A count of items of at least `least` bytes each: never more than the bytes left can hold.
    std::size_t count(std::uint64_t value, std::size_t least, const char* what) {
        if (value > remaining() / (least ? least : 1)) throw LookError(std::string(what) + " count outside the bytes sent");
        return static_cast<std::size_t>(value);
    }
    std::string text(std::size_t length, std::size_t most, const char* what) {
        if (length > most) throw LookError(std::string(what) + " too long");
        const auto b = raw(length);
        return std::string(reinterpret_cast<const char*>(b.data()), b.size());
    }

private:
    ByteSpan data_;
    std::size_t at_ = 0;
};

bool name_text(std::string_view s, std::size_t most, std::string_view extra) {
    if (s.empty() || s.size() > most) return false;
    return std::all_of(s.begin(), s.end(), [&](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || extra.find(c) != std::string_view::npos; });
}
bool hex_id(std::string_view s) {
    if (s.empty() || s.size() > 16) return false;
    return std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); });
}
// A plain decimal number as the profile text writes them (operator<< of a float): finite, within +-1e6.
bool number(std::string_view s) {
    if (s.empty() || s.size() > 24) return false;
    if (!std::all_of(s.begin(), s.end(), [](char c) { return (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E'; })) return false;
    try {
        std::size_t used = 0;
        const float v = std::stof(std::string(s), &used);
        return used == s.size() && std::isfinite(v) && std::fabs(v) <= 1.0e6f;
    } catch (const std::exception&) { return false; }
}
bool number_triple(std::string_view s) {
    std::size_t parts = 0;
    while (true) {
        const auto comma = s.find(',');
        if (!number(s.substr(0, comma))) return false;
        ++parts;
        if (comma == std::string_view::npos) break;
        s.remove_prefix(comma + 1);
    }
    return parts == 3;
}

// The recipe inside a Skate 2 look (CharacterEntity::Pack v7; Rust crates/skate2-formats/src/recipe.rs parse_prefix,
// recipe/customizations.rs). Strings: u32 length + bytes. The limits are the Rust receiver's (`admissible`).
void read_recipe(ByteSpan bytes, Skate2Look& look) {
    BigEndian r(bytes);
    const auto string = [&](const char* what) { return r.text(r.u32(), 96, what); };
    if (r.u32() != 7) throw LookError("recipe version");
    look.schema = string("schema name");
    r.u32(); // category
    r.u32(); // memory category
    r.u32(); // clone type
    const auto components = r.count(r.u32(), 8, "components");
    if (components > 32) throw LookError("more than 32 components");
    std::size_t lods_total = 0, parameters_total = 0;
    look.components.resize(components);
    for (auto& component : look.components) {
        component.name = string("component name");
        const auto models = r.count(r.u32(), 12, "models");
        if (models > 4) throw LookError("more than 4 models in a component");
        component.models.resize(models);
        for (auto& model : component.models) {
            model.asset = r.u64();
            const auto lods = r.count(r.u32(), 21, "LODs");
            if (lods > 4) throw LookError("more than 4 LODs in a model");
            lods_total += lods;
            if (lods_total > 64) throw LookError("more than 64 LODs");
            model.lods.resize(lods);
            for (auto& lod : model.lods) {
                lod.level = r.u8();
                lod.asset = r.u64();
                lod.arena = r.u64();
                lod.instances.resize(r.count(r.u32(), 4, "material instances"));
                for (auto& instance : lod.instances) {
                    instance.resize(r.count(r.u32(), 12, "materials"));
                    for (auto& material : instance) {
                        material.asset = r.u64();
                        const auto parameters = r.count(r.u32(), 12, "shader parameters");
                        parameters_total += parameters;
                        if (parameters_total > 512) throw LookError("more than 512 texture parameters");
                        material.parameters.resize(parameters);
                        for (auto& parameter : material.parameters) {
                            parameter.channel = string("channel name");
                            parameter.texture = r.u64();
                        }
                    }
                }
            }
        }
    }
    if (r.u8() != 0) { // Character::Customizations v2
        look.customized = true;
        if (r.u32() != 2) throw LookError("customizations version");
        look.male = r.u8() != 0;
        r.u32(); // colour capacity
        look.colours.resize(r.count(r.u32(), 44, "colours"));
        // The values as the Rust sender leaves them (characters.rs `shared`): 0..8, not finite = 1.
        const auto channel = [&] { const float v = r.f32(); return std::isfinite(v) ? std::clamp(v, 0.f, 8.f) : 1.f; };
        for (auto& colour : look.colours) {
            colour.key = static_cast<std::int32_t>(r.u32());
            for (auto& v : colour.base) v = channel();
            for (auto& v : colour.highlight) v = channel();
            colour.model = r.u64();
            colour.material = r.u64();
        }
        r.u32(); // stamp capacity
        const auto stamps = r.count(r.u32(), 30, "stamps");
        for (std::size_t k = 0; k < stamps; ++k) { // the sender already put each stamp's decal into its part's parameters
            r.raw(r.count(r.u32(), 1, "stamp path"));
            r.raw(8 + 8 + 8 + 1 + 1);
        }
        r.u32(); // embedded capacity
        r.raw(2 * r.count(r.u32(), 2, "embedded stamps"));
        look.morphs.resize(r.count(r.u32(), 4, "morphs"));
        for (auto& v : look.morphs) { v = r.f32(); v = std::isfinite(v) ? std::clamp(v, -4.f, 4.f) : .5f; }
    }
    while (r.position() % 4)
        if (r.u8() != 0) throw LookError("recipe padding");
    const auto body = r.position();
    if (r.u32() != body) throw LookError("recipe size footer");
    if (r.remaining()) throw LookError("bytes after the recipe");
}

// Version 1 (Rust remote_skater.rs encode_character / Character::decode): the replay archive's character catalog.
// usize = u64, Vec = u64 count + items, String = u64 length + bytes, bool = one byte.
Skate2Look read_skate2(ByteSpan bytes) {
    BigEndian r(bytes);
    Skate2Look look;
    if (r.u8() != 1) throw LookError("character version");
    if (r.u64() != 1) throw LookError("not one character scene");
    look.category = r.text(r.count(r.u64(), 1, "category"), 32, "category");
    // A player is a pro or a created skater. The Rust game also knows livingworld / vehicle / test catalogs: not a player's.
    if (look.category != "marquee" && look.category != "createacharacter") throw LookError("category " + look.category.substr(0, 20));
    read_recipe(r.raw(r.count(r.u64(), 1, "recipe")), look);
    if (!name_text(look.schema, 64, "_-")) throw LookError("schema name");
    for (const auto& component : look.components)
        if (!name_text(component.name, 32, "_")) throw LookError("component name");
    if (r.u64() != 1) throw LookError("not one skinning palette");
    if (r.u64() != 0) throw LookError("palette scene index");
    look.lod_level = r.u8();
    look.bones = r.count(r.u64(), 64, "hierarchy bones");
    if (look.bones == 0 || look.bones > 512) throw LookError("hierarchy size");
    r.raw(look.bones * 64); // hierarchy_inverse_bind_pose: the port binds by bone name from the part files instead
    const auto parts = r.count(r.u64(), 48, "skinning parts");
    for (std::size_t p = 0; p < parts; ++p) {
        const auto component = r.u64(), model = r.u64(), lod = r.u64();
        if (component >= look.components.size() || model >= look.components[static_cast<std::size_t>(component)].models.size() ||
            lod >= look.components[static_cast<std::size_t>(component)].models[static_cast<std::size_t>(model)].lods.size())
            throw LookError("skinning part outside the recipe");
        const auto remap = r.count(r.u64(), 8, "bone remap");
        for (std::size_t k = 0; k < remap; ++k)
            if (r.u64() >= look.bones) throw LookError("bone remap outside the hierarchy");
        r.u64(); // fallback bone count
        r.u64(); // packed matrix count
    }
    if (r.u64() != 1) throw LookError("not one rig");
    const auto rig_bones = r.count(r.u64(), 4, "rig parents");
    if (rig_bones != look.bones) throw LookError("rig and hierarchy sizes differ");
    r.raw(rig_bones * 4);
    const auto trajectory = r.u8();
    if (trajectory > 1) throw LookError("trajectory flag");
    if (trajectory) r.u64();
    const auto skeleton_parts = r.count(r.u64(), 24, "skeleton parts");
    for (std::size_t p = 0; p < skeleton_parts; ++p) {
        r.raw(r.count(r.u64(), 1, "skeleton part name"));
        r.u64();
        r.u64();
    }
    if (r.count(r.u64(), 48, "bind") != rig_bones) throw LookError("bind size");
    r.raw(rig_bones * 48);
    if (r.count(r.u64(), 64, "inverse bind") != rig_bones) throw LookError("inverse bind size");
    r.raw(rig_bones * 64);
    r.raw(8 + 8 + 14 * 8 + 6 * 4); // hips, board, twist bones, local bounds
    if (r.remaining()) throw LookError("trailing bytes");
    return look;
}

Skate3Look read_skate3(ByteSpan bytes) {
    // 'S' '3', format 1, kind; Marquee: u8 length + name; Created: u16 (big-endian) length + text. Bytes after the
    // look are a later format's and are ignored.
    if (bytes.size() < 4 || bytes[2] != 1) throw LookError("look format");
    Skate3Look look;
    if (bytes[3] > 2) throw LookError("look kind");
    look.kind = static_cast<Skate3Look::Kind>(bytes[3]);
    if (look.kind == Skate3Look::Kind::Marquee) {
        if (bytes.size() < 5 || bytes.size() < 5u + bytes[4]) throw LookError("truncated");
        look.text.assign(reinterpret_cast<const char*>(bytes.data()) + 5, bytes[4]);
        if (!valid_look_name(look.text)) throw LookError("recipe name");
    } else if (look.kind == Skate3Look::Kind::Created) {
        if (bytes.size() < 6) throw LookError("truncated");
        const std::size_t length = (std::size_t(bytes[4]) << 8) | bytes[5];
        if (length > SKATE3_LOOK_TEXT || bytes.size() < 6 + length) throw LookError("truncated");
        look.text = checked_profile_text(std::string_view(reinterpret_cast<const char*>(bytes.data()) + 6, length));
        if (look.text.empty()) throw LookError("profile text");
    }
    return look;
}

} // namespace

bool valid_look_name(std::string_view name) {
    if (name.empty() || name.size() > SKATE3_LOOK_NAME) return false;
    return std::all_of(name.begin(), name.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

std::string checked_profile_text(std::string_view text) {
    if (text.empty() || text.size() > SKATE3_LOOK_TEXT) return {};
    std::string out;
    std::size_t lines = 0;
    bool selected = false;
    while (!text.empty()) {
        const auto end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty()) continue;
        if (++lines > SKATE3_LOOK_LINES) return {};
        std::vector<std::string_view> f;
        for (std::string_view rest = line;;) {
            const auto tab = rest.find('\t');
            f.push_back(rest.substr(0, tab));
            if (tab == std::string_view::npos) break;
            rest.remove_prefix(tab + 1);
        }
        bool keep = false;
        if (f[0] == "select") {
            if (f.size() != 4 || !name_text(f[1], 32, "_") || !hex_id(f[2]) || !hex_id(f[3])) return {};
            keep = selected = true;
        } else if (f[0] == "scalar") {
            if (f.size() != 3 || !name_text(f[1], 64, "._") || !number(f[2])) return {};
            keep = f[1].starts_with("morphs."); // truck / wheel belong to the sender's physics
        } else if (f[0] == "tint") {
            if (f.size() != 4 || !name_text(f[1], 32, "_") || !number_triple(f[2]) || !number_triple(f[3])) return {};
            keep = true;
        } else if (f[0] == "stamp") {
            if (f.size() != 8 || !name_text(f[1], 32, "_") || !hex_id(f[2]) || !number(f[3]) || !number(f[4]) || !number(f[5]) || !number(f[6]) ||
                f[7].size() != 1 || f[7][0] < '0' || f[7][0] > '9')
                return {};
            keep = true;
        } else if (f[0] == "male") {
            if (f.size() != 2 || (f[1] != "0" && f[1] != "1")) return {};
            keep = true;
        } else if (f[0] != "posture" && f[0] != "colour" && f[0] != "corrected") return {}; // the three a builder does not read
        if (keep) { out.append(line); out.push_back('\n'); }
    }
    return selected ? out : std::string();
}

Bytes encode_skate3_look(const Skate3Look& look) {
    Bytes out{'S', '3', 1, 0};
    if (look.kind == Skate3Look::Kind::Marquee && valid_look_name(look.text)) {
        out[3] = 1;
        out.push_back(static_cast<std::uint8_t>(look.text.size()));
        out.insert(out.end(), look.text.begin(), look.text.end());
    } else if (look.kind == Skate3Look::Kind::Created) {
        const std::string text = checked_profile_text(look.text);
        if (!text.empty() && text.size() <= 0xffff) {
            out[3] = 2;
            out.push_back(static_cast<std::uint8_t>(text.size() >> 8));
            out.push_back(static_cast<std::uint8_t>(text.size()));
            out.insert(out.end(), text.begin(), text.end());
        }
    }
    return out;
}

DecodedLook decode_look(ByteSpan bytes) {
    DecodedLook out;
    if (bytes.empty()) return out;
    out.format = DecodedLook::Format::Unknown;
    try {
        if (bytes.size() > 128 * 1024) throw LookError("larger than a recipe");
        if (bytes[0] == 1) {
            out.skate2 = read_skate2(bytes);
            out.format = DecodedLook::Format::Skate2;
        } else if (bytes.size() >= 2 && bytes[0] == 'S' && bytes[1] == '3') {
            out.skate3 = read_skate3(bytes);
            out.format = DecodedLook::Format::Skate3;
        } else out.error = "character format " + std::to_string(int(bytes[0]));
    } catch (const std::exception& e) { out.error = e.what(); }
    return out;
}

} // namespace skate3::online
