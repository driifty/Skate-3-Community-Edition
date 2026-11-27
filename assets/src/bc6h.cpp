// SPDX-License-Identifier: GPL-3.0-only
// HOST (Community Edition): a CPU decoder for BC6H_UF16 blocks (the Direct3D 11 BC6H format, unsigned half floats), for the Skater
// XL maps' baked lightmaps (research/SKATERXL_MAPS.md "Baked lighting"). Written from the format's published description: 14 modes
// (two-region modes 1-10 with 32 partitions and 3-bit indices, one-region modes 11-14 with 4-bit indices), endpoints stored as a
// base and signed deltas ("transformed") or as they are, unquantized to 16 bits, interpolated by the 6-bit weights, then scaled by
// 31/64 to a half float.
#include "skate3/assets/xenos_texture.hpp"
#include <array>
#include <cstring>

namespace skate3::assets {
namespace {

struct Bits {
    std::uint64_t lo = 0, hi = 0;
    unsigned at = 0;
    unsigned bit(unsigned i) const { return i < 64 ? static_cast<unsigned>((lo >> i) & 1u) : static_cast<unsigned>((hi >> (i - 64)) & 1u); }
    unsigned read(unsigned n) { unsigned v = 0; for (unsigned k = 0; k < n; ++k) v |= bit(at++) << k; return v; }
};

// One stored piece of an endpoint: `n` bits of endpoint e (0 w, 1 x, 2 y, 3 z), channel c (0 r, 1 g, 2 b), starting at bit `lo`
// of the value; `reversed`: the stored order is highest bit first. In the block's order after the mode bits.
struct Piece { std::uint8_t e, c, lo, n; bool reversed; };
struct Mode { std::uint8_t mode_bits, regions, epb; std::uint8_t delta[3]; bool transformed; std::array<Piece, 40> pieces; std::uint8_t count; };

constexpr std::uint8_t W = 0, X = 1, Y = 2, Z = 3, R = 0, G = 1, B = 2;
// Pieces of a full field: P(e, c, lo, n); single bits: P(e, c, bit, 1).
constexpr Piece P(std::uint8_t e, std::uint8_t c, std::uint8_t lo, std::uint8_t n, bool reversed = false) { return {e, c, lo, n, reversed}; }

// The 14 layouts (the d[4:0] partition bits follow the endpoints of the two-region modes).
const Mode kModes[14] = {
    // 1: 10.5.5.5
    {2, 2, 10, {5, 5, 5}, true, {P(Y,G,4,1), P(Y,B,4,1), P(Z,B,4,1), P(W,R,0,10), P(W,G,0,10), P(W,B,0,10), P(X,R,0,5), P(Z,G,4,1), P(Y,G,0,4),
        P(X,G,0,5), P(Z,B,0,1), P(Z,G,0,4), P(X,B,0,5), P(Z,B,1,1), P(Y,B,0,4), P(Y,R,0,5), P(Z,B,2,1), P(Z,R,0,5), P(Z,B,3,1)}, 19},
    // 2: 7.6.6.6
    {2, 2, 7, {6, 6, 6}, true, {P(Y,G,5,1), P(Z,G,4,1), P(Z,G,5,1), P(W,R,0,7), P(Z,B,0,1), P(Z,B,1,1), P(Y,B,4,1), P(W,G,0,7), P(Y,B,5,1),
        P(Z,B,2,1), P(Y,G,4,1), P(W,B,0,7), P(Z,B,3,1), P(Z,B,5,1), P(Z,B,4,1), P(X,R,0,6), P(Y,G,0,4), P(X,G,0,6), P(Z,G,0,4), P(X,B,0,6),
        P(Y,B,0,4), P(Y,R,0,6), P(Z,R,0,6)}, 23},
    // 3: 11.5.4.4
    {5, 2, 11, {5, 4, 4}, true, {P(W,R,0,10), P(W,G,0,10), P(W,B,0,10), P(X,R,0,5), P(W,R,10,1), P(Y,G,0,4), P(X,G,0,4), P(W,G,10,1),
        P(Z,B,0,1), P(Z,G,0,4), P(X,B,0,4), P(W,B,10,1), P(Z,B,1,1), P(Y,B,0,4), P(Y,R,0,5), P(Z,B,2,1), P(Z,R,0,5), P(Z,B,3,1)}, 18},
    // 4: 11.4.5.4
    {5, 2, 11, {4, 5, 4}, true, {P(W,R,0,10), P(W,G,0,10), P(W,B,0,10), P(X,R,0,4), P(W,R,10,1), P(Z,G,4,1), P(Y,G,0,4), P(X,G,0,5),
        P(W,G,10,1), P(Z,G,0,4), P(X,B,0,4), P(W,B,10,1), P(Z,B,1,1), P(Y,B,0,4), P(Y,R,0,4), P(Z,B,0,1), P(Z,B,2,1), P(Z,R,0,4),
        P(Y,G,4,1), P(Z,B,3,1)}, 20},
    // 5: 11.4.4.5
    {5, 2, 11, {4, 4, 5}, true, {P(W,R,0,10), P(W,G,0,10), P(W,B,0,10), P(X,R,0,4), P(W,R,10,1), P(Y,B,4,1), P(Y,G,0,4), P(X,G,0,4),
        P(W,G,10,1), P(Z,B,0,1), P(Z,G,0,4), P(X,B,0,5), P(W,B,10,1), P(Y,B,0,4), P(Y,R,0,4), P(Z,B,1,1), P(Z,B,2,1), P(Z,R,0,4),
        P(Z,B,4,1), P(Z,B,3,1)}, 20},
    // 6: 9.5.5.5
    {5, 2, 9, {5, 5, 5}, true, {P(W,R,0,9), P(Y,B,4,1), P(W,G,0,9), P(Y,G,4,1), P(W,B,0,9), P(Z,B,4,1), P(X,R,0,5), P(Z,G,4,1), P(Y,G,0,4),
        P(X,G,0,5), P(Z,B,0,1), P(Z,G,0,4), P(X,B,0,5), P(Z,B,1,1), P(Y,B,0,4), P(Y,R,0,5), P(Z,B,2,1), P(Z,R,0,5), P(Z,B,3,1)}, 19},
    // 7: 8.6.5.5
    {5, 2, 8, {6, 5, 5}, true, {P(W,R,0,8), P(Z,G,4,1), P(Y,B,4,1), P(W,G,0,8), P(Z,B,2,1), P(Y,G,4,1), P(W,B,0,8), P(Z,B,3,1), P(Z,B,4,1),
        P(X,R,0,6), P(Y,G,0,4), P(X,G,0,5), P(Z,B,0,1), P(Z,G,0,4), P(X,B,0,5), P(Z,B,1,1), P(Y,B,0,4), P(Y,R,0,6), P(Z,R,0,6)}, 19},
    // 8: 8.5.6.5
    {5, 2, 8, {5, 6, 5}, true, {P(W,R,0,8), P(Z,B,0,1), P(Y,B,4,1), P(W,G,0,8), P(Y,G,5,1), P(Y,G,4,1), P(W,B,0,8), P(Z,G,5,1), P(Z,B,4,1),
        P(X,R,0,5), P(Z,G,4,1), P(Y,G,0,4), P(X,G,0,6), P(Z,G,0,4), P(X,B,0,5), P(Z,B,1,1), P(Y,B,0,4), P(Y,R,0,5), P(Z,B,2,1), P(Z,R,0,5),
        P(Z,B,3,1)}, 21},
    // 9: 8.5.5.6
    {5, 2, 8, {5, 5, 6}, true, {P(W,R,0,8), P(Z,B,1,1), P(Y,B,4,1), P(W,G,0,8), P(Y,B,5,1), P(Y,G,4,1), P(W,B,0,8), P(Z,B,5,1), P(Z,B,4,1),
        P(X,R,0,5), P(Z,G,4,1), P(Y,G,0,4), P(X,G,0,5), P(Z,B,0,1), P(Z,G,0,4), P(X,B,0,6), P(Y,B,0,4), P(Y,R,0,5), P(Z,B,2,1), P(Z,R,0,5),
        P(Z,B,3,1)}, 21},
    // 10: 6.6.6.6 (not transformed)
    {5, 2, 6, {6, 6, 6}, false, {P(W,R,0,6), P(Z,G,4,1), P(Z,B,0,1), P(Z,B,1,1), P(Y,B,4,1), P(W,G,0,6), P(Y,G,5,1), P(Y,B,5,1), P(Z,B,2,1),
        P(Y,G,4,1), P(W,B,0,6), P(Z,G,5,1), P(Z,B,3,1), P(Z,B,5,1), P(Z,B,4,1), P(X,R,0,6), P(Y,G,0,4), P(X,G,0,6), P(Z,G,0,4), P(X,B,0,6),
        P(Y,B,0,4), P(Y,R,0,6), P(Z,R,0,6)}, 23},
    // 11: 10.10 (not transformed)
    {5, 1, 10, {10, 10, 10}, false, {P(W,R,0,10), P(W,G,0,10), P(W,B,0,10), P(X,R,0,10), P(X,G,0,10), P(X,B,0,10)}, 6},
    // 12: 11.9
    {5, 1, 11, {9, 9, 9}, true, {P(W,R,0,10), P(W,G,0,10), P(W,B,0,10), P(X,R,0,9), P(W,R,10,1), P(X,G,0,9), P(W,G,10,1), P(X,B,0,9),
        P(W,B,10,1)}, 9},
    // 13: 12.8
    {5, 1, 12, {8, 8, 8}, true, {P(W,R,0,10), P(W,G,0,10), P(W,B,0,10), P(X,R,0,8), P(W,R,10,2,true), P(X,G,0,8), P(W,G,10,2,true),
        P(X,B,0,8), P(W,B,10,2,true)}, 9},
    // 14: 16.4
    {5, 1, 16, {4, 4, 4}, true, {P(W,R,0,10), P(W,G,0,10), P(W,B,0,10), P(X,R,0,4), P(W,R,10,6,true), P(X,G,0,4), P(W,G,10,6,true),
        P(X,B,0,4), P(W,B,10,6,true)}, 9},
};
// mode bits value -> kModes index (-1 reserved): 2-bit values 0, 1; 5-bit values 2, 6, 10 ... 30 and 3, 7, 11, 15
int mode_of(unsigned five) {
    if ((five & 3u) < 2u) return static_cast<int>(five & 3u);
    switch (five) {
    case 2: return 2; case 6: return 3; case 10: return 4; case 14: return 5; case 18: return 6; case 22: return 7; case 26: return 8;
    case 30: return 9; case 3: return 10; case 7: return 11; case 11: return 12; case 15: return 13;
    default: return -1;
    }
}
// The two-region partitions (bit i: texel i's region) and the second region's anchor texel.
constexpr std::uint16_t kPartitions[32] = {0xCCCC, 0x8888, 0xEEEE, 0xECC8, 0xC880, 0xFEEC, 0xFEC8, 0xEC80, 0xC800, 0xFFEC, 0xFE80, 0xE800,
                                           0xFFE8, 0xFF00, 0xFFF0, 0xF000, 0xF710, 0x008E, 0x7100, 0x08CE, 0x008C, 0x7310, 0x3100, 0x8CCE,
                                           0x088C, 0x3110, 0x6666, 0x366C, 0x17E8, 0x0FF0, 0x718E, 0x399C};
constexpr std::uint8_t kAnchor2[32] = {15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15,
                                       15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2};
constexpr int kWeights3[8] = {0, 9, 18, 27, 37, 46, 55, 64};
constexpr int kWeights4[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

int sign_extend(int v, int bits) { const int m = 1 << (bits - 1); return (v ^ m) - m; }
int unquantize(int q, int epb) {
    if (epb >= 15) return q;
    if (q == 0) return 0;
    if (q == (1 << epb) - 1) return 0xFFFF;
    return ((q << 16) + 0x8000) >> epb;
}
float half_to_float(unsigned h) {
    const unsigned exponent = (h >> 10) & 0x1Fu, mantissa = h & 0x3FFu;
    std::uint32_t bits;
    if (exponent == 0) {
        if (mantissa == 0) bits = 0;
        else { // subnormal
            unsigned e = 113, m = mantissa;
            while (!(m & 0x400u)) { m <<= 1; --e; }
            bits = (e << 23) | ((m & 0x3FFu) << 13);
        }
    } else if (exponent == 31) bits = 0x7F800000u | (mantissa << 13);
    else bits = ((exponent + 112u) << 23) | (mantissa << 13);
    bits |= static_cast<std::uint32_t>(h & 0x8000u) << 16;
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

} // namespace

void decode_bc6h_block(const std::uint8_t* block, float rgb[16][3]) {
    Bits b;
    std::memcpy(&b.lo, block, 8);
    std::memcpy(&b.hi, block + 8, 8);
    unsigned five = b.bit(0) | (b.bit(1) << 1);
    if (five >= 2) five |= (b.bit(2) << 2) | (b.bit(3) << 3) | (b.bit(4) << 4);
    const int index = mode_of(five);
    if (index < 0) { for (int t = 0; t < 16; ++t) rgb[t][0] = rgb[t][1] = rgb[t][2] = 0.f; return; } // reserved: black
    const Mode& m = kModes[index];
    b.at = m.mode_bits;
    int e[4][3] = {};
    for (std::uint8_t k = 0; k < m.count; ++k) {
        const Piece& p = m.pieces[k];
        unsigned v = b.read(p.n);
        if (p.reversed) { unsigned r = 0; for (unsigned i = 0; i < p.n; ++i) r |= ((v >> i) & 1u) << (p.n - 1 - i); v = r; }
        e[p.e][p.c] |= static_cast<int>(v << p.lo);
    }
    const unsigned partition = m.regions == 2 ? b.read(5) : 0u;
    const int endpoints = m.regions * 2;
    const int mask = (1 << m.epb) - 1;
    if (m.transformed) {
        for (int k = 1; k < endpoints; ++k)
            for (int c = 0; c < 3; ++c) e[k][c] = (e[0][c] + sign_extend(e[k][c], m.delta[c])) & mask;
    }
    for (int k = 0; k < endpoints; ++k)
        for (int c = 0; c < 3; ++c) e[k][c] = unquantize(e[k][c], m.epb);
    // indices: the anchors (texel 0, and the second region's) have one bit fewer
    const unsigned anchor2 = m.regions == 2 ? kAnchor2[partition] : 16u;
    const unsigned index_bits = m.regions == 2 ? 3u : 4u;
    for (unsigned t = 0; t < 16; ++t) {
        const unsigned n = (t == 0 || t == anchor2) ? index_bits - 1 : index_bits;
        const unsigned i = b.read(n);
        const int region = m.regions == 2 ? static_cast<int>((kPartitions[partition] >> t) & 1u) : 0;
        const int w = m.regions == 2 ? kWeights3[i] : kWeights4[i];
        for (int c = 0; c < 3; ++c) {
            const int a = e[region * 2][c], z = e[region * 2 + 1][c];
            const int v = ((64 - w) * a + w * z + 32) >> 6;
            rgb[t][c] = half_to_float(static_cast<unsigned>((v * 31) >> 6));
        }
    }
}

} // namespace skate3::assets
