// SPDX-License-Identifier: GPL-3.0-only
// HOST mod (Graphics Overhaul's custom skies): OpenEXR's PIZ decompression (exr_piz.hpp).
//
// The format and its three stages are OpenEXR's (ImfPizCompressor, ImfHuf, ImfWav; Copyright (c) Contributors to the OpenEXR
// Project, BSD-3-Clause, docs/licenses/OpenEXR-BSD-3-Clause.txt). This is a reader written for this project after that format:
//   chunk = min, max (u16 each): the range of 16-bit values that occur in the chunk
//           a bitmap of the values that occur, bytes min >> 3 .. max >> 3 of an 8192-byte map (value v = bit v & 7 of byte v >> 3)
//           length (i32), then `length` bytes of Huffman-coded 16-bit words
//   1. Huffman: canonical codes, their lengths (0..58 bits) sent 6 bits each with zero runs; one extra symbol, the highest, is a
//      run-length code: the next 8 bits say how often the previous word repeats.
//   2. The words are a 2D wavelet transform (Haar-like, in place, one plane per channel word) of the pixels' ranks.
//   3. Each rank goes back to its value through the bitmap (the n-th value that occurs).
#include "skate3/assets/exr_piz.hpp"
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>

namespace skate3::assets {
namespace {

[[noreturn]] void bad(const char* what) { throw std::runtime_error(std::string("bad EXR PIZ data (") + what + ")"); }

constexpr int kDecodeBits = 14;                       // codes up to this long resolve with one table look-up
constexpr std::uint32_t kSymbols = (1u << 16) + 1;    // the 65536 word values and the run-length code
constexpr std::uint32_t kDecodeSize = 1u << kDecodeBits;

std::uint32_t u32le(const std::uint8_t* p) { return std::uint32_t{p[0]} | std::uint32_t{p[1]} << 8 | std::uint32_t{p[2]} << 16 | std::uint32_t{p[3]} << 24; }

struct Decode {
    std::uint32_t length = 0;          // a short code: its length in bits, and `symbol`
    std::uint32_t symbol = 0;
    std::vector<std::uint32_t> longer; // the symbols whose (longer) codes start with this entry's 14 bits
};

void huffman(std::span<const std::uint8_t> in, std::span<std::uint16_t> out) {
    if (in.size() < 20) {
        if (!out.empty()) bad("no Huffman data");
        return;
    }
    const std::uint32_t first = u32le(in.data()), last = u32le(in.data() + 4), bit_count = u32le(in.data() + 12);
    if (first >= kSymbols || last >= kSymbols) bad("symbol range");
    const std::uint8_t* p = in.data() + 20;
    const std::uint8_t* const end = in.data() + in.size();
    if ((std::uint64_t{bit_count} + 7) / 8 > static_cast<std::uint64_t>(end - p)) bad("bit count");

    // ---- the code lengths of symbols first..last: 6 bits each; 59..62 = a run of 2..5 zero lengths, 63 + 8 bits = a run of 6..261
    std::vector<std::uint64_t> code(kSymbols, 0);
    {
        std::uint64_t c = 0;
        int have = 0;
        const auto bits = [&](int n) {
            while (have < n) {
                if (p >= end) bad("code table");
                c = (c << 8) | *p++;
                have += 8;
            }
            have -= n;
            return (c >> have) & ((std::uint64_t{1} << n) - 1);
        };
        for (std::uint32_t s = first; s <= last; ++s) {
            const std::uint64_t length = code[s] = bits(6);
            std::uint32_t zeros = 0;
            if (length == 63) zeros = static_cast<std::uint32_t>(bits(8)) + 6;
            else if (length >= 59) zeros = static_cast<std::uint32_t>(length) - 59 + 2;
            if (zeros) {
                if (s + zeros > last + 1) bad("code table run");
                while (zeros--) code[s++] = 0;
                --s;
            }
        }
    }
    // ---- canonical codes from the lengths: shorter codes have the numerically higher values, equal lengths count up by symbol
    {
        std::uint64_t count[59]{};
        for (const std::uint64_t length : code) ++count[length];
        std::uint64_t c = 0;
        for (int i = 58; i > 0; --i) {
            const std::uint64_t next = (c + count[i]) >> 1;
            count[i] = c;
            c = next;
        }
        for (std::uint64_t& entry : code)
            if (const std::uint64_t length = entry; length > 0) entry = length | (count[length]++ << 6);
    }
    // ---- the look-up table over a code's first 14 bits
    std::vector<Decode> table(kDecodeSize);
    for (std::uint32_t s = first; s <= last; ++s) {
        const std::uint64_t bits = code[s] >> 6;
        const int length = static_cast<int>(code[s] & 63);
        if (bits >> length) bad("code value");
        if (length > kDecodeBits) {
            Decode& entry = table[static_cast<std::size_t>(bits >> (length - kDecodeBits))];
            if (entry.length) bad("code clash");
            entry.longer.push_back(s);
        } else if (length) {
            Decode* entry = &table[static_cast<std::size_t>(bits << (kDecodeBits - length))];
            for (std::uint64_t n = std::uint64_t{1} << (kDecodeBits - length); n > 0; --n, ++entry) {
                if (entry->length || !entry->longer.empty()) bad("code clash");
                entry->length = static_cast<std::uint32_t>(length);
                entry->symbol = s;
            }
        }
    }
    // ---- the words
    const std::uint8_t* const stop = p + (std::uint64_t{bit_count} + 7) / 8;
    std::uint64_t c = 0;
    int have = 0;
    std::size_t made = 0;
    const auto emit = [&](std::uint32_t symbol) {
        if (symbol == last) { // the run-length code: repeat the previous word
            if (have < 8) {
                c = (c << 8) | (p < end ? *p++ : std::uint8_t{0});
                have += 8;
            }
            have -= 8;
            std::size_t run = static_cast<std::size_t>((c >> have) & 0xff);
            if (made == 0) bad("run before the first word");
            if (made + run > out.size()) bad("too many words");
            const std::uint16_t word = out[made - 1];
            while (run--) out[made++] = word;
        } else {
            if (made >= out.size()) bad("too many words");
            out[made++] = static_cast<std::uint16_t>(symbol);
        }
    };
    while (p < stop) {
        c = (c << 8) | *p++;
        have += 8;
        while (have >= kDecodeBits) {
            const Decode& entry = table[static_cast<std::size_t>((c >> (have - kDecodeBits)) & (kDecodeSize - 1))];
            if (entry.length) {
                have -= static_cast<int>(entry.length);
                emit(entry.symbol);
                continue;
            }
            bool found = false;
            for (const std::uint32_t s : entry.longer) {
                const int length = static_cast<int>(code[s] & 63);
                while (have < length && p < stop) {
                    c = (c << 8) | *p++;
                    have += 8;
                }
                if (have >= length && (code[s] >> 6) == ((c >> (have - length)) & ((std::uint64_t{1} << length) - 1))) {
                    have -= length;
                    emit(s);
                    found = true;
                    break;
                }
            }
            if (!found) bad("unknown code");
        }
    }
    // what is left of the last byte (the bit count need not end on a byte)
    const int padding = static_cast<int>((8u - bit_count) & 7u);
    c >>= padding;
    have -= padding;
    while (have > 0) {
        const Decode& entry = table[static_cast<std::size_t>((c << (kDecodeBits - have)) & (kDecodeSize - 1))];
        if (!entry.length || static_cast<int>(entry.length) > have) bad("unknown code at the end");
        have -= static_cast<int>(entry.length);
        emit(entry.symbol);
    }
    if (made != out.size()) bad("too few words");
}

// One 2 x 1 step back: (low, high) -> the two values. The 14-bit form is exact for data below 1 << 14; the 16-bit form wraps.
inline void pair14(std::uint16_t low, std::uint16_t high, std::uint16_t& a, std::uint16_t& b) {
    const int h = static_cast<std::int16_t>(high);
    const int av = static_cast<std::int16_t>(low) + (h & 1) + (h >> 1);
    a = static_cast<std::uint16_t>(av);
    b = static_cast<std::uint16_t>(av - h);
}
inline void pair16(std::uint16_t low, std::uint16_t high, std::uint16_t& a, std::uint16_t& b) {
    const int m = low, d = high;
    const int bv = (m - (d >> 1)) & 0xffff;
    a = static_cast<std::uint16_t>((d + bv - 0x8000) & 0xffff);
    b = static_cast<std::uint16_t>(bv);
}
// The inverse wavelet transform of one plane: nx x ny words, `ox` apart along a line and `oy` apart between lines; `largest` is
// the largest value in the data (the number of distinct values less one).
void wavelet(std::uint16_t* in, std::ptrdiff_t nx, std::ptrdiff_t ox, std::ptrdiff_t ny, std::ptrdiff_t oy, std::uint16_t largest) {
    const bool small = largest < (1 << 14);
    const auto pair = [small](std::uint16_t low, std::uint16_t high, std::uint16_t& a, std::uint16_t& b) {
        if (small) pair14(low, high, a, b); else pair16(low, high, a, b);
    };
    const std::ptrdiff_t n = nx > ny ? ny : nx;
    std::ptrdiff_t p = 1;
    while (p <= n) p <<= 1;
    p >>= 1;
    std::ptrdiff_t p2 = p;
    p >>= 1;
    while (p >= 1) { // from the coarsest level down
        std::uint16_t* py = in;
        std::uint16_t* const ey = in + oy * (ny - p2);
        const std::ptrdiff_t oy1 = oy * p, oy2 = oy * p2, ox1 = ox * p, ox2 = ox * p2;
        std::uint16_t i00, i01, i10, i11;
        for (; py <= ey; py += oy2) {
            std::uint16_t* px = py;
            std::uint16_t* const ex = py + ox * (nx - p2);
            for (; px <= ex; px += ox2) { // a 2 x 2 block
                std::uint16_t* const p01 = px + ox1;
                std::uint16_t* const p10 = px + oy1;
                std::uint16_t* const p11 = p10 + ox1;
                pair(*px, *p10, i00, i10);
                pair(*p01, *p11, i01, i11);
                pair(i00, i01, *px, *p01);
                pair(i10, i11, *p10, *p11);
            }
            if (nx & p) { // the odd column: one pair down
                std::uint16_t* const p10 = px + oy1;
                pair(*px, *p10, i00, *p10);
                *px = i00;
            }
        }
        if (ny & p) { // the odd line: pairs across
            std::uint16_t* px = py;
            std::uint16_t* const ex = py + ox * (nx - p2);
            for (; px <= ex; px += ox2) {
                std::uint16_t* const p01 = px + ox1;
                pair(*px, *p01, i00, *p01);
                *px = i00;
            }
        }
        p2 = p;
        p >>= 1;
    }
}

} // namespace

void exr_huffman_decode(std::span<const std::uint8_t> in, std::span<std::uint16_t> out) { huffman(in, out); }

std::vector<std::uint8_t> exr_piz_decompress(std::span<const std::uint8_t> chunk, std::span<const int> words, std::uint32_t width,
                                             std::uint32_t lines) {
    std::size_t total = 0;
    for (const int w : words) {
        if (w != 1 && w != 2) bad("channel size");
        total += static_cast<std::size_t>(w) * width * lines;
    }
    std::vector<std::uint16_t> data(total);
    if (chunk.size() < 4) bad("header");
    const std::uint32_t low = std::uint32_t{chunk[0]} | std::uint32_t{chunk[1]} << 8, high = std::uint32_t{chunk[2]} | std::uint32_t{chunk[3]} << 8;
    std::size_t at = 4;
    constexpr std::uint32_t kBitmapBytes = 8192;
    if (high >= kBitmapBytes) bad("value range");
    std::vector<std::uint8_t> bitmap(kBitmapBytes, 0);
    if (low <= high) {
        const std::size_t n = high - low + 1;
        if (at + n > chunk.size()) bad("value map");
        std::memcpy(bitmap.data() + low, chunk.data() + at, n);
        at += n;
    }
    // rank -> value: the values that occur, in order (0 always counts)
    std::vector<std::uint16_t> value(1u << 16, 0);
    std::uint32_t ranks = 0;
    for (std::uint32_t v = 0; v < (1u << 16); ++v)
        if (v == 0 || (bitmap[v >> 3] & (1u << (v & 7)))) value[ranks++] = static_cast<std::uint16_t>(v);
    if (at + 4 > chunk.size()) bad("length");
    const std::uint32_t length = u32le(chunk.data() + at);
    at += 4;
    if (length > chunk.size() - at) bad("length");
    huffman(chunk.subspan(at, length), data);

    std::size_t start = 0;
    for (const int w : words) {
        for (int k = 0; k < w; ++k)
            wavelet(data.data() + start + static_cast<std::size_t>(k), static_cast<std::ptrdiff_t>(width), w, static_cast<std::ptrdiff_t>(lines),
                    static_cast<std::ptrdiff_t>(width) * w, static_cast<std::uint16_t>(ranks - 1));
        start += static_cast<std::size_t>(w) * width * lines;
    }
    for (std::uint16_t& v : data) v = value[v];

    // channel planes -> lines (each line: channel after channel), little-endian words
    std::vector<std::uint8_t> out(total * 2);
    std::vector<std::size_t> next(words.size());
    start = 0;
    for (std::size_t c = 0; c < words.size(); ++c) { next[c] = start; start += static_cast<std::size_t>(words[c]) * width * lines; }
    std::size_t o = 0;
    for (std::uint32_t line = 0; line < lines; ++line)
        for (std::size_t c = 0; c < words.size(); ++c) {
            const std::size_t n = static_cast<std::size_t>(words[c]) * width;
            for (std::size_t i = 0; i < n; ++i) {
                const std::uint16_t v = data[next[c] + i];
                out[o++] = static_cast<std::uint8_t>(v & 0xff);
                out[o++] = static_cast<std::uint8_t>(v >> 8);
            }
            next[c] += n;
        }
    return out;
}

} // namespace skate3::assets
