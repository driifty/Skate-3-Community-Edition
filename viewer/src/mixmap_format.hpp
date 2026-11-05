// Bounds-checked reader for the retail MixMap (.mxb) graph format.
// Layout and bit fields follow the TU3 MixMap format reference; execution is in
// mixmap_runtime.hpp and remains a separate porting step.
#pragma once

#include <array>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace skate3::viewer::audio {

struct MixMapFormatError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct MixMapProduct {
    std::uint32_t input{};
    std::uint16_t swing{};
    std::vector<std::uint32_t> refs;
};

struct MixMapVariant {
    std::uint32_t mode{}, dist_sel{}, angle_sel{};
    std::array<std::uint32_t, 4> curves{};
    std::uint32_t doppler{};
    std::array<std::pair<std::uint32_t, std::uint32_t>, 4> ranges{};
};

struct MixMapLookup {
    std::uint32_t ctl{};
    std::vector<MixMapVariant> variants;
};

struct MixMapSum {
    std::uint32_t word0{};
    std::int32_t max{}, min{};
    std::vector<std::uint32_t> refs;
};

struct MixMapOutputWord {
    std::uint32_t id{}, special{};
    bool raw_angle{};
    std::int32_t offset{};
};

struct MixMapOutput {
    std::uint32_t word0{};
    std::int32_t base{};
    std::uint32_t dest{};
    std::vector<std::uint32_t> refs;
    std::uint32_t kind{};
    std::vector<MixMapOutputWord> outs;
};

struct MixMapEnvelope {
    std::uint32_t word0{}, kind{};
    bool gated{}, linear{}, retrigger{};
    std::uint16_t swing{};
    std::uint32_t trigger{};
    std::pair<std::uint32_t, std::uint32_t> attack{}, decay{}, release{};
    std::uint32_t hold{};
    std::int32_t sustain{};
    std::vector<std::uint32_t> refs;
};

struct MixMapSection {
    std::size_t slot{};
    std::vector<MixMapProduct> products;
    std::vector<MixMapLookup> lookups;
    std::vector<MixMapSum> sums;
    std::vector<MixMapOutput> outputs;
    std::vector<MixMapEnvelope> envelopes;
};

struct MixMapFile {
    std::uint32_t id{};
    std::vector<std::optional<MixMapSection>> slots;

    static MixMapFile parse(std::span<const std::uint8_t> bytes) {
        Reader r(bytes);
        MixMapFile out;
        out.id = r.u32(0);
        const auto count = r.u32(4);
        if (count > 64) throw MixMapFormatError("MixMap slot count exceeds 64");
        const auto table = r.u32(8);
        r.require(table, std::size_t(count) * 4);
        out.slots.reserve(count);
        for (std::uint32_t slot = 0; slot < count; ++slot) {
            const auto offset = r.i32(table + std::size_t(slot) * 4);
            if (offset < 0) out.slots.emplace_back(std::nullopt);
            else out.slots.emplace_back(parse_section(r, slot, static_cast<std::size_t>(offset)));
        }
        return out;
    }

private:
    class Reader {
        std::span<const std::uint8_t> bytes_;
    public:
        explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}

        void require(std::size_t at, std::size_t length) const {
            if (at > bytes_.size() || length > bytes_.size() - at)
                throw MixMapFormatError("truncated MixMap at offset " + std::to_string(at));
        }
        std::size_t remaining(std::size_t at) const {
            require(at, 0);
            return bytes_.size() - at;
        }
        std::size_t record_count(std::size_t at, std::int32_t count, std::size_t minimum_bytes) const {
            if (count <= 0) return 0;
            if (static_cast<std::size_t>(count) > remaining(at) / minimum_bytes)
                throw MixMapFormatError("MixMap record count exceeds remaining data");
            return static_cast<std::size_t>(count);
        }
        std::uint32_t u32(std::size_t at) const {
            require(at, 4);
            return (std::uint32_t(bytes_[at]) << 24) | (std::uint32_t(bytes_[at + 1]) << 16) |
                   (std::uint32_t(bytes_[at + 2]) << 8) | std::uint32_t(bytes_[at + 3]);
        }
        std::int32_t i32(std::size_t at) const { return static_cast<std::int32_t>(u32(at)); }
        std::vector<std::uint32_t> words(std::size_t at, std::size_t count) const {
            if (count > (std::numeric_limits<std::size_t>::max() - at) / 4)
                throw MixMapFormatError("MixMap word count overflow");
            require(at, count * 4);
            std::vector<std::uint32_t> out;
            out.reserve(count);
            for (std::size_t i = 0; i < count; ++i) out.push_back(u32(at + i * 4));
            return out;
        }
    };

    static std::int32_t s16(std::uint32_t v) {
        return static_cast<std::int16_t>(static_cast<std::uint16_t>(v));
    }

    static std::optional<std::size_t> relative_table(const Reader& r, std::size_t section, std::size_t field) {
        const auto offset = r.i32(section + field);
        if (offset < 0) return std::nullopt;
        if (std::size_t(offset) > std::numeric_limits<std::size_t>::max() - section)
            throw MixMapFormatError("MixMap relative offset overflow");
        return section + std::size_t(offset);
    }

    static MixMapSection parse_section(const Reader& r, std::size_t slot, std::size_t section) {
        MixMapSection out;
        out.slot = slot;
        const auto table = [&](std::size_t field) { return relative_table(r, section, field); };

        if (const auto t = table(4)) {
            r.require(*t, 16);
            std::size_t p = *t + 16;
            const auto count = r.record_count(p, r.i32(*t), 8);
            out.products.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                const auto w0 = r.u32(p), w1 = r.u32(p + 4);
                const auto n = (w1 >> 16) & 0x1F;
                out.products.push_back({w0, static_cast<std::uint16_t>(w1), r.words(p + 8, n)});
                p += (std::size_t(n) + 2) * 4;
            }
        }
        if (const auto t = table(8)) {
            r.require(*t, 16);
            std::size_t p = *t + 16;
            const auto count = r.u32(*t) & 0xFF;
            if (count > r.remaining(p) / 4) throw MixMapFormatError("MixMap lookup count exceeds remaining data");
            out.lookups.reserve(count);
            for (std::uint32_t i = 0; i < count; ++i) {
                const auto w0 = r.u32(p);
                const auto n = (w0 >> 24) & 0xF;
                if (!n) throw MixMapFormatError("MixMap lookup has no variants");
                MixMapLookup lookup;
                lookup.ctl = w0;
                lookup.variants.reserve(n);
                for (std::uint32_t j = 0; j < n; ++j) {
                    const auto q = p + 4 + std::size_t(j) * 24;
                    const auto r0 = r.u32(q), r1 = r.u32(q + 4);
                    MixMapVariant v;
                    v.mode = (r0 >> 24) & 0xF;
                    v.dist_sel = (r0 >> 12) & 0xF;
                    v.angle_sel = (r0 >> 8) & 0xF;
                    v.curves = {(r1 >> 28) & 0xF, (r1 >> 16) & 0xF, (r1 >> 24) & 0xF, (r1 >> 20) & 0xF};
                    v.doppler = r1 & 0xFFFF;
                    for (std::size_t d = 0; d < 4; ++d) {
                        const auto range = r.u32(q + 8 + d * 4);
                        v.ranges[d] = {range & 0x7FFF, (range >> 16) & 0x7FFF};
                    }
                    lookup.variants.push_back(v);
                }
                out.lookups.push_back(std::move(lookup));
                p += std::size_t(n) * 24 + 4;
            }
        }
        if (const auto t = table(12)) {
            r.require(*t, 16);
            std::size_t p = *t + 16;
            const auto count = r.record_count(p, r.i32(*t), 8);
            out.sums.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                const auto w0 = r.u32(p), w1 = r.u32(p + 4);
                const auto n = (w0 >> 16) & 0xFF;
                out.sums.push_back({w0, static_cast<std::int32_t>((w1 >> 16) & 0x7FFF), s16(w1), r.words(p + 8, n)});
                p += (std::size_t(n) + 2) * 4;
            }
        }
        const auto outputs = table(16), presets = table(20);
        if (outputs && presets) {
            r.require(*outputs, 16);
            std::size_t p = *outputs + 16, g = *presets;
            const auto count = r.record_count(p, r.i32(*outputs), 12);
            out.outputs.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                const auto w0 = r.u32(p), w1 = r.u32(p + 4), dest = r.u32(p + 8);
                const auto n = (w0 >> 16) & 0xFF;
                const auto head = r.u32(g);
                const auto out_count = head & 0x1F;
                MixMapOutput rec;
                rec.word0 = w0;
                rec.base = s16(w1 >> 16);
                rec.dest = dest;
                rec.refs = r.words(p + 12, n);
                rec.kind = (head >> 24) & 0xF;
                rec.outs.reserve(out_count);
                for (std::uint32_t j = 0; j < out_count; ++j) {
                    const auto d = r.u32(g + 4 + std::size_t(j) * 4);
                    rec.outs.push_back({(d >> 26) & 0x1F, (d >> 21) & 0x1F, (d & 0x80000000) != 0, s16(d)});
                }
                out.outputs.push_back(std::move(rec));
                g += (std::size_t(out_count) + 1) * 4;
                p += (std::size_t(n) + 3) * 4;
            }
        }
        if (const auto t = table(24)) {
            r.require(*t, 16);
            std::size_t p = *t + 16;
            const auto count = r.record_count(p, r.i32(*t), 24);
            out.envelopes.reserve(count);
            for (std::size_t i = 0; i < count; ++i) {
                const auto w = r.words(p, 6);
                const auto n = (w[1] >> 16) & 0xF;
                MixMapEnvelope rec;
                rec.word0 = w[0];
                rec.kind = (w[0] >> 24) & 0xF;
                rec.gated = (w[0] & 0x100) != 0;
                rec.linear = (w[0] & 0x200) != 0;
                rec.retrigger = (w[0] & 0x400) != 0;
                rec.swing = static_cast<std::uint16_t>(w[1]);
                rec.trigger = w[2];
                rec.attack = {w[3] & 0xFFF, (w[3] >> 12) & 0xF};
                rec.decay = {(w[4] >> 16) & 0xFFF, (w[4] >> 12) & 0xF};
                rec.hold = w[4] & 0xFFF;
                rec.release = {w[5] & 0xFFF, (w[5] >> 12) & 0xF};
                rec.sustain = static_cast<std::int32_t>(w[5]) >> 16;
                rec.refs = r.words(p + 24, n);
                out.envelopes.push_back(std::move(rec));
                p += (std::size_t(n) + 6) * 4;
            }
        }
        return out;
    }
};

} // namespace skate3::viewer::audio
