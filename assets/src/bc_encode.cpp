// SPDX-License-Identifier: GPL-3.0-only
// HOST: BC1 / BC3 encoding for map packs (bc_encode.hpp).
#include "skate3/assets/bc_encode.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <thread>

namespace skate3::assets::bc {
namespace {

using Px = std::array<float, 3>;

std::uint32_t to565(const Px& c) {
    const auto q = [](float v, float top) { return static_cast<std::uint32_t>(std::clamp(std::nearbyint(v * (top / 255.f)), 0.f, top)); };
    return (q(c[0], 31.f) << 11) | (q(c[1], 63.f) << 5) | q(c[2], 31.f);
}
Px from565(std::uint32_t u) {
    const std::uint32_t r = (u >> 11) & 31, g = (u >> 5) & 63, b = u & 31;
    return {static_cast<float>((r << 3) | (r >> 2)), static_cast<float>((g << 2) | (g >> 4)), static_cast<float>((b << 3) | (b >> 2))};
}
std::array<Px, 4> palette(std::uint32_t c0, std::uint32_t c1) {
    const Px a = from565(c0), b = from565(c1);
    std::array<Px, 4> p{a, b, {}, {}};
    for (std::size_t k = 0; k < 3; ++k) {
        p[2][k] = (2.f * a[k] + b[k]) / 3.f;
        p[3][k] = (a[k] + 2.f * b[k]) / 3.f;
    }
    return p;
}
float distance2(const Px& a, const Px& b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return x * x + y * y + z * z;
}
// Nearest palette entry per texel; returns the summed squared error.
float choose(const Px (&px)[16], const std::array<Px, 4>& pal, std::uint32_t (&idx)[16]) {
    float total = 0.f;
    for (std::size_t t = 0; t < 16; ++t) {
        std::uint32_t best = 0;
        float best_d = distance2(px[t], pal[0]);
        for (std::uint32_t k = 1; k < 4; ++k)
            if (const float d = distance2(px[t], pal[k]); d < best_d) { best_d = d; best = k; }
        idx[t] = best;
        total += best_d;
    }
    return total;
}

void colour_block(const Px (&px)[16], std::uint8_t* out) {
    Px mean{};
    Px low{255.f, 255.f, 255.f}, high{};
    for (const auto& p : px)
        for (std::size_t k = 0; k < 3; ++k) {
            mean[k] += p[k] / 16.f;
            low[k] = std::min(low[k], p[k]);
            high[k] = std::max(high[k], p[k]);
        }
    float cov[3][3]{};
    for (const auto& p : px)
        for (std::size_t i = 0; i < 3; ++i)
            for (std::size_t j = 0; j < 3; ++j) cov[i][j] += (p[i] - mean[i]) * (p[j] - mean[j]);
    Px axis{high[0] - low[0] + 1e-3f, high[1] - low[1] + 1e-3f, high[2] - low[2] + 1e-3f};
    for (int it = 0; it < 4; ++it) { // power iteration: the principal axis
        Px next{};
        for (std::size_t i = 0; i < 3; ++i) next[i] = cov[i][0] * axis[0] + cov[i][1] * axis[1] + cov[i][2] * axis[2];
        const float n = std::sqrt(next[0] * next[0] + next[1] * next[1] + next[2] * next[2]);
        if (n < 1e-12f) break;
        for (std::size_t i = 0; i < 3; ++i) axis[i] = next[i] / n;
    }
    float lo = 1e30f, hi = -1e30f;
    for (const auto& p : px) {
        const float d = (p[0] - mean[0]) * axis[0] + (p[1] - mean[1]) * axis[1] + (p[2] - mean[2]) * axis[2];
        lo = std::min(lo, d);
        hi = std::max(hi, d);
    }
    Px e0{}, e1{};
    for (std::size_t k = 0; k < 3; ++k) {
        const float a = mean[k] + axis[k] * hi, b = mean[k] + axis[k] * lo, inset = (a - b) / 16.f;
        e0[k] = std::clamp(a - inset, 0.f, 255.f);
        e1[k] = std::clamp(b + inset, 0.f, 255.f);
    }
    std::uint32_t c0 = to565(e0), c1 = to565(e1);
    std::uint32_t idx[16];
    float err = choose(px, palette(c0, c1), idx);
    // one least-squares refinement of the endpoints for those indices, kept when it fits better
    static constexpr float share[4] = {1.f, 0.f, 2.f / 3.f, 1.f / 3.f}; // each index's share of endpoint 0
    float aa = 0.f, ab = 0.f, bb = 0.f;
    Px ax{}, bx{};
    for (std::size_t t = 0; t < 16; ++t) {
        const float w = share[idx[t]];
        aa += w * w;
        ab += w * (1.f - w);
        bb += (1.f - w) * (1.f - w);
        for (std::size_t k = 0; k < 3; ++k) {
            ax[k] += w * px[t][k];
            bx[k] += (1.f - w) * px[t][k];
        }
    }
    if (const float det = aa * bb - ab * ab; std::fabs(det) > 1e-6f) {
        Px r0{}, r1{};
        for (std::size_t k = 0; k < 3; ++k) {
            r0[k] = std::clamp((bb * ax[k] - ab * bx[k]) / det, 0.f, 255.f);
            r1[k] = std::clamp((aa * bx[k] - ab * ax[k]) / det, 0.f, 255.f);
        }
        const std::uint32_t n0 = to565(r0), n1 = to565(r1);
        std::uint32_t nidx[16];
        if (const float nerr = choose(px, palette(n0, n1), nidx); nerr < err) {
            c0 = n0;
            c1 = n1;
            std::memcpy(idx, nidx, sizeof idx);
            err = nerr;
        }
    }
    if (c0 < c1) { // four-colour mode needs c0 > c1: swap them (indices 0 <-> 1, 2 <-> 3)
        std::swap(c0, c1);
        for (auto& i : idx) i ^= 1u;
    }
    if (c0 == c1) std::fill(std::begin(idx), std::end(idx), 0u); // one colour: every texel is c0
    std::uint32_t bits = 0;
    for (std::uint32_t t = 0; t < 16; ++t) bits |= idx[t] << (2 * t);
    const std::uint16_t a = static_cast<std::uint16_t>(c0), b = static_cast<std::uint16_t>(c1);
    std::memcpy(out, &a, 2);
    std::memcpy(out + 2, &b, 2);
    std::memcpy(out + 4, &bits, 4);
}

void alpha_block(const float (&alpha)[16], std::uint8_t* out) {
    float lowest = 255.f, highest = 0.f;
    for (const float a : alpha) {
        lowest = std::min(lowest, a);
        highest = std::max(highest, a);
    }
    const int a0 = static_cast<int>(std::nearbyint(highest)), a1 = static_cast<int>(std::nearbyint(lowest));
    int pal[8] = {a0, a1};
    for (int i = 2; i < 8; ++i) pal[i] = ((8 - i) * a0 + (i - 1) * a1) / 7; // eight-value mode (a0 > a1)
    std::uint64_t bits = 0;
    if (a0 != a1)
        for (std::uint32_t t = 0; t < 16; ++t) {
            std::uint64_t best = 0;
            float best_d = std::fabs(alpha[t] - static_cast<float>(pal[0]));
            for (std::uint64_t k = 1; k < 8; ++k)
                if (const float d = std::fabs(alpha[t] - static_cast<float>(pal[k])); d < best_d) { best_d = d; best = k; }
            bits |= best << (3 * t);
        }
    out[0] = static_cast<std::uint8_t>(a0);
    out[1] = static_cast<std::uint8_t>(a1);
    for (int b = 0; b < 6; ++b) out[2 + b] = static_cast<std::uint8_t>(bits >> (8 * b));
}

} // namespace

std::vector<std::uint8_t> encode(const std::uint8_t* rgba, std::uint32_t width, std::uint32_t height, bool alpha) {
    const std::uint32_t bw = (width + 3) / 4, bh = (height + 3) / 4;
    const std::size_t block_bytes = alpha ? 16 : 8;
    std::vector<std::uint8_t> out(std::size_t(bw) * bh * block_bytes);
    const auto rows = [&](std::uint32_t first, std::uint32_t last) {
        for (std::uint32_t by = first; by < last; ++by)
            for (std::uint32_t bx = 0; bx < bw; ++bx) {
                Px px[16];
                float a[16];
                for (std::uint32_t y = 0; y < 4; ++y)
                    for (std::uint32_t x = 0; x < 4; ++x) {
                        const std::uint32_t sx = std::min(bx * 4 + x, width - 1), sy = std::min(by * 4 + y, height - 1);
                        const std::uint8_t* s = rgba + (std::size_t(sy) * width + sx) * 4;
                        px[y * 4 + x] = {static_cast<float>(s[0]), static_cast<float>(s[1]), static_cast<float>(s[2])};
                        a[y * 4 + x] = static_cast<float>(s[3]);
                    }
                std::uint8_t* dst = out.data() + (std::size_t(by) * bw + bx) * block_bytes;
                if (alpha) {
                    alpha_block(a, dst);
                    colour_block(px, dst + 8);
                } else colour_block(px, dst);
            }
    };
    const std::uint32_t threads = std::clamp<std::uint32_t>(std::thread::hardware_concurrency(), 1u, 16u);
    if (std::size_t(bw) * bh < 4096 || threads == 1) {
        rows(0, bh);
        return out;
    }
    std::vector<std::thread> pool;
    const std::uint32_t step = (bh + threads - 1) / threads;
    for (std::uint32_t first = 0; first < bh; first += step) pool.emplace_back(rows, first, std::min(bh, first + step));
    for (auto& t : pool) t.join();
    return out;
}

std::vector<std::uint8_t> half(const std::uint8_t* rgba, std::uint32_t width, std::uint32_t height, std::uint32_t& out_width,
                               std::uint32_t& out_height) {
    out_width = std::max(width / 2, 1u);
    out_height = std::max(height / 2, 1u);
    const std::uint32_t sx = width > 1 ? 2 : 1, sy = height > 1 ? 2 : 1;
    std::vector<std::uint8_t> out(std::size_t(out_width) * out_height * 4);
    for (std::uint32_t y = 0; y < out_height; ++y)
        for (std::uint32_t x = 0; x < out_width; ++x)
            for (std::size_t c = 0; c < 4; ++c) {
                std::uint32_t sum = 0;
                for (std::uint32_t dy = 0; dy < sy; ++dy)
                    for (std::uint32_t dx = 0; dx < sx; ++dx) sum += rgba[(std::size_t(y * sy + dy) * width + (x * sx + dx)) * 4 + c];
                const std::uint32_t n = sx * sy;
                out[(std::size_t(y) * out_width + x) * 4 + c] = static_cast<std::uint8_t>((sum + n / 2) / n);
            }
    return out;
}

std::vector<std::uint8_t> decode(const std::uint8_t* blocks, std::uint32_t width, std::uint32_t height, bool alpha) {
    const std::uint32_t bw = (width + 3) / 4, bh = (height + 3) / 4;
    const std::size_t block_bytes = alpha ? 16 : 8;
    std::vector<std::uint8_t> out(std::size_t(width) * height * 4);
    for (std::uint32_t by = 0; by < bh; ++by)
        for (std::uint32_t bx = 0; bx < bw; ++bx) {
            const std::uint8_t* b = blocks + (std::size_t(by) * bw + bx) * block_bytes;
            const std::uint8_t* c = alpha ? b + 8 : b;
            std::uint16_t c0, c1;
            std::uint32_t bits;
            std::memcpy(&c0, c, 2);
            std::memcpy(&c1, c + 2, 2);
            std::memcpy(&bits, c + 4, 4);
            const auto pal = palette(c0, c1);
            int apal[8] = {255, 255, 255, 255, 255, 255, 255, 255};
            std::uint64_t abits = 0;
            if (alpha) {
                const int a0 = b[0], a1 = b[1];
                apal[0] = a0;
                apal[1] = a1;
                for (int i = 2; i < 8; ++i)
                    apal[i] = a0 > a1 ? ((8 - i) * a0 + (i - 1) * a1) / 7 : (i == 6 ? 0 : i == 7 ? 255 : ((6 - i) * a0 + (i - 1) * a1) / 5);
                for (int k = 0; k < 6; ++k) abits |= std::uint64_t(b[2 + k]) << (8 * k);
            }
            for (std::uint32_t y = 0; y < 4; ++y)
                for (std::uint32_t x = 0; x < 4; ++x) {
                    const std::uint32_t px = bx * 4 + x, py = by * 4 + y;
                    if (px >= width || py >= height) continue;
                    const std::uint32_t t = y * 4 + x;
                    std::uint8_t* d = out.data() + (std::size_t(py) * width + px) * 4;
                    const auto& p = pal[(bits >> (2 * t)) & 3];
                    for (std::size_t k = 0; k < 3; ++k) d[k] = static_cast<std::uint8_t>(std::clamp(std::nearbyint(p[k]), 0.f, 255.f));
                    d[3] = static_cast<std::uint8_t>(alpha ? apal[(abits >> (3 * t)) & 7] : 255);
                }
        }
    return out;
}

} // namespace skate3::assets::bc
