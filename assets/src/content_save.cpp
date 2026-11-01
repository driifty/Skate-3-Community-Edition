// SPDX-License-Identifier: GPL-3.0-only
// ==== saves ==== Photos, replays and skate.Parks, read only (skate3/assets/content_save.hpp;
// research/SAVE_PHOTOS_REPLAYS_PARKS.md).
#include "skate3/assets/content_save.hpp"
#include "skate3/assets/memcard_save.hpp"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace skate3::assets {
namespace {
std::uint32_t be32(std::span<const std::uint8_t> b, std::size_t at) {
    if (at + 4 > b.size()) throw std::runtime_error("content save: read past the end");
    return std::uint32_t(b[at]) << 24 | std::uint32_t(b[at + 1]) << 16 | std::uint32_t(b[at + 2]) << 8 | b[at + 3];
}
std::uint64_t be64(std::span<const std::uint8_t> b, std::size_t at) { return std::uint64_t(be32(b, at)) << 32 | be32(b, at + 4); }
// Sk8::ByteStream: packed big-endian fields, no alignment.
struct Stream {
    std::span<const std::uint8_t> b;
    std::size_t at = 0;
    std::uint8_t u8() { if (at >= b.size()) throw std::runtime_error("content save: read past the end"); return b[at++]; }
    std::uint32_t u32() { const auto v = be32(b, at); at += 4; return v; }
    std::uint64_t u64() { const auto v = be64(b, at); at += 8; return v; }
    float f32() { return std::bit_cast<float>(u32()); }
    std::vector<std::uint8_t> take(std::size_t n) {
        if (n > b.size() - at) throw std::runtime_error("content save: block longer than the file");
        std::vector<std::uint8_t> v(b.begin() + static_cast<std::ptrdiff_t>(at), b.begin() + static_cast<std::ptrdiff_t>(at + n));
        at += n;
        return v;
    }
    std::vector<std::uint8_t> sized() { return take(u32()); }
};
std::string text(std::span<const std::uint8_t> b, std::size_t at, std::size_t max) {
    std::string s;
    for (std::size_t i = at; i < std::min(b.size(), at + max) && b[i]; ++i) s += static_cast<char>(b[i]);
    return s;
}
constexpr std::array<std::string_view, 4> kNames{"PHOTO_SKATER", "CFOTO_SKATER", "REPLY_SKATER", "SPARK_SKATER"};
} // namespace

std::string_view content_container_name(ContentKind k) { return kNames[static_cast<std::size_t>(k) - 1]; }
std::optional<ContentKind> content_kind_of(std::string_view name) {
    for (std::size_t i = 0; i < kNames.size(); ++i)
        if (name.find(kNames[i]) != std::string_view::npos) return static_cast<ContentKind>(i + 1);
    return std::nullopt;
}

std::vector<std::uint8_t> content_payload(std::vector<std::uint8_t> file) { // LoadTask::VerifyDataIntegrity 0x82EB45B0
    if (file.size() < 0x1C || std::memcmp(file.data(), "MC02", 4) != 0) return file;
    if (be32(file, 4) != file.size() || be32(file, 12) != file.size() - 0x1C) throw std::runtime_error("content save: MC02 sizes do not match");
    const std::span<const std::uint8_t> all(file);
    if (be32(all, 0x14) != ea_memcard_crc(all.subspan(0x1C)) || be32(all, 0x18) != ea_memcard_crc(all.first(0x18)))
        throw std::runtime_error("content save: MC02 wrapper CRC mismatch");
    return {file.begin() + 0x1C, file.end()};
}
bool content_crc_ok(std::span<const std::uint8_t> payload, std::uint32_t extra) {
    if (payload.size() < 4) return false;
    const auto stored = be32(payload, 0), crc = ea_memcard_payload_crc(payload);
    return stored == crc || stored == crc + extra;
}

ContentContainer ContentContainer::open(const std::filesystem::path& path, ContentKind kind) {
    ContentContainer c;
    c.kind = kind;
    c.path_ = path;
    std::error_code ec;
    if (!std::filesystem::is_directory(path, ec)) {
        std::ifstream in(path, std::ios::binary);
        c.package_.emplace(std::vector<std::uint8_t>{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()});
    }
    const auto index = c.file("INDEX");
    if (index.empty()) throw std::runtime_error("content save: no INDEX in " + path.string());
    const auto payload = content_payload(index);
    c.xbox = payload.size() != index.size();
    std::size_t at = 4; // UpdateIndexArrayFromBuffer 0x825256F8: the ids up to the first zero
    if (kind == ContentKind::career_photo) {
        if (be32(payload, 4) != 0xABCD0002u) throw std::runtime_error("content save: CFOTO INDEX without its 0xABCD0002 magic");
        at = 8;
    }
    for (; at + 4 <= payload.size() && be32(payload, at); at += 4) c.ids.push_back(be32(payload, at));
    if (const auto ddata = c.file("DDATA"); !ddata.empty()) c.ddata = content_payload(ddata);
    return c;
}
std::vector<std::uint8_t> ContentContainer::file(const std::string& name) const {
    if (package_) {
        const auto* f = package_->find(name);
        return f ? package_->read(*f) : std::vector<std::uint8_t>{};
    }
    std::ifstream in(path_ / name, std::ios::binary);
    if (!in) return {};
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
std::size_t ContentContainer::record_size() const {
    switch (kind) {
    case ContentKind::park: return 224;
    case ContentKind::replay: return 24;
    case ContentKind::photo: return 32;
    case ContentKind::career_photo: return xbox ? 288 : 320;
    }
    return 0;
}
std::span<const std::uint8_t> ContentContainer::record(std::size_t index) const {
    const std::size_t at = 4 + index * record_size();
    if (index >= ids.size() || at + record_size() > ddata.size()) return {};
    return std::span<const std::uint8_t>(ddata).subspan(at, record_size());
}
std::vector<std::uint8_t> ContentContainer::read(std::uint32_t id, char letter) const {
    char name[16];
    std::snprintf(name, sizeof name, "%X.%c", id, letter);
    auto bytes = file(name);
    return bytes.empty() ? bytes : content_payload(std::move(bytes));
}

std::vector<std::uint8_t> content_thumbnail(std::span<const std::uint8_t> h) { // PopulateHeaderGameData: JPEG at +20, size last
    if (h.size() < 24) return {};
    const auto size = be32(h, h.size() - 4);
    if (size == 0 || 20 + size > h.size() - 4) return {};
    return {h.begin() + 20, h.begin() + 20 + static_cast<std::ptrdiff_t>(size)};
}

SavedParkInfo read_saved_park_info(std::span<const std::uint8_t> r) {
    SavedParkInfo i;
    if (r.size() < 224) return i;
    i.online_id = be64(r, 0x00);
    i.owner_id = be64(r, 0x08);
    i.source_online_id = be64(r, 0x10);
    i.editor_id = be64(r, 0x18);
    i.block_hash = be64(r, 0x20);
    i.file_id = be32(r, 0x28);
    i.template_id = be64(r, 0x30);
    i.downloaded = r[0x38] != 0;
    i.needs_dlc = r[0x39] != 0;
    i.name = text(r, 0x3A, 16);
    i.author = text(r, 0x4A, 16);
    i.tags = text(r, 0x5A, 0xDA - 0x5A);
    return i;
}

SavedPark parse_saved_park(std::span<const std::uint8_t> p) { // body loader 0x82520698
    SavedPark park;
    std::span<const std::uint8_t> block;
    if (p.size() >= 12 && be32(p, 4) == 0xABCD0001u) {
        const std::size_t n1 = be32(p, 8);
        if (12 + n1 + 4 > p.size()) throw std::runtime_error("park: block longer than the body");
        block = p.subspan(12, n1);
        const std::size_t n2 = be32(p, 12 + n1);
        if (16 + n1 + n2 > p.size()) throw std::runtime_error("park: screenshot longer than the body");
        park.screenshot.assign(p.begin() + static_cast<std::ptrdiff_t>(16 + n1), p.begin() + static_cast<std::ptrdiff_t>(16 + n1 + n2));
    } else {
        park.legacy = true;
        block = p.subspan(std::min<std::size_t>(4, p.size()));
    }
    park.block.assign(block.begin(), block.end());
    Stream s{block};
    park.version = s.u32();
    const std::size_t size_a = s.u32(), size_b = s.u32(), size_c = s.u32(), size_d = s.u32();
    park.template_id = s.u64();
    const auto sub = [&](std::size_t size) { // a sub-block occupies its stated size; the tail past its records is unused heap
        const std::size_t end = s.at + size;
        if (end > block.size()) throw std::runtime_error("park: sub-block past the block");
        return end;
    };
    std::size_t end = sub(size_a);
    s.u32(); // 2: the terrain save version (dword_82FFED20)
    park.terrain.resize(s.u32());
    for (auto& t : park.terrain) {
        for (auto& v : t.position) v = s.f32();
        for (auto& v : t.rotation) v = s.f32();
        t.asset = s.u64();
        for (auto& v : t.tint) v = s.f32();
    }
    if (s.at > end) throw std::runtime_error("park: terrain overruns its block");
    s.at = end;
    end = sub(size_b);
    s.u32(); // 1 (dword_82FDFE84)
    park.objects.resize(s.u32());
    for (auto& o : park.objects) {
        for (auto& v : o.position) v = s.f32();
        for (auto& v : o.rotation) v = s.f32();
        o.asset = s.u64();
        o.enabled = s.u32();
    }
    if (s.at > end) throw std::runtime_error("park: objects overrun their block");
    s.at = end;
    for (auto* models : {&park.terrain_models, &park.object_models}) {
        end = sub(models == &park.terrain_models ? size_c : size_d);
        models->resize(s.u32());
        for (auto& m : *models) m = s.u64();
        if (s.at > end) throw std::runtime_error("park: model list overruns its block");
        s.at = end;
    }
    for (auto& v : park.start_matrix) v = s.f32();
    park.unlock_hashes.resize(s.u32());
    for (auto& h : park.unlock_hashes) h = s.u32();
    s.u32(); // NF
    park.dlc_codes.resize(s.u32());
    for (auto& code : park.dlc_codes) { const auto chars = s.sized(); code.assign(chars.begin(), chars.end()); }
    s.u32();    // NF
    s.take(256); // a per-category table (NF)
    s.u64();    // NF
    s.u32();    // NF
    park.teleporters = s.sized();
    if (s.at != block.size()) throw std::runtime_error("park: the block does not end where its fields do");
    return park;
}
std::uint64_t park_block_hash(std::span<const std::uint8_t> block) {
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (const auto b : block) h = (h * 0x100000001B3ull) ^ b;
    return h;
}

ReplayInfo read_replay_info(std::span<const std::uint8_t> r) {
    ReplayInfo i;
    if (r.size() < 24) return i;
    i.file_id = be32(r, 0);
    i.length_seconds = be32(r, 4);
    i.location = be64(r, 8);
    return i;
}
ReplayHeader parse_replay_header(std::span<const std::uint8_t> p) { // SerializeReplayDataToDataBuffer 0x8251B290
    ReplayHeader h;
    Stream s{p, 4};
    if (s.u8()) h.park_block = s.sized();
    for (auto& v : h.position) v = s.f32();
    h.world_hint = s.u64();
    h.world_id = s.u64();
    h.trim_start = s.f32();
    h.trim_end = s.f32();
    h.hull_states = s.sized();
    s.u32();          // GetMaxPhotos != 0
    s.u32();
    s.u32();          // photo-marker counts
    h.recipes = s.sized();
    const auto version = s.sized();
    h.version.assign(version.begin(), version.end());
    if (h.version.rfind("RPLY", 0) != 0) throw std::runtime_error("replay: no RPLY version string");
    // ICE edit tracks: channel 0 (37-byte keys), channels 5, 4, 18, 19, 21 (9 bytes), channel 22 (21 bytes)
    for (const std::size_t key : {37u, 9u, 9u, 9u, 9u, 9u, 21u}) s.take(std::size_t(s.u32()) * key);
    h.stream_at = s.at;
    return h;
}

PhotoBody parse_photo_body(ContentKind kind, std::span<const std::uint8_t> p) { // 0x8251E600 / 0x8251F688
    PhotoBody b;
    Stream s{p, 4};
    b.jpeg = s.sized();
    if (kind == ContentKind::career_photo) {
        const std::size_t dxt = s.u32();
        b.dxt_header = s.take(16);
        b.dxt = s.take(dxt);
    }
    return b;
}

} // namespace skate3::assets
