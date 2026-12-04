// SPDX-License-Identifier: GPL-3.0-only
// HOST mod (Graphics Overhaul's custom skies): OpenEXR's DWAA / DWAB decompression (exr_dwa.hpp).
//
// The format is OpenEXR's (ImfDwaCompressor, contributed by DreamWorks Animation; Copyright (c) Contributors to the OpenEXR
// Project, BSD-3-Clause, docs/licenses/OpenEXR-BSD-3-Clause.txt). This is a reader written for this project after that format:
//   chunk = 11 little-endian u64: version (2), the UNKNOWN part's raw and packed size, the AC part's packed size, the DC part's
//           packed size, the RLE part's packed / run-length / raw size, the AC and DC value counts, the AC compression (0
//           Huffman, as PIZ's, 1 zlib)
//           u16 rule bytes (these two included), then the rules: suffix \0, flags (CSC index + 1 << 4 | scheme << 2 | any case),
//           pixel type
//           the parts, in order: UNKNOWN (zlib), AC, DC (zlib after the ZIP codec's byte split + delta), RLE (zlib, then EXR run
//           lengths)
//   A channel takes the scheme of the rule its name's last part (after the last '.') and type match: LOSSY_DCT (R G B / Y, HALF or
//   FLOAT), RLE (alpha) or else UNKNOWN (kept as is). The R G B of one layer go together, through a YCbCr (Rec. 709) transform.
//   UNKNOWN and RLE data are channel after channel (RLE: each byte of a sample in its own plane).
//   LOSSY_DCT: 8 x 8 blocks of a perceptual curve's half values: per block and component one DC value (one plane per component)
//   and the AC values in zig-zag order (a run of zeros as 0xff nn, the block's end as 0xff00); an inverse DCT, the inverse colour
//   transform, rounding to half, then the curve back to linear (x ^ 2.2 up to 1, e ^ (2.2 (x - 1)) above).
#include "skate3/assets/exr_dwa.hpp"
#include "skate3/assets/exr_piz.hpp"
#include "skate3/assets/zlib_inflate.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>

namespace skate3::assets {
namespace {

[[noreturn]] void bad(const std::string& what) { throw std::runtime_error("bad EXR DWA data (" + what + ")"); }

std::uint64_t u64le(const std::uint8_t* p) {
    std::uint64_t v = 0;
    for (int i = 7; i >= 0; --i) v = v << 8 | p[i];
    return v;
}

float half_float(std::uint16_t h) {
    const std::uint32_t sign = std::uint32_t{h & 0x8000u} << 16;
    const std::uint32_t exponent = (h >> 10) & 0x1fu;
    std::uint32_t mantissa = h & 0x3ffu;
    std::uint32_t bits = sign;
    if (exponent == 0) {
        if (mantissa != 0) { // subnormal: normalise
            std::uint32_t e = 113;
            while (!(mantissa & 0x400u)) { mantissa <<= 1; --e; }
            bits |= e << 23 | (mantissa & 0x3ffu) << 13;
        }
    } else if (exponent == 31) bits |= 0x7f800000u | mantissa << 13;
    else bits |= (exponent + 112) << 23 | mantissa << 13;
    return std::bit_cast<float>(bits);
}

// float -> half, rounding to nearest even (as OpenEXR's half does).
std::uint16_t float_half(float f) {
    const std::uint32_t x = std::bit_cast<std::uint32_t>(f);
    const std::uint32_t sign = (x >> 16) & 0x8000u, mag = x & 0x7fffffffu;
    if (mag >= 0x7f800000u) return static_cast<std::uint16_t>(sign | 0x7c00u | (mag > 0x7f800000u ? 0x200u : 0u)); // inf / NaN
    if (mag >= 0x477ff000u) return static_cast<std::uint16_t>(sign | 0x7c00u);                                      // >= 65520
    if (mag < 0x38800000u) {                                                                                         // < 2^-14
        if (mag < 0x33000000u) return static_cast<std::uint16_t>(sign);                                              // < 2^-25
        const std::uint32_t shift = 126 - (mag >> 23), m = (mag & 0x7fffffu) | 0x800000u;
        std::uint32_t h = m >> shift;
        const std::uint32_t rest = m & ((1u << shift) - 1), halfway = 1u << (shift - 1);
        if (rest > halfway || (rest == halfway && (h & 1u))) ++h;
        return static_cast<std::uint16_t>(sign | h);
    }
    std::uint32_t h = (mag >> 13) - (112u << 10);
    const std::uint32_t rest = mag & 0x1fffu;
    if (rest > 0x1000u || (rest == 0x1000u && (h & 1u))) ++h;
    return static_cast<std::uint16_t>(sign | h);
}

// The perceptual curve's half values -> linear half values (OpenEXR's dwaCompressorToLinear; infinities and NaNs -> 0).
const std::array<std::uint16_t, 65536>& to_linear() {
    static const std::array<std::uint16_t, 65536> table = [] {
        std::array<std::uint16_t, 65536> t{};
        const float log_base = static_cast<float>(std::pow(2.7182818, 2.2));
        for (std::uint32_t i = 1; i < 65536; ++i) {
            if ((i & 0x7c00u) == 0x7c00u) continue;
            const float h = half_float(static_cast<std::uint16_t>(i));
            const float sign = h < 0 ? -1.f : 1.f, z = std::fabs(h);
            t[i] = float_half(z <= 1.f ? sign * std::pow(z, 2.2f) : sign * std::pow(log_base, z - 1.f));
        }
        return t;
    }();
    return table;
}

// The zig-zag index of each position of an 8 x 8 block (row by row).
constexpr std::array<std::uint8_t, 64> kZigZag = {0,  1,  5,  6,  14, 15, 27, 28, 2,  4,  7,  13, 16, 26, 29, 42,
                                                  3,  8,  12, 17, 25, 30, 41, 43, 9,  11, 18, 24, 31, 40, 44, 53,
                                                  10, 19, 23, 32, 39, 45, 52, 54, 20, 22, 33, 38, 46, 51, 55, 60,
                                                  21, 34, 37, 47, 50, 56, 59, 61, 35, 36, 48, 49, 57, 58, 62, 63};

// OpenEXR's inverse 8 x 8 DCT (rows, then columns), its constants and order of operations.
void inverse_dct(float* data) {
    const float a = .5f * std::cos(3.14159f / 4.0f), b = .5f * std::cos(3.14159f / 16.0f), c = .5f * std::cos(3.14159f / 8.0f),
                d = .5f * std::cos(3.f * 3.14159f / 16.0f), e = .5f * std::cos(5.f * 3.14159f / 16.0f),
                f = .5f * std::cos(3.f * 3.14159f / 8.0f), g = .5f * std::cos(7.f * 3.14159f / 16.0f);
    float alpha[4], beta[4], theta[4], gamma[4];
    for (int row = 0; row < 8; ++row) {
        float* r = data + row * 8;
        alpha[0] = c * r[2];
        alpha[1] = f * r[2];
        alpha[2] = c * r[6];
        alpha[3] = f * r[6];
        beta[0] = b * r[1] + d * r[3] + e * r[5] + g * r[7];
        beta[1] = d * r[1] - g * r[3] - b * r[5] - e * r[7];
        beta[2] = e * r[1] - b * r[3] + g * r[5] + d * r[7];
        beta[3] = g * r[1] - e * r[3] + d * r[5] - b * r[7];
        theta[0] = a * (r[0] + r[4]);
        theta[3] = a * (r[0] - r[4]);
        theta[1] = alpha[0] + alpha[3];
        theta[2] = alpha[1] - alpha[2];
        gamma[0] = theta[0] + theta[1];
        gamma[1] = theta[3] + theta[2];
        gamma[2] = theta[3] - theta[2];
        gamma[3] = theta[0] - theta[1];
        r[0] = gamma[0] + beta[0];
        r[1] = gamma[1] + beta[1];
        r[2] = gamma[2] + beta[2];
        r[3] = gamma[3] + beta[3];
        r[4] = gamma[3] - beta[3];
        r[5] = gamma[2] - beta[2];
        r[6] = gamma[1] - beta[1];
        r[7] = gamma[0] - beta[0];
    }
    for (int col = 0; col < 8; ++col) {
        alpha[0] = c * data[16 + col];
        alpha[1] = f * data[16 + col];
        alpha[2] = c * data[48 + col];
        alpha[3] = f * data[48 + col];
        beta[0] = b * data[8 + col] + d * data[24 + col] + e * data[40 + col] + g * data[56 + col];
        beta[1] = d * data[8 + col] - g * data[24 + col] - b * data[40 + col] - e * data[56 + col];
        beta[2] = e * data[8 + col] - b * data[24 + col] + g * data[40 + col] + d * data[56 + col];
        beta[3] = g * data[8 + col] - e * data[24 + col] + d * data[40 + col] - b * data[56 + col];
        theta[0] = a * (data[col] + data[32 + col]);
        theta[3] = a * (data[col] - data[32 + col]);
        theta[1] = alpha[0] + alpha[3];
        theta[2] = alpha[1] - alpha[2];
        gamma[0] = theta[0] + theta[1];
        gamma[1] = theta[3] + theta[2];
        gamma[2] = theta[3] - theta[2];
        gamma[3] = theta[0] - theta[1];
        data[col] = gamma[0] + beta[0];
        data[8 + col] = gamma[1] + beta[1];
        data[16 + col] = gamma[2] + beta[2];
        data[24 + col] = gamma[3] + beta[3];
        data[32 + col] = gamma[3] - beta[3];
        data[40 + col] = gamma[2] - beta[2];
        data[48 + col] = gamma[1] - beta[1];
        data[56 + col] = gamma[0] - beta[0];
    }
}

// One LOSSY_DCT decoder: `comps` planes (3: R G B of a CSC set, else one channel), each `width` x `lines` linear half values.
// The AC cursor runs on through every decoder; the DC values are one plane per component from `dc`.
void lossy_dct(std::vector<std::uint16_t>* const* out, int comps, std::uint32_t width, std::uint32_t lines, const std::uint16_t*& ac,
               const std::uint16_t* ac_end, const std::uint16_t*& dc, const std::uint16_t* dc_end) {
    const std::uint32_t across = (width + 7) / 8, down = (lines + 7) / 8;
    const std::size_t blocks = std::size_t{across} * down;
    if (static_cast<std::size_t>(dc_end - dc) < blocks * static_cast<std::size_t>(comps)) bad("too few DC values");
    const auto& linear = to_linear();
    for (int c = 0; c < comps; ++c) out[c]->assign(std::size_t{width} * lines, 0);
    float block[3][64];
    std::uint16_t zig[64];
    for (std::uint32_t by = 0; by < down; ++by)
        for (std::uint32_t bx = 0; bx < across; ++bx) {
            const std::size_t index = std::size_t{by} * across + bx;
            for (int c = 0; c < comps; ++c) {
                std::fill(std::begin(zig), std::end(zig), std::uint16_t{0});
                zig[0] = dc[static_cast<std::size_t>(c) * blocks + index];
                int last = 0;
                for (int k = 1; k < 64;) {
                    if (ac >= ac_end) bad("too few AC values");
                    const std::uint16_t v = *ac++;
                    if (v == 0xff00u) k = 64;                       // the block's end
                    else if ((v >> 8) == 0xffu) k += v & 0xffu;     // a run of zeros
                    else { last = k; zig[k++] = v; }
                }
                if (last == 0) std::fill(std::begin(block[c]), std::end(block[c]), half_float(zig[0]) * 3.535536e-01f * 3.535536e-01f);
                else {
                    for (int p = 0; p < 64; ++p) block[c][p] = half_float(zig[kZigZag[static_cast<std::size_t>(p)]]);
                    inverse_dct(block[c]);
                }
            }
            if (comps == 3)
                for (int p = 0; p < 64; ++p) { // YCbCr -> RGB (Rec. 709)
                    const float y = block[0][p], cb = block[1][p], cr = block[2][p];
                    block[0][p] = y + 1.5747f * cr;
                    block[1][p] = y - 0.1873f * cb - 0.4682f * cr;
                    block[2][p] = y + 1.8556f * cb;
                }
            const std::uint32_t rows = std::min(8u, lines - by * 8), cols = std::min(8u, width - bx * 8);
            for (int c = 0; c < comps; ++c)
                for (std::uint32_t r = 0; r < rows; ++r) {
                    std::uint16_t* dst = out[c]->data() + std::size_t{by * 8 + r} * width + bx * 8;
                    for (std::uint32_t x = 0; x < cols; ++x) dst[x] = linear[float_half(block[c][r * 8 + x])];
                }
        }
    dc += blocks * static_cast<std::size_t>(comps);
}

struct Rule {
    std::string suffix;
    int csc = -1, scheme = 0, type = 1;
    bool any_case = false;
};
enum Scheme { kUnknown = 0, kLossyDct = 1, kRle = 2 };

std::string lower(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

} // namespace

std::vector<std::uint8_t> exr_dwa_decompress(std::span<const std::uint8_t> chunk, std::span<const ExrDwaChannel> channels,
                                             std::uint32_t width, std::uint32_t lines) {
    enum { kVersion, kUnknownRaw, kUnknownPacked, kAcPacked, kDcPacked, kRlePacked, kRleRuns, kRleRaw, kAcCount, kDcCount, kAcCompression };
    if (chunk.size() < 90) bad("header");
    std::uint64_t size[11];
    for (int i = 0; i < 11; ++i) size[i] = u64le(chunk.data() + 8 * i);
    if (size[kVersion] != 2) bad("version " + std::to_string(size[kVersion]) + "; only version 2 is read");
    std::size_t at = 88;
    const std::size_t rule_bytes = std::size_t{chunk[at]} | std::size_t{chunk[at + 1]} << 8;
    if (rule_bytes < 2 || rule_bytes > chunk.size() - at) bad("rules");
    std::vector<Rule> rules;
    for (std::size_t p = at + 2, end = at + rule_bytes; p < end;) {
        Rule r;
        while (p < end && chunk[p] != 0) r.suffix += static_cast<char>(chunk[p++]);
        if (end - p < 3 || r.suffix.size() > 128) bad("rules");
        ++p;
        const std::uint8_t flags = chunk[p++];
        r.type = chunk[p++];
        r.csc = (flags >> 4) - 1;
        r.scheme = (flags >> 2) & 3;
        r.any_case = (flags & 1) != 0;
        if (r.scheme > kRle || r.csc > 2 || r.type > 2) bad("rule");
        if (r.any_case) r.suffix = lower(r.suffix);
        rules.push_back(std::move(r));
    }
    at += rule_bytes;
    std::span<const std::uint8_t> part[4]; // UNKNOWN, AC, DC, RLE
    for (int i = 0; i < 4; ++i) {
        const std::uint64_t n = size[i == 0 ? kUnknownPacked : i == 1 ? kAcPacked : i == 2 ? kDcPacked : kRlePacked];
        if (n > chunk.size() - at) bad("part sizes");
        part[i] = chunk.subspan(at, static_cast<std::size_t>(n));
        at += static_cast<std::size_t>(n);
    }

    // ---- each channel's scheme; R G B (CSC index 0 1 2) of one layer (the name before its last '.') make a CSC set
    const std::size_t n = channels.size();
    const std::size_t samples = std::size_t{width} * lines;
    std::vector<int> scheme(n, kUnknown);
    std::vector<std::size_t> bytes(n);
    struct Set { int index[3] = {-1, -1, -1}; };
    std::map<std::string, Set> sets;
    for (std::size_t k = 0; k < n; ++k) {
        const std::string name(channels[k].name);
        if (channels[k].type < 0 || channels[k].type > 2) bad("channel type");
        bytes[k] = channels[k].type == 1 ? 2u : 4u;
        const auto dot = name.find_last_of('.');
        const std::string suffix = dot == std::string::npos ? name : name.substr(dot + 1), prefix = dot == std::string::npos ? std::string() : name.substr(0, dot);
        for (const Rule& r : rules) {
            if (r.type != channels[k].type || (r.any_case ? lower(suffix) : suffix) != r.suffix) continue;
            scheme[k] = r.scheme;
            if (r.csc >= 0) sets[prefix].index[r.csc] = static_cast<int>(k);
        }
    }
    std::size_t unknown_need = 0, rle_need = 0;
    for (std::size_t k = 0; k < n; ++k) {
        if (scheme[k] == kUnknown) unknown_need += samples * bytes[k];
        if (scheme[k] == kRle) rle_need += samples * bytes[k];
        if (scheme[k] == kLossyDct && channels[k].type == 0) bad("a UINT channel can't be lossy");
    }

    // ---- the parts
    std::vector<std::uint8_t> unknown, rle;
    if (unknown_need) {
        if (size[kUnknownRaw] != unknown_need) bad("unknown size");
        unknown = zlib_decompress(part[0], unknown_need);
        if (unknown.size() != unknown_need) bad("unknown data");
    }
    if (rle_need) {
        if (size[kRleRaw] != rle_need || size[kRleRuns] > (std::uint64_t{1} << 31)) bad("RLE size");
        const std::vector<std::uint8_t> runs = zlib_decompress(part[3], static_cast<std::size_t>(size[kRleRuns]));
        rle.reserve(rle_need);
        for (std::size_t i = 0; i < runs.size();) {
            const int count = static_cast<std::int8_t>(runs[i++]);
            if (count < 0) {
                if (runs.size() - i < static_cast<std::size_t>(-count) || rle.size() + static_cast<std::size_t>(-count) > rle_need) bad("RLE data");
                rle.insert(rle.end(), runs.begin() + static_cast<std::ptrdiff_t>(i), runs.begin() + static_cast<std::ptrdiff_t>(i) - count);
                i += static_cast<std::size_t>(-count);
            } else {
                if (i >= runs.size() || rle.size() + static_cast<std::size_t>(count) + 1 > rle_need) bad("RLE data");
                rle.insert(rle.end(), static_cast<std::size_t>(count) + 1, runs[i++]);
            }
        }
        if (rle.size() != rle_need) bad("RLE data");
    }
    // at most 64 values (63 AC and the block's end) per padded 8 x 8 block of each channel
    const std::uint64_t value_limit = std::uint64_t{(width + 7) / 8} * ((lines + 7) / 8) * 64 * n;
    if (size[kAcCount] > value_limit || size[kDcCount] > value_limit) bad("value counts");
    std::vector<std::uint16_t> ac(static_cast<std::size_t>(size[kAcCount])), dc(static_cast<std::size_t>(size[kDcCount]));
    if (!ac.empty()) {
        if (size[kAcCompression] == 0) {
            try { exr_huffman_decode(part[1], ac); } catch (const std::exception& e) { bad(std::string("AC: ") + e.what()); }
        } else if (size[kAcCompression] == 1) {
            const auto raw = zlib_decompress(part[1], ac.size() * 2);
            if (raw.size() != ac.size() * 2) bad("AC data");
            for (std::size_t i = 0; i < ac.size(); ++i) ac[i] = static_cast<std::uint16_t>(raw[2 * i] | raw[2 * i + 1] << 8);
        } else bad("AC compression");
    }
    if (!dc.empty()) { // the ZIP codec's way: zlib, then the delta, then the two byte halves interleaved
        std::vector<std::uint8_t> tmp = zlib_decompress(part[2], dc.size() * 2);
        if (tmp.size() != dc.size() * 2) bad("DC data");
        for (std::size_t i = 1; i < tmp.size(); ++i) tmp[i] = static_cast<std::uint8_t>(tmp[i - 1] + tmp[i] - 128);
        const std::size_t half = (tmp.size() + 1) / 2;
        for (std::size_t i = 0; i < dc.size(); ++i) {
            const std::size_t lo = 2 * i, hi = 2 * i + 1;
            dc[i] = static_cast<std::uint16_t>(tmp[lo / 2 + (lo & 1 ? half : 0)] | tmp[hi / 2 + (hi & 1 ? half : 0)] << 8);
        }
    }

    // ---- LOSSY_DCT: the CSC sets (in layer-name order), then each other lossy channel
    std::vector<std::vector<std::uint16_t>> planes(n);
    std::vector<bool> done(n, false);
    const std::uint16_t* ac_at = ac.data();
    const std::uint16_t* dc_at = dc.data();
    for (const auto& [prefix, set] : sets) {
        if (set.index[0] < 0 || set.index[1] < 0 || set.index[2] < 0) continue;
        std::vector<std::uint16_t>* out[3];
        for (int c = 0; c < 3; ++c) {
            const auto k = static_cast<std::size_t>(set.index[c]);
            if (scheme[k] != kLossyDct || done[k]) bad("colour set");
            out[c] = &planes[k];
            done[k] = true;
        }
        lossy_dct(out, 3, width, lines, ac_at, ac.data() + ac.size(), dc_at, dc.data() + dc.size());
    }
    for (std::size_t k = 0; k < n; ++k) {
        if (scheme[k] != kLossyDct || done[k]) continue;
        std::vector<std::uint16_t>* out[1] = {&planes[k]};
        lossy_dct(out, 1, width, lines, ac_at, ac.data() + ac.size(), dc_at, dc.data() + dc.size());
    }

    // ---- line by line, channel after channel
    std::vector<std::size_t> unknown_at(n), rle_at(n);
    for (std::size_t k = 0, u = 0, r = 0; k < n; ++k) {
        unknown_at[k] = u;
        rle_at[k] = r;
        if (scheme[k] == kUnknown) u += samples * bytes[k];
        if (scheme[k] == kRle) r += samples * bytes[k];
    }
    std::size_t line_bytes = 0;
    for (const std::size_t b : bytes) line_bytes += b * width;
    std::vector<std::uint8_t> out(line_bytes * lines);
    std::uint8_t* o = out.data();
    for (std::uint32_t line = 0; line < lines; ++line)
        for (std::size_t k = 0; k < n; ++k) {
            const std::size_t row = std::size_t{line} * width;
            if (scheme[k] == kLossyDct) {
                const std::uint16_t* src = planes[k].data() + row;
                for (std::uint32_t x = 0; x < width; ++x) {
                    if (bytes[k] == 2) { *o++ = static_cast<std::uint8_t>(src[x] & 0xff); *o++ = static_cast<std::uint8_t>(src[x] >> 8); }
                    else {
                        const std::uint32_t v = std::bit_cast<std::uint32_t>(half_float(src[x]));
                        for (int s = 0; s < 32; s += 8) *o++ = static_cast<std::uint8_t>(v >> s);
                    }
                }
            } else if (scheme[k] == kUnknown) {
                std::memcpy(o, unknown.data() + unknown_at[k] + row * bytes[k], width * bytes[k]);
                o += width * bytes[k];
            } else
                for (std::uint32_t x = 0; x < width; ++x)
                    for (std::size_t b = 0; b < bytes[k]; ++b) *o++ = rle[rle_at[k] + b * samples + row + x];
        }
    return out;
}

} // namespace skate3::assets
