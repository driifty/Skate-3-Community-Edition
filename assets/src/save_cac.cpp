// SPDX-License-Identifier: GPL-3.0-only
// ==== saves ==== CACBackEnd::Data v8 (skate3/assets/save_cac.hpp; research/SAVE_SKATER_TEAM_GRAPHICS.md section 2).
#include "skate3/assets/save_cac.hpp"
#include <algorithm>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace skate3::assets {
namespace {
constexpr std::size_t kThumbBytes = 15000, kSkinBytes = 64, kOwnedEntries = 6000, kOutfitBytes = 17763;
constexpr std::size_t kGraphicBytes = 86016, kUrlBytes = 256;

// A CACRecord stream: big-endian fields back to back (one WriteData tuple), unlike the tuple stream around it.
struct In {
    std::span<const std::uint8_t> b;
    std::size_t at = 0;
    void need(std::size_t n) const {
        if (b.size() - at < n) throw std::runtime_error("CAC record: truncated at byte " + std::to_string(at));
    }
    std::uint8_t u8() { need(1); return b[at++]; }
    std::uint32_t u32() {
        need(4);
        const auto v = std::uint32_t(b[at]) << 24 | std::uint32_t(b[at + 1]) << 16 | std::uint32_t(b[at + 2]) << 8 | b[at + 3];
        at += 4;
        return v;
    }
    std::uint64_t u64() { const std::uint64_t hi = u32(); return hi << 32 | u32(); }
    float f32() { return std::bit_cast<float>(u32()); }
    std::span<const std::uint8_t> take(std::size_t n) { need(n); const auto s = b.subspan(at, n); at += n; return s; }
    CacPartId part() { CacPartId p; p.model = u64(); p.material = u64(); return p; }
    // A u32 element count from the file, checked against the bytes left (each element is at least `entry_bytes`) before
    // anything is allocated for it: a corrupt count fails here instead of resizing a vector to gigabytes.
    std::uint32_t count(std::size_t entry_bytes) {
        const std::uint32_t n = u32();
        if (n > (b.size() - at) / entry_bytes) throw std::runtime_error("CAC record: count " + std::to_string(n) + " exceeds the data at byte " + std::to_string(at));
        return n;
    }
};
struct Out {
    std::vector<std::uint8_t> b;
    void u8(std::uint8_t v) { b.push_back(v); }
    void u32(std::uint32_t v) { for (int s = 24; s >= 0; s -= 8) b.push_back(static_cast<std::uint8_t>(v >> s)); }
    void u64(std::uint64_t v) { u32(static_cast<std::uint32_t>(v >> 32)); u32(static_cast<std::uint32_t>(v)); }
    void f32(float v) { u32(std::bit_cast<std::uint32_t>(v)); }
    void put(std::span<const std::uint8_t> s) { b.insert(b.end(), s.begin(), s.end()); }
    void fixed(std::span<const std::uint8_t> s, std::size_t n) { // exactly n bytes: cut or zero-padded
        put(s.first(std::min(s.size(), n)));
        b.resize(b.size() + (n - std::min(s.size(), n)), std::uint8_t{0});
    }
    void part(const CacPartId& p) { u64(p.model); u64(p.material); }
};

CacCustomizations read_customizations(In& in) { // Customizations::Deserialize 0x82C2D278
    CacCustomizations c;
    c.version = in.u32();
    if (c.version != 6) throw std::runtime_error("CAC customizations: version " + std::to_string(c.version) + " (6 expected)");
    c.male = in.u8() != 0;
    c.colour_max = in.u32();
    c.colours.resize(in.count(4 + 16)); // slot, base / highlight, part
    for (auto& e : c.colours) {
        e.slot = in.u32();
        for (auto& v : e.base) v = in.f32();
        for (auto& v : e.highlight) v = in.f32();
        e.part = in.part();
    }
    c.stamp_max = in.u32();
    c.stamps.resize(in.count(4 + 16 + 8 + 2)); // path length + path, part, material, user_gen, key
    for (auto& s : c.stamps) {
        const auto path = in.take(in.u32());
        s.path.assign(path.begin(), path.end());
        s.part = in.part();
        s.stamp_material = in.u64();
        s.user_gen = in.u8();
        s.key = in.u8();
    }
    c.morphs.resize(in.count(4));
    for (auto& m : c.morphs) m = in.f32();
    for (auto& l : c.locations) l = in.u32();
    for (auto& p : c.placements) for (auto& v : p) v = in.f32();
    c.topless = in.u8() != 0;
    return c;
}
void write_customizations(Out& out, const CacCustomizations& c) { // Customizations::Serialize 0x82C2CF38
    out.u32(c.version);
    out.u8(c.male ? 1 : 0);
    out.u32(c.colour_max);
    out.u32(static_cast<std::uint32_t>(c.colours.size()));
    for (const auto& e : c.colours) {
        out.u32(e.slot);
        for (const float v : e.base) out.f32(v);
        for (const float v : e.highlight) out.f32(v);
        out.part(e.part);
    }
    out.u32(c.stamp_max);
    out.u32(static_cast<std::uint32_t>(c.stamps.size()));
    for (const auto& s : c.stamps) {
        out.u32(static_cast<std::uint32_t>(s.path.size()));
        out.put({reinterpret_cast<const std::uint8_t*>(s.path.data()), s.path.size()});
        out.part(s.part);
        out.u64(s.stamp_material);
        out.u8(s.user_gen);
        out.u8(s.key);
    }
    out.u32(static_cast<std::uint32_t>(c.morphs.size()));
    for (const float m : c.morphs) out.f32(m);
    for (const auto l : c.locations) out.u32(l);
    for (const auto& p : c.placements) for (const float v : p) out.f32(v);
    out.u8(c.topless ? 1 : 0);
}

// Closet v1 with two emptied Outfit v4 (CACRecord::Init: closet emptied, last worn -1). The emptied outfit's field values are I.
std::vector<std::uint8_t> fresh_closet() {
    Out o;
    o.u32(1);
    o.u32(0xFFFFFFFFu);
    o.u32(0xFFFFFFFFu);
    o.u32(2);
    for (int outfit = 0; outfit < 2; ++outfit) {
        o.u32(4);
        o.b.resize(o.b.size() + kThumbBytes, std::uint8_t{0});
        o.u32(0);
        for (int c = 0; c < 13; ++c) {
            for (int k = 0; k < 6; ++k) o.f32(0.f);
            o.part({});
            o.u64(~std::uint64_t(0));
        }
        o.u8(outfit == 0 ? 1 : 0);
        for (int s = 0; s < 26; ++s) o.part({});
        for (int m = 0; m < 19; ++m) o.f32(0.f);
        for (int s = 0; s < 5; ++s) {
            o.u8(0);
            o.u32(0xFFFFFFFFu);
            for (int k = 0; k < 4; ++k) o.u64(kCacInvalidPart);
            o.b.resize(o.b.size() + kUrlBytes, std::uint8_t{0});
        }
        o.u32(0);
        o.u32(3);
        o.b.resize(o.b.size() + kSkinBytes, std::uint8_t{0});
        for (int z = 0; z < 5; ++z) o.u32(0xFFFFFFFFu);
        for (int z = 0; z < 5; ++z) { o.f32(0.f); o.f32(1.f); o.f32(-1.f); o.f32(-1.f); }
        o.u8(0);
    }
    return std::move(o.b);
}
} // namespace

std::string CacRecordData::body() const {
    const auto end = std::find(skin_normal.begin(), skin_normal.end(), std::uint8_t{0});
    return {skin_normal.begin(), end};
}
void CacRecordData::set_body(std::string_view name) {
    if (body() == name) return;
    skin_normal.fill(0);
    std::memcpy(skin_normal.data(), name.data(), std::min(name.size(), skin_normal.size() - 1));
}
CacRecordData CacRecordData::fresh(bool male) {
    CacRecordData r;
    r.male = male;
    r.custom.male = male;
    r.custom.colours.resize(13);
    for (std::uint32_t s = 0; s < 13; ++s) r.custom.colours[s].slot = s;
    r.custom.morphs.assign(19, 0.f);
    for (auto& p : r.custom.placements) p = {0.f, 1.f, -1.f, -1.f};
    r.closet = fresh_closet();
    r.owned_pad.clear();
    return r;
}

CacRecordData decode_cac_record(std::span<const std::uint8_t> stream) { // CACRecord::Deserialize 0x82DE0408
    In in{stream};
    CacRecordData r;
    r.version = in.u32();
    if (r.version != kCacVersion) throw std::runtime_error("CAC record: version " + std::to_string(r.version) + " (8 expected)");
    in.u32(); // the recipe size copy, discarded by the game
    r.recipe_version = in.u32();
    const auto recipe = in.take(in.u32());
    r.recipe.assign(recipe.begin(), recipe.end());
    r.truck = in.f32();
    r.wheel = in.f32();
    r.hat_type = in.u32();
    r.stance = in.u32();
    r.style = in.u32();
    r.posture = in.u32();
    for (auto& g : r.gestures) g = in.u32();
    r.male = in.u8() != 0;
    r.unk8236 = in.u32();
    const auto skin = in.take(kSkinBytes);
    std::copy(skin.begin(), skin.end(), r.skin_normal.begin());
    const auto thumb = in.take(kThumbBytes);
    r.thumbnail.assign(thumb.begin(), thumb.end());
    r.thumb_size = in.u32();
    for (auto& p : r.installed) p = in.part();
    std::size_t owned = 0;
    for (auto& list : r.owned) {
        const std::uint32_t n = in.count(16);
        if (n > kOwnedEntries - owned) throw std::runtime_error("CAC record: more than 6000 owned parts");
        list.resize(n);
        owned += list.size();
        for (auto& p : list) p = in.part();
    }
    const auto pad = in.take((kOwnedEntries - owned) * 16);
    r.owned_pad.assign(pad.begin(), pad.end());
    for (auto& c : r.colour_ids) c = in.u64();
    const auto closet_at = in.at; // Closet::Deserialize 0x82DDB2F8: version, last worn male / female, the outfits
    in.u32();
    in.u32();
    in.u32();
    in.take(std::size_t(in.u32()) * kOutfitBytes);
    r.closet.assign(stream.begin() + static_cast<std::ptrdiff_t>(closet_at), stream.begin() + static_cast<std::ptrdiff_t>(in.at));
    r.custom = read_customizations(in);
    r.trailing.assign(stream.begin() + static_cast<std::ptrdiff_t>(in.at), stream.end());
    return r;
}

std::vector<std::uint8_t> encode_cac_record(const CacRecordData& r) { // CACRecord::Serialize sub_82DE0738
    if (!r.unparsed.empty()) return r.unparsed;
    Out o;
    o.u32(r.version);
    o.u32(static_cast<std::uint32_t>(r.recipe.size()));
    o.u32(r.recipe_version);
    o.u32(static_cast<std::uint32_t>(r.recipe.size()));
    o.put(r.recipe);
    o.f32(r.truck);
    o.f32(r.wheel);
    o.u32(r.hat_type);
    o.u32(r.stance);
    o.u32(r.style);
    o.u32(r.posture);
    for (const auto g : r.gestures) o.u32(g);
    o.u8(r.male ? 1 : 0);
    o.u32(r.unk8236);
    o.put(r.skin_normal);
    o.fixed(r.thumbnail, kThumbBytes);
    o.u32(r.thumb_size);
    for (const auto& p : r.installed) o.part(p);
    std::size_t owned = 0;
    for (const auto& list : r.owned) {
        o.u32(static_cast<std::uint32_t>(list.size()));
        for (const auto& p : list) o.part(p);
        owned += list.size();
    }
    if (owned > kOwnedEntries) throw std::runtime_error("CAC record: more than 6000 owned parts");
    if (r.owned_pad.size() == (kOwnedEntries - owned) * 16) o.put(r.owned_pad); // GetOwnedPartIDs pads with kInvalidPartID
    else for (std::size_t i = owned; i < kOwnedEntries; ++i) o.part({});
    for (const auto c : r.colour_ids) o.u64(c);
    o.put(r.closet.empty() ? fresh_closet() : r.closet);
    write_customizations(o, r.custom);
    o.put(r.trailing);
    return std::move(o.b);
}

std::vector<std::uint8_t> encode_cac_customizations(const CacCustomizations& c) {
    Out o;
    write_customizations(o, c);
    return std::move(o.b);
}

bool cac_record_valid(const CacRecordData& r) {
    if (!r.unparsed.empty()) return true; // kept as read: it was written as valid
    return r.installed[3].valid() && !r.recipe.empty(); // IsCharacterValid: Rostral (PARTSLOT 3) installed and recipeDatasize != 0
}

CacBackEndData decode_cac_backend(const MemcardChunk& leaf) { // CACBackEnd::LoadData 0x82519878 + LoadUserGenData 0x82519D90
    if (leaf.version != kCacVersion) throw std::runtime_error("CAC component: version " + std::to_string(leaf.version) + " (8 expected)");
    TupleReader r(leaf);
    CacBackEndData d;
    for (auto& slot : d.records) {
        if (!r.flag()) continue;
        const auto stream = r.any();
        try {
            slot = decode_cac_record(stream);
        } catch (const std::exception&) {
            slot.emplace();
            slot->unparsed.assign(stream.begin(), stream.end());
        }
    }
    d.user_gen_version = r.u32();
    const auto& t = leaf.tuples;
    const std::size_t at = r.position();
    static constexpr std::array<std::size_t, 7> widths{kGraphicBytes, 4, kUrlBytes, 4, 4, 4, 4};
    d.graphics_present = t.size() - at >= 28;
    for (std::size_t i = 0; d.graphics_present && i < 28; ++i) d.graphics_present = t[at + i].size() == widths[i % 7];
    if (d.graphics_present) {
        for (auto& g : d.graphics) {
            const auto data = r.bytes(kGraphicBytes);
            g.data.assign(data.begin(), data.end());
            g.length = r.u32();
            const auto url = r.bytes(kUrlBytes);
            std::copy(url.begin(), url.end(), g.url.begin());
            for (auto& c : g.colour) c = r.f32();
        }
    }
    while (r.remaining()) {
        const auto rest = r.any();
        d.extra.emplace_back(rest.begin(), rest.end());
    }
    return d;
}

void encode_cac_backend(const CacBackEndData& d, MemcardChunk& leaf) { // CACBackEnd::SaveData 0x825199B8 + sub_82519C60
    TupleWriter w;
    for (const auto& slot : d.records) { // the game writes IsCharacterValid here; the port writes every slot it holds (header)
        w.flag(slot.has_value());
        if (slot) w.bytes(encode_cac_record(*slot));
    }
    w.u32(d.user_gen_version);
    if (d.graphics_present)
        for (const auto& g : d.graphics) {
            std::vector<std::uint8_t> data(g.data.begin(), g.data.end());
            data.resize(kGraphicBytes, std::uint8_t{0});
            w.bytes(data);
            w.u32(g.length);
            w.bytes(g.url);
            for (const float c : g.colour) w.f32(c);
        }
    for (const auto& t : d.extra) w.bytes(t);
    leaf.version = kCacVersion;
    leaf.tuples = std::move(w.tuples);
}

} // namespace skate3::assets
