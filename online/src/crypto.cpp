// Online play: the connection's encryption (skate2-net `crypto.rs`). See crypto.hpp.
#include "skate3/online/crypto.hpp"

#include <algorithm>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#else
#include <random>
#endif

namespace skate3::online {

namespace {

constexpr std::uint32_t rotr(std::uint32_t value, int count) { return (value >> count) | (value << (32 - count)); }
constexpr std::uint32_t rotl(std::uint32_t value, int count) { return (value << count) | (value >> (32 - count)); }

std::uint32_t load_le32(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}

void store_le32(std::uint8_t* p, std::uint32_t value) {
    p[0] = std::uint8_t(value);
    p[1] = std::uint8_t(value >> 8);
    p[2] = std::uint8_t(value >> 16);
    p[3] = std::uint8_t(value >> 24);
}

void store_be32(std::uint8_t* p, std::uint32_t value) {
    p[0] = std::uint8_t(value >> 24);
    p[1] = std::uint8_t(value >> 16);
    p[2] = std::uint8_t(value >> 8);
    p[3] = std::uint8_t(value);
}

void store_be64(std::uint8_t* p, std::uint64_t value) {
    store_be32(p, std::uint32_t(value >> 32));
    store_be32(p + 4, std::uint32_t(value));
}

constexpr std::array<std::uint32_t, 64> sha_k{
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
    0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
    0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
    0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

} // namespace

Sha256::Sha256() : state_{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19} {}

void Sha256::block(const std::uint8_t* chunk) {
    std::array<std::uint32_t, 64> w;
    for (int i = 0; i < 16; ++i)
        w[i] = (std::uint32_t(chunk[4 * i]) << 24) | (std::uint32_t(chunk[4 * i + 1]) << 16) | (std::uint32_t(chunk[4 * i + 2]) << 8) | std::uint32_t(chunk[4 * i + 3]);
    for (int i = 16; i < 64; ++i) {
        const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    std::uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3], e = state_[4], f = state_[5], g = state_[6], h = state_[7];
    for (int i = 0; i < 64; ++i) {
        const std::uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        const std::uint32_t ch = (e & f) ^ (~e & g);
        const std::uint32_t t1 = h + s1 + ch + sha_k[i] + w[i];
        const std::uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        const std::uint32_t t2 = s0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    state_[0] += a;
    state_[1] += b;
    state_[2] += c;
    state_[3] += d;
    state_[4] += e;
    state_[5] += f;
    state_[6] += g;
    state_[7] += h;
}

void Sha256::update(ByteSpan data) {
    length_ += data.size();
    std::size_t at = 0;
    if (used_ > 0) {
        const std::size_t take = std::min(data.size(), buffer_.size() - used_);
        std::memcpy(buffer_.data() + used_, data.data(), take);
        used_ += take;
        at = take;
        if (used_ < buffer_.size()) return;
        block(buffer_.data());
        used_ = 0;
    }
    for (; at + 64 <= data.size(); at += 64) block(data.data() + at);
    if (at < data.size()) {
        used_ = data.size() - at;
        std::memcpy(buffer_.data(), data.data() + at, used_);
    }
}

Key32 Sha256::finish() {
    const std::uint64_t bits = length_ * 8;
    std::array<std::uint8_t, 72> pad{};
    pad[0] = 0x80;
    const std::size_t zeros = (used_ < 56 ? 56 : 120) - used_;
    store_be64(pad.data() + zeros, bits);
    update(ByteSpan(pad.data(), zeros + 8));
    Key32 out;
    for (int i = 0; i < 8; ++i) store_be32(out.data() + 4 * i, state_[i]);
    return out;
}

Key32 sha256(ByteSpan data) {
    Sha256 hash;
    hash.update(data);
    return hash.finish();
}

Key32 hmac_sha256(ByteSpan key, std::initializer_list<ByteSpan> parts) {
    std::array<std::uint8_t, 64> block{};
    if (key.size() > block.size()) {
        const Key32 hashed = sha256(key);
        std::memcpy(block.data(), hashed.data(), hashed.size());
    } else if (!key.empty()) {
        std::memcpy(block.data(), key.data(), key.size());
    }
    std::array<std::uint8_t, 64> inner_pad, outer_pad;
    for (std::size_t i = 0; i < block.size(); ++i) {
        inner_pad[i] = block[i] ^ 0x36;
        outer_pad[i] = block[i] ^ 0x5c;
    }
    Sha256 inner;
    inner.update(inner_pad);
    for (const ByteSpan part : parts) inner.update(part);
    const Key32 inner_hash = inner.finish();
    Sha256 outer;
    outer.update(outer_pad);
    outer.update(inner_hash);
    return outer.finish();
}

void hkdf_sha256(ByteSpan salt, ByteSpan input, ByteSpan info, std::span<std::uint8_t> out) {
    const Key32 key = hmac_sha256(salt, {input});
    Key32 previous{};
    std::size_t previous_size = 0;
    std::uint8_t counter = 1;
    for (std::size_t at = 0; at < out.size(); ++counter) {
        previous = hmac_sha256(key, {ByteSpan(previous.data(), previous_size), info, ByteSpan(&counter, 1)});
        previous_size = previous.size();
        const std::size_t take = std::min(previous.size(), out.size() - at);
        std::memcpy(out.data() + at, previous.data(), take);
        at += take;
    }
}

namespace {

void chacha20_block(const Key32& key, std::uint32_t counter, const std::array<std::uint8_t, 12>& nonce, std::array<std::uint8_t, 64>& out) {
    std::array<std::uint32_t, 16> state;
    state[0] = 0x61707865;
    state[1] = 0x3320646e;
    state[2] = 0x79622d32;
    state[3] = 0x6b206574;
    for (int i = 0; i < 8; ++i) state[4 + i] = load_le32(key.data() + 4 * i);
    state[12] = counter;
    for (int i = 0; i < 3; ++i) state[13 + i] = load_le32(nonce.data() + 4 * i);
    std::array<std::uint32_t, 16> x = state;
    const auto quarter = [&x](int a, int b, int c, int d) {
        x[a] += x[b];
        x[d] = rotl(x[d] ^ x[a], 16);
        x[c] += x[d];
        x[b] = rotl(x[b] ^ x[c], 12);
        x[a] += x[b];
        x[d] = rotl(x[d] ^ x[a], 8);
        x[c] += x[d];
        x[b] = rotl(x[b] ^ x[c], 7);
    };
    for (int round = 0; round < 10; ++round) {
        quarter(0, 4, 8, 12);
        quarter(1, 5, 9, 13);
        quarter(2, 6, 10, 14);
        quarter(3, 7, 11, 15);
        quarter(0, 5, 10, 15);
        quarter(1, 6, 11, 12);
        quarter(2, 7, 8, 13);
        quarter(3, 4, 9, 14);
    }
    for (int i = 0; i < 16; ++i) store_le32(out.data() + 4 * i, x[i] + state[i]);
}

} // namespace

void chacha20_xor(const Key32& key, std::uint32_t counter, const std::array<std::uint8_t, 12>& nonce, std::span<std::uint8_t> data) {
    std::array<std::uint8_t, 64> stream;
    for (std::size_t at = 0; at < data.size(); at += 64, ++counter) {
        chacha20_block(key, counter, nonce, stream);
        const std::size_t take = std::min<std::size_t>(64, data.size() - at);
        for (std::size_t i = 0; i < take; ++i) data[at + i] ^= stream[i];
    }
}

std::array<std::uint8_t, 16> poly1305(const Key32& key, ByteSpan message) {
    // poly1305-donna, 26-bit limbs.
    const std::uint32_t r0 = load_le32(key.data()) & 0x3ffffff;
    const std::uint32_t r1 = (load_le32(key.data() + 3) >> 2) & 0x3ffff03;
    const std::uint32_t r2 = (load_le32(key.data() + 6) >> 4) & 0x3ffc0ff;
    const std::uint32_t r3 = (load_le32(key.data() + 9) >> 6) & 0x3f03fff;
    const std::uint32_t r4 = (load_le32(key.data() + 12) >> 8) & 0x00fffff;
    const std::uint32_t s1 = r1 * 5, s2 = r2 * 5, s3 = r3 * 5, s4 = r4 * 5;
    std::uint32_t h0 = 0, h1 = 0, h2 = 0, h3 = 0, h4 = 0;
    const auto absorb = [&](const std::uint8_t* m, std::uint32_t high) {
        h0 += load_le32(m) & 0x3ffffff;
        h1 += (load_le32(m + 3) >> 2) & 0x3ffffff;
        h2 += (load_le32(m + 6) >> 4) & 0x3ffffff;
        h3 += (load_le32(m + 9) >> 6) & 0x3ffffff;
        h4 += (load_le32(m + 12) >> 8) | high;
        const std::uint64_t d0 = std::uint64_t(h0) * r0 + std::uint64_t(h1) * s4 + std::uint64_t(h2) * s3 + std::uint64_t(h3) * s2 + std::uint64_t(h4) * s1;
        std::uint64_t d1 = std::uint64_t(h0) * r1 + std::uint64_t(h1) * r0 + std::uint64_t(h2) * s4 + std::uint64_t(h3) * s3 + std::uint64_t(h4) * s2;
        std::uint64_t d2 = std::uint64_t(h0) * r2 + std::uint64_t(h1) * r1 + std::uint64_t(h2) * r0 + std::uint64_t(h3) * s4 + std::uint64_t(h4) * s3;
        std::uint64_t d3 = std::uint64_t(h0) * r3 + std::uint64_t(h1) * r2 + std::uint64_t(h2) * r1 + std::uint64_t(h3) * r0 + std::uint64_t(h4) * s4;
        std::uint64_t d4 = std::uint64_t(h0) * r4 + std::uint64_t(h1) * r3 + std::uint64_t(h2) * r2 + std::uint64_t(h3) * r1 + std::uint64_t(h4) * r0;
        std::uint32_t c = std::uint32_t(d0 >> 26);
        h0 = std::uint32_t(d0) & 0x3ffffff;
        d1 += c;
        c = std::uint32_t(d1 >> 26);
        h1 = std::uint32_t(d1) & 0x3ffffff;
        d2 += c;
        c = std::uint32_t(d2 >> 26);
        h2 = std::uint32_t(d2) & 0x3ffffff;
        d3 += c;
        c = std::uint32_t(d3 >> 26);
        h3 = std::uint32_t(d3) & 0x3ffffff;
        d4 += c;
        c = std::uint32_t(d4 >> 26);
        h4 = std::uint32_t(d4) & 0x3ffffff;
        h0 += c * 5;
        c = h0 >> 26;
        h0 &= 0x3ffffff;
        h1 += c;
    };
    std::size_t at = 0;
    for (; at + 16 <= message.size(); at += 16) absorb(message.data() + at, 1u << 24);
    if (at < message.size()) {
        std::array<std::uint8_t, 16> last{};
        const std::size_t left = message.size() - at;
        std::memcpy(last.data(), message.data() + at, left);
        last[left] = 1;
        absorb(last.data(), 0);
    }
    std::uint32_t c = h1 >> 26;
    h1 &= 0x3ffffff;
    h2 += c;
    c = h2 >> 26;
    h2 &= 0x3ffffff;
    h3 += c;
    c = h3 >> 26;
    h3 &= 0x3ffffff;
    h4 += c;
    c = h4 >> 26;
    h4 &= 0x3ffffff;
    h0 += c * 5;
    c = h0 >> 26;
    h0 &= 0x3ffffff;
    h1 += c;
    std::uint32_t g0 = h0 + 5;
    c = g0 >> 26;
    g0 &= 0x3ffffff;
    std::uint32_t g1 = h1 + c;
    c = g1 >> 26;
    g1 &= 0x3ffffff;
    std::uint32_t g2 = h2 + c;
    c = g2 >> 26;
    g2 &= 0x3ffffff;
    std::uint32_t g3 = h3 + c;
    c = g3 >> 26;
    g3 &= 0x3ffffff;
    std::uint32_t g4 = h4 + c - (1u << 26);
    std::uint32_t mask = (g4 >> 31) - 1; // all ones when h >= p
    g0 &= mask;
    g1 &= mask;
    g2 &= mask;
    g3 &= mask;
    g4 &= mask;
    mask = ~mask;
    h0 = (h0 & mask) | g0;
    h1 = (h1 & mask) | g1;
    h2 = (h2 & mask) | g2;
    h3 = (h3 & mask) | g3;
    h4 = (h4 & mask) | g4;
    h0 = h0 | (h1 << 26);
    h1 = (h1 >> 6) | (h2 << 20);
    h2 = (h2 >> 12) | (h3 << 14);
    h3 = (h3 >> 18) | (h4 << 8);
    std::uint64_t f = std::uint64_t(h0) + load_le32(key.data() + 16);
    h0 = std::uint32_t(f);
    f = std::uint64_t(h1) + load_le32(key.data() + 20) + (f >> 32);
    h1 = std::uint32_t(f);
    f = std::uint64_t(h2) + load_le32(key.data() + 24) + (f >> 32);
    h2 = std::uint32_t(f);
    f = std::uint64_t(h3) + load_le32(key.data() + 28) + (f >> 32);
    h3 = std::uint32_t(f);
    std::array<std::uint8_t, 16> tag;
    store_le32(tag.data(), h0);
    store_le32(tag.data() + 4, h1);
    store_le32(tag.data() + 8, h2);
    store_le32(tag.data() + 12, h3);
    return tag;
}

namespace {

std::array<std::uint8_t, 16> aead_tag(const Key32& key, const std::array<std::uint8_t, 12>& nonce, ByteSpan header, ByteSpan ciphertext) {
    std::array<std::uint8_t, 64> first;
    chacha20_block(key, 0, nonce, first);
    Key32 one_time;
    std::memcpy(one_time.data(), first.data(), one_time.size());
    const auto padded = [](std::size_t size) { return (size + 15) / 16 * 16; };
    Bytes data(padded(header.size()) + padded(ciphertext.size()) + 16, 0);
    if (!header.empty()) std::memcpy(data.data(), header.data(), header.size());
    if (!ciphertext.empty()) std::memcpy(data.data() + padded(header.size()), ciphertext.data(), ciphertext.size());
    std::uint8_t* lengths = data.data() + data.size() - 16;
    const std::uint64_t header_size = header.size(), body_size = ciphertext.size();
    for (int i = 0; i < 8; ++i) {
        lengths[i] = std::uint8_t(header_size >> (8 * i));
        lengths[8 + i] = std::uint8_t(body_size >> (8 * i));
    }
    return poly1305(one_time, data);
}

} // namespace

std::array<std::uint8_t, 16> aead_seal(const Key32& key, const std::array<std::uint8_t, 12>& nonce, ByteSpan header, std::span<std::uint8_t> body) {
    chacha20_xor(key, 1, nonce, body);
    return aead_tag(key, nonce, header, body);
}

bool aead_open(const Key32& key, const std::array<std::uint8_t, 12>& nonce, ByteSpan header, std::span<std::uint8_t> body, ByteSpan tag) {
    if (tag.size() != TAG_BYTES) return false;
    const auto expected = aead_tag(key, nonce, header, body);
    std::uint8_t difference = 0;
    for (std::size_t i = 0; i < TAG_BYTES; ++i) difference |= std::uint8_t(expected[i] ^ tag[i]);
    if (difference != 0) return false;
    chacha20_xor(key, 1, nonce, body);
    return true;
}

namespace {

// Curve25519 field arithmetic on 16 limbs of 16 bits (TweetNaCl's, public domain).
using Field = std::array<std::int64_t, 16>;

void carry(Field& o) {
    for (int i = 0; i < 16; ++i) {
        o[i] += std::int64_t(1) << 16;
        const std::int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c * 65536;
    }
}

void select(Field& p, Field& q, std::int64_t swap) {
    const std::int64_t mask = ~(swap - 1);
    for (int i = 0; i < 16; ++i) {
        const std::int64_t t = mask & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

void pack(std::uint8_t* out, const Field& n) {
    Field m{}, t = n;
    carry(t);
    carry(t);
    carry(t);
    for (int j = 0; j < 2; ++j) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; ++i) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        const std::int64_t borrow = (m[15] >> 16) & 1;
        m[14] &= 0xffff;
        select(t, m, 1 - borrow);
    }
    for (int i = 0; i < 16; ++i) {
        out[2 * i] = std::uint8_t(t[i] & 0xff);
        out[2 * i + 1] = std::uint8_t(t[i] >> 8);
    }
}

Field unpack(const std::uint8_t* n) {
    Field o;
    for (int i = 0; i < 16; ++i) o[i] = n[2 * i] + (std::int64_t(n[2 * i + 1]) << 8);
    o[15] &= 0x7fff;
    return o;
}

Field add(const Field& a, const Field& b) {
    Field o;
    for (int i = 0; i < 16; ++i) o[i] = a[i] + b[i];
    return o;
}

Field sub(const Field& a, const Field& b) {
    Field o;
    for (int i = 0; i < 16; ++i) o[i] = a[i] - b[i];
    return o;
}

Field mul(const Field& a, const Field& b) {
    std::array<std::int64_t, 31> t{};
    for (int i = 0; i < 16; ++i)
        for (int j = 0; j < 16; ++j) t[i + j] += a[i] * b[j];
    for (int i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
    Field o;
    for (int i = 0; i < 16; ++i) o[i] = t[i];
    carry(o);
    carry(o);
    return o;
}

Field invert(const Field& in) {
    Field c = in;
    for (int a = 253; a >= 0; --a) {
        c = mul(c, c);
        if (a != 2 && a != 4) c = mul(c, in);
    }
    return c;
}

} // namespace

Key32 x25519(const Key32& scalar, const Key32& point) {
    Key32 z = scalar;
    z[31] = std::uint8_t((scalar[31] & 127) | 64);
    z[0] &= 248;
    const Field x = unpack(point.data());
    Field a{}, b = x, c{}, d{};
    a[0] = 1;
    d[0] = 1;
    Field k121665{};
    k121665[0] = 0xDB41;
    k121665[1] = 1;
    for (int i = 254; i >= 0; --i) {
        const std::int64_t r = (z[std::size_t(i >> 3)] >> (i & 7)) & 1;
        select(a, b, r);
        select(c, d, r);
        Field e = add(a, c);
        a = sub(a, c);
        c = add(b, d);
        b = sub(b, d);
        d = mul(e, e);
        const Field f = mul(a, a);
        a = mul(c, a);
        c = mul(b, e);
        e = add(a, c);
        a = sub(a, c);
        b = mul(a, a);
        c = sub(d, f);
        a = mul(c, k121665);
        a = add(a, d);
        c = mul(c, a);
        a = mul(d, f);
        d = mul(b, x);
        b = mul(e, e);
        select(a, b, r);
        select(c, d, r);
    }
    const Field result = mul(a, invert(c));
    Key32 out;
    pack(out.data(), result);
    return out;
}

Key32 x25519_base(const Key32& scalar) {
    Key32 base{};
    base[0] = 9;
    return x25519(scalar, base);
}

bool random_bytes(std::span<std::uint8_t> out) {
#ifdef _WIN32
    return BCryptGenRandom(nullptr, out.data(), static_cast<ULONG>(out.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0;
#else
    try {
        std::random_device device;
        for (std::uint8_t& byte : out) byte = std::uint8_t(device());
        return true;
    } catch (...) {
        return false;
    }
#endif
}

std::string to_hex(ByteSpan bytes) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string hex;
    hex.reserve(bytes.size() * 2);
    for (const std::uint8_t byte : bytes) {
        hex.push_back(digits[byte >> 4]);
        hex.push_back(digits[byte & 15]);
    }
    return hex;
}

std::optional<Key32> key_from_hex(std::string_view hex) {
    while (!hex.empty() && (hex.front() == ' ' || hex.front() == '\t' || hex.front() == '\r' || hex.front() == '\n')) hex.remove_prefix(1);
    while (!hex.empty() && (hex.back() == ' ' || hex.back() == '\t' || hex.back() == '\r' || hex.back() == '\n')) hex.remove_suffix(1);
    if (hex.size() != 64) return std::nullopt;
    const auto digit = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    Key32 key;
    for (std::size_t i = 0; i < key.size(); ++i) {
        const int high = digit(hex[2 * i]), low = digit(hex[2 * i + 1]);
        if (high < 0 || low < 0) return std::nullopt;
        key[i] = std::uint8_t(high * 16 + low);
    }
    return key;
}

std::optional<Build> Build::from_hex(std::string_view hex) {
    const auto secret = key_from_hex(hex);
    if (!secret) return std::nullopt;
    return Build(*secret);
}

std::optional<Build> Build::release(std::string_view release_key, std::string_view version) {
    const auto parsed = key_from_hex(release_key);
    if (!parsed) return std::nullopt;
    const std::string key = to_hex(*parsed); // trimmed and lowercase, as release_key::parse gives it
    Sha256 hash;
    hash.update(std::string_view("skate2 release build\0", 21));
    hash.update(key);
    hash.update(std::string_view("\0", 1));
    hash.update(version);
    return Build(hash.finish());
}

bool Build::is_development() const {
    return std::all_of(secret_.begin(), secret_.end(), [](std::uint8_t byte) { return byte == 0; });
}

std::string Build::id() const {
    Sha256 hash;
    hash.update(std::string_view("skate2 build id"));
    hash.update(secret_);
    const Key32 digest = hash.finish();
    return to_hex(ByteSpan(digest.data(), 4));
}

std::array<std::uint8_t, PROOF_BYTES> Build::proof(std::string_view label, std::initializer_list<ByteSpan> parts) const {
    // HMAC over the label and the parts in order.
    std::array<std::uint8_t, 64> inner_pad, outer_pad;
    for (std::size_t i = 0; i < 64; ++i) {
        const std::uint8_t byte = i < secret_.size() ? secret_[i] : std::uint8_t(0);
        inner_pad[i] = byte ^ 0x36;
        outer_pad[i] = byte ^ 0x5c;
    }
    Sha256 inner;
    inner.update(inner_pad);
    inner.update(label);
    for (const ByteSpan part : parts) inner.update(part);
    const Key32 inner_hash = inner.finish();
    Sha256 outer;
    outer.update(outer_pad);
    outer.update(inner_hash);
    const Key32 full = outer.finish();
    std::array<std::uint8_t, PROOF_BYTES> out;
    std::memcpy(out.data(), full.data(), out.size());
    return out;
}

namespace {

bool same_proof(const std::array<std::uint8_t, PROOF_BYTES>& expected, ByteSpan proof) {
    if (proof.size() != PROOF_BYTES) return false;
    std::uint8_t difference = 0;
    for (std::size_t i = 0; i < PROOF_BYTES; ++i) difference |= std::uint8_t(expected[i] ^ proof[i]);
    return difference == 0;
}

} // namespace

std::array<std::uint8_t, PROOF_BYTES> Build::connect_proof(std::uint64_t nonce, const Key32& client) const {
    std::array<std::uint8_t, 8> nonce_bytes;
    store_be64(nonce_bytes.data(), nonce);
    return proof("skate2 connect", {nonce_bytes, client});
}

bool Build::verify_connect(std::uint64_t nonce, const Key32& client, ByteSpan proof_bytes) const {
    return same_proof(connect_proof(nonce, client), proof_bytes);
}

std::array<std::uint8_t, PROOF_BYTES> Build::accept_proof(std::uint64_t nonce, std::uint32_t connection, const Key32& client, const Key32& server) const {
    std::array<std::uint8_t, 8> nonce_bytes;
    store_be64(nonce_bytes.data(), nonce);
    std::array<std::uint8_t, 4> connection_bytes;
    store_be32(connection_bytes.data(), connection);
    return proof("skate2 accept", {nonce_bytes, connection_bytes, client, server});
}

bool Build::verify_accept(std::uint64_t nonce, std::uint32_t connection, const Key32& client, const Key32& server, ByteSpan proof_bytes) const {
    return same_proof(accept_proof(nonce, connection, client, server), proof_bytes);
}

std::optional<Handshake> Handshake::create() {
    Key32 secret;
    if (!random_bytes(secret)) return std::nullopt;
    return from_secret(secret);
}

Handshake Handshake::from_secret(const Key32& secret) {
    Handshake handshake;
    handshake.secret_ = secret;
    handshake.public_ = x25519_base(secret);
    return handshake;
}

std::optional<Key32> Handshake::agree(const Key32& other) const {
    const Key32 shared = x25519(secret_, other);
    std::uint8_t any = 0;
    for (const std::uint8_t byte : shared) any |= byte;
    if (any == 0) return std::nullopt;
    return shared;
}

namespace {

// The two directions' keys (client to server, server to client) of one exchange, salted with the build's secret.
std::pair<Key32, Key32> derive(const Build& build, const Key32& shared, std::uint64_t nonce, std::uint32_t connection, const Key32& client, const Key32& server) {
    static constexpr std::string_view label = "skate2 session keys";
    Bytes info;
    info.reserve(label.size() + 8 + 4 + 2 * KEY_BYTES);
    info.insert(info.end(), label.begin(), label.end());
    std::array<std::uint8_t, 12> numbers;
    store_be64(numbers.data(), nonce);
    store_be32(numbers.data() + 8, connection);
    info.insert(info.end(), numbers.begin(), numbers.end());
    info.insert(info.end(), client.begin(), client.end());
    info.insert(info.end(), server.begin(), server.end());
    std::array<std::uint8_t, 64> keys;
    hkdf_sha256(build.secret(), shared, info, keys);
    Key32 to_server, to_client;
    std::memcpy(to_server.data(), keys.data(), 32);
    std::memcpy(to_client.data(), keys.data() + 32, 32);
    return {to_server, to_client};
}

std::array<std::uint8_t, 12> counter_nonce(std::uint32_t counter) {
    std::array<std::uint8_t, 12> nonce{};
    store_be32(nonce.data(), counter);
    return nonce;
}

constexpr std::uint32_t replay_window = 128;

} // namespace

std::optional<Session> Session::client(const Build& build, const Handshake& handshake, const Key32& server, std::uint64_t nonce, std::uint32_t connection) {
    const auto shared = handshake.agree(server);
    if (!shared) return std::nullopt;
    const auto [to_server, to_client] = derive(build, *shared, nonce, connection, handshake.public_key(), server);
    return Session(to_server, to_client);
}

std::optional<Session> Session::server(const Build& build, const Handshake& handshake, const Key32& client, std::uint64_t nonce, std::uint32_t connection) {
    const auto shared = handshake.agree(client);
    if (!shared) return std::nullopt;
    const auto [to_server, to_client] = derive(build, *shared, nonce, connection, client, handshake.public_key());
    return Session(to_client, to_server);
}

std::optional<Bytes> Session::seal(ByteSpan datagram, std::size_t clear) {
    if (sent_ == 0xffffffffu) return std::nullopt;
    const std::uint32_t counter = sent_++;
    clear = std::min(clear, datagram.size());
    Bytes sealed;
    sealed.reserve(datagram.size() + SEAL_BYTES);
    sealed.insert(sealed.end(), datagram.begin(), datagram.begin() + std::ptrdiff_t(clear));
    sealed.resize(clear + 4);
    store_be32(sealed.data() + clear, counter);
    const std::size_t authenticated = sealed.size();
    sealed.insert(sealed.end(), datagram.begin() + std::ptrdiff_t(clear), datagram.end());
    const auto tag = aead_seal(seal_, counter_nonce(counter), ByteSpan(sealed.data(), authenticated), std::span<std::uint8_t>(sealed.data() + authenticated, sealed.size() - authenticated));
    sealed.insert(sealed.end(), tag.begin(), tag.end());
    return sealed;
}

std::optional<Bytes> Session::open(ByteSpan datagram, std::size_t clear) {
    if (datagram.size() < clear + SEAL_BYTES) return std::nullopt;
    const std::uint8_t* p = datagram.data() + clear;
    const std::uint32_t counter = (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) | (std::uint32_t(p[2]) << 8) | std::uint32_t(p[3]);
    if (!fresh(counter)) return std::nullopt;
    const std::size_t body_at = clear + 4;
    const std::size_t body_size = datagram.size() - body_at - TAG_BYTES;
    Bytes plain(datagram.begin() + std::ptrdiff_t(body_at), datagram.begin() + std::ptrdiff_t(body_at + body_size));
    if (!aead_open(open_, counter_nonce(counter), datagram.first(body_at), plain, datagram.last(TAG_BYTES))) return std::nullopt;
    mark(counter);
    return plain;
}

bool Session::fresh(std::uint32_t counter) const {
    if (highest_ && counter <= *highest_) {
        const std::uint32_t age = *highest_ - counter;
        if (age >= replay_window) return false;
        const std::uint64_t word = age < 64 ? window_lo_ : window_hi_;
        return (word & (std::uint64_t(1) << (age & 63))) == 0;
    }
    return true;
}

void Session::mark(std::uint32_t counter) {
    if (highest_ && counter <= *highest_) {
        const std::uint32_t age = *highest_ - counter;
        if (age < 64) window_lo_ |= std::uint64_t(1) << age;
        else window_hi_ |= std::uint64_t(1) << (age - 64);
        return;
    }
    const std::uint32_t shift = highest_ ? counter - *highest_ : replay_window;
    if (shift >= replay_window) {
        window_lo_ = 0;
        window_hi_ = 0;
    } else if (shift >= 64) {
        window_hi_ = window_lo_ << (shift - 64);
        window_lo_ = 0;
    } else if (shift > 0) {
        window_hi_ = (window_hi_ << shift) | (window_lo_ >> (64 - shift));
        window_lo_ <<= shift;
    }
    window_lo_ |= 1;
    highest_ = counter;
}

} // namespace skate3::online
