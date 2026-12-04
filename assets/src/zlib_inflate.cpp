#include "skate3/assets/zlib_inflate.hpp"
#include <array>
#include <cstring>
#include <stdexcept>
#include <string>

namespace skate3::assets {
namespace {
[[noreturn]] void fail(const char* what) { throw std::runtime_error(std::string("zlib: ") + what); }

constexpr unsigned kFastBits = 10;
constexpr unsigned kMaxBits = 15;

// Canonical Huffman decoder: direct table for codes up to kFastBits, counts/symbols for longer ones.
struct Huffman {
    std::array<std::uint16_t, kMaxBits + 1> count{};
    std::array<std::uint16_t, 288> symbol{};
    std::array<std::uint32_t, 1u << kFastBits> fast{}; // (symbol << 4) | length, 0 = use slow path

    // Returns false for oversubscribed or incomplete codes. If requested, a lone 1-bit code and an empty code are allowed (zlib's
    // inflate_table): a dynamic block of literals only has no distance codes at all; decoding a symbol of an empty code fails.
    bool build(const std::uint8_t* lengths, unsigned n, bool allow_single) {
        count.fill(0);
        fast.fill(0);
        for (unsigned i = 0; i < n; ++i) ++count[lengths[i]];
        count[0] = 0;
        int left = 1;
        for (unsigned len = 1; len <= kMaxBits; ++len) {
            left = (left << 1) - count[len];
            if (left < 0) return false;
        }
        if (left > 0) {
            unsigned used = 0;
            for (unsigned len = 1; len <= kMaxBits; ++len) used += count[len];
            if (!(allow_single && (used == 0 || (used == 1 && count[1] == 1)))) return false;
        }
        std::array<std::uint16_t, kMaxBits + 2> offs{};
        std::array<std::uint32_t, kMaxBits + 2> next{};
        std::uint32_t code = 0;
        for (unsigned len = 1; len <= kMaxBits; ++len) {
            offs[len + 1] = static_cast<std::uint16_t>(offs[len] + count[len]);
            code = (code + count[len - 1]) << 1;
            next[len] = code;
        }
        for (unsigned i = 0; i < n; ++i) {
            const unsigned len = lengths[i];
            if (!len) continue;
            symbol[offs[len]++] = static_cast<std::uint16_t>(i);
            const std::uint32_t c = next[len]++;
            std::uint32_t rev = 0;
            for (unsigned b = 0; b < len; ++b) rev |= ((c >> b) & 1u) << (len - 1 - b);
            if (len <= kFastBits)
                for (std::uint32_t at = rev; at < fast.size(); at += 1u << len) fast[at] = (std::uint32_t{i} << 4) | len;
        }
        return true;
    }
};

struct Bits {
    const std::uint8_t* p;
    const std::uint8_t* end;
    std::uint64_t buf = 0;
    unsigned n = 0;

    void refill() {
        if (end - p >= 8) {
            std::uint64_t v;
            std::memcpy(&v, p, 8); // little-endian host
            buf |= v << n;
            p += (63 - n) >> 3;
            n |= 56;
        } else {
            while (n <= 56 && p < end) buf |= std::uint64_t{*p++} << n, n += 8;
        }
    }
    void drop(unsigned k) {
        if (k > n) fail("truncated input");
        buf >>= k;
        n -= k;
    }
    std::uint32_t take(unsigned k) {
        if (k > n) refill();
        const auto r = static_cast<std::uint32_t>(buf & ((std::uint64_t{1} << k) - 1));
        drop(k);
        return r;
    }
    // Canonical decode for codes longer than the fast table.
    unsigned decode_slow(const Huffman& h) {
        int code = 0, first = 0, index = 0;
        for (unsigned len = 1; len <= kMaxBits; ++len) {
            code |= static_cast<int>((buf >> (len - 1)) & 1u);
            const int cnt = h.count[len];
            if (code - cnt < first) {
                drop(len);
                return h.symbol[static_cast<std::size_t>(index + (code - first))];
            }
            index += cnt, first += cnt, first <<= 1, code <<= 1;
        }
        fail("invalid Huffman code");
    }
    unsigned decode(const Huffman& h) {
        const std::uint32_t e = h.fast[buf & ((1u << kFastBits) - 1)];
        if (!e) return decode_slow(h);
        drop(e & 15);
        return e >> 4;
    }
    // Discards partial-byte bits and returns unread whole bytes to the input.
    void align_and_rewind() {
        p -= n >> 3;
        buf = 0, n = 0;
    }
};

constexpr std::array<std::uint16_t, 29> kLenBase{3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                                 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::array<std::uint8_t, 29> kLenExtra{0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr std::array<std::uint16_t, 30> kDistBase{1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769,
                                                  1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr std::array<std::uint8_t, 30> kDistExtra{0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
constexpr std::array<std::uint8_t, 19> kClOrder{16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

void read_dynamic_tables(Bits& in, Huffman& lit, Huffman& dist) {
    const unsigned nlit = in.take(5) + 257, ndist = in.take(5) + 1, ncl = in.take(4) + 4;
    if (nlit > 286 || ndist > 30) fail("too many length or distance codes");
    std::array<std::uint8_t, 19> cl{};
    for (unsigned i = 0; i < ncl; ++i) cl[kClOrder[i]] = static_cast<std::uint8_t>(in.take(3));
    Huffman clh;
    if (!clh.build(cl.data(), 19, false)) fail("invalid code length code");
    std::array<std::uint8_t, 286 + 30> lens{};
    const unsigned total = nlit + ndist;
    for (unsigned i = 0; i < total;) {
        in.refill();
        const unsigned sym = in.decode(clh);
        if (sym < 16) {
            lens[i++] = static_cast<std::uint8_t>(sym);
            continue;
        }
        unsigned rep, val = 0;
        if (sym == 16) {
            if (i == 0) fail("repeat with no previous length");
            val = lens[i - 1];
            rep = 3 + in.take(2);
        } else if (sym == 17) {
            rep = 3 + in.take(3);
        } else {
            rep = 11 + in.take(7);
        }
        if (i + rep > total) fail("code length repeat overflows");
        while (rep--) lens[i++] = static_cast<std::uint8_t>(val);
    }
    if (lens[256] == 0) fail("missing end-of-block code");
    if (!lit.build(lens.data(), nlit, true)) fail("invalid literal/length code");
    if (!dist.build(lens.data() + nlit, ndist, true)) fail("invalid distance code");
}

void inflate_block(Bits& in, const Huffman& lit, const Huffman& dist, std::uint8_t* out, std::size_t& op, std::size_t cap) {
    for (;;) {
        in.refill();
        const unsigned sym = in.decode(lit);
        if (sym < 256) {
            if (op == cap) fail("output exceeds expected size");
            out[op++] = static_cast<std::uint8_t>(sym);
            continue;
        }
        if (sym == 256) return;
        if (sym > 285) fail("invalid length symbol");
        const unsigned li = sym - 257;
        const std::size_t len = kLenBase[li] + in.take(kLenExtra[li]);
        const unsigned ds = in.decode(dist);
        if (ds > 29) fail("invalid distance symbol");
        const std::size_t d = kDistBase[ds] + in.take(kDistExtra[ds]);
        if (d > op) fail("distance too far back");
        if (len > cap - op) fail("output exceeds expected size");
        std::uint8_t* dst = out + op;
        const std::uint8_t* src = dst - d;
        if (d >= 8 && cap - op >= len + 8) {
            for (std::size_t k = 0; k < len; k += 8) std::memcpy(dst + k, src + k, 8); // may overshoot; rewritten later
        } else {
            for (std::size_t k = 0; k < len; ++k) dst[k] = src[k];
        }
        op += len;
    }
}
} // namespace

std::uint32_t adler32(std::span<const std::uint8_t> bytes) {
    std::uint32_t a = 1, b = 0;
    const std::uint8_t* p = bytes.data();
    std::size_t left = bytes.size();
    while (left) {
        const std::size_t n = left < 5552 ? left : 5552; // longest run before 32-bit overflow
        for (std::size_t i = 0; i < n; ++i) a += p[i], b += a;
        a %= 65521u, b %= 65521u;
        p += n, left -= n;
    }
    return (b << 16) | a;
}

namespace {
// The DEFLATE body (RFC 1951) from `in` into exactly expected_size bytes; `in` is left after the last block, byte aligned.
std::vector<std::uint8_t> inflate_body(Bits& in, std::size_t expected_size);
} // namespace

std::vector<std::uint8_t> inflate_raw(std::span<const std::uint8_t> input, std::size_t expected_size) {
    Bits in{input.data(), input.data() + input.size()};
    return inflate_body(in, expected_size);
}

std::vector<std::uint8_t> zlib_decompress(std::span<const std::uint8_t> input, std::size_t expected_size) {
    if (input.size() < 2) fail("truncated input");
    const unsigned cmf = input[0], flg = input[1];
    if ((cmf * 256 + flg) % 31 != 0) fail("bad header checksum");
    if ((cmf & 15) != 8) fail("unsupported compression method");
    if ((cmf >> 4) > 7) fail("invalid window size");
    if (flg & 0x20) fail("preset dictionary not supported");
    Bits in{input.data() + 2, input.data() + input.size()};
    const auto out = inflate_body(in, expected_size);
    const std::ptrdiff_t rest = in.end - in.p;
    if (rest < 4) fail("truncated input");
    if (rest > 4) fail("trailing bytes after stream");
    const std::uint32_t want = (std::uint32_t{in.p[0]} << 24) | (std::uint32_t{in.p[1]} << 16) | (std::uint32_t{in.p[2]} << 8) | in.p[3];
    if (adler32(out) != want) fail("Adler-32 mismatch");
    return out;
}

namespace {
std::vector<std::uint8_t> inflate_body(Bits& in, std::size_t expected_size) {
    std::vector<std::uint8_t> out(expected_size);
    std::size_t op = 0;
    Huffman lit, dist;
    bool last = false;
    while (!last) {
        last = in.take(1) != 0;
        switch (in.take(2)) {
        case 0: {
            in.align_and_rewind();
            if (in.end - in.p < 4) fail("truncated input");
            const unsigned len = in.p[0] | (unsigned{in.p[1]} << 8), nlen = in.p[2] | (unsigned{in.p[3]} << 8);
            if ((len ^ nlen) != 0xffffu) fail("stored block length mismatch");
            in.p += 4;
            if (static_cast<std::size_t>(in.end - in.p) < len) fail("truncated input");
            if (len > expected_size - op) fail("output exceeds expected size");
            if (len) std::memcpy(out.data() + op, in.p, len);
            op += len, in.p += len;
            break;
        }
        case 1: {
            std::array<std::uint8_t, 288 + 32> lens;
            for (unsigned i = 0; i < 288; ++i) lens[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            for (unsigned i = 0; i < 32; ++i) lens[288 + i] = 5;
            lit.build(lens.data(), 288, false);
            dist.build(lens.data() + 288, 32, false);
            inflate_block(in, lit, dist, out.data(), op, expected_size);
            break;
        }
        case 2:
            read_dynamic_tables(in, lit, dist);
            inflate_block(in, lit, dist, out.data(), op, expected_size);
            break;
        default:
            fail("invalid block type");
        }
    }
    if (op != expected_size) fail("decompressed size mismatch");
    in.align_and_rewind();
    return out;
}
} // namespace

} // namespace skate3::assets
