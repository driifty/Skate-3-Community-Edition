// SPDX-License-Identifier: GPL-3.0-only
// ==== TAS ==== The lock: sealing and opening the TAS core (seal.hpp). Windows' own cryptography (bcrypt), as map packs.
#include "skate3/tas/seal.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <cstring>

namespace skate3::tas {
namespace {

constexpr char kMagic[8] = {'S', '3', 'T', 'A', 'S', 'C', 'O', 'R'};

struct Provider {
    BCRYPT_ALG_HANDLE handle = nullptr;
    Provider(LPCWSTR algorithm, ULONG flags) { if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&handle, algorithm, nullptr, flags))) handle = nullptr; }
    ~Provider() { if (handle) BCryptCloseAlgorithmProvider(handle, 0); }
    Provider(const Provider&) = delete;
    Provider& operator=(const Provider&) = delete;
};

std::array<std::uint8_t, 32> hash_parts(std::initializer_list<std::span<const std::uint8_t>> parts, std::span<const std::uint8_t> hmac_key) {
    std::array<std::uint8_t, 32> out{};
    Provider provider(BCRYPT_SHA256_ALGORITHM, hmac_key.empty() ? 0 : BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (!provider.handle) return out;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (!BCRYPT_SUCCESS(BCryptCreateHash(provider.handle, &hash, nullptr, 0, const_cast<PUCHAR>(hmac_key.data()), static_cast<ULONG>(hmac_key.size()), 0)))
        return out;
    for (const auto& part : parts)
        for (std::size_t at = 0; at < part.size(); at += 1u << 30) {
            const auto n = (std::min<std::size_t>)(part.size() - at, 1u << 30);
            BCryptHashData(hash, const_cast<PUCHAR>(part.data() + at), static_cast<ULONG>(n), 0);
        }
    BCryptFinishHash(hash, out.data(), static_cast<ULONG>(out.size()), 0);
    BCryptDestroyHash(hash);
    return out;
}

std::span<const std::uint8_t> text_bytes(std::string_view s) { return {reinterpret_cast<const std::uint8_t*>(s.data()), s.size()}; }

struct GcmKey {
    Provider provider{BCRYPT_AES_ALGORITHM, 0};
    BCRYPT_KEY_HANDLE handle = nullptr;
    explicit GcmKey(const Key& secret) {
        if (!provider.handle) return;
        if (!BCRYPT_SUCCESS(BCryptSetProperty(provider.handle, BCRYPT_CHAINING_MODE, reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_GCM)),
                                              sizeof(BCRYPT_CHAIN_MODE_GCM), 0)) ||
            !BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(provider.handle, &handle, nullptr, 0, const_cast<PUCHAR>(secret.data()), 32, 0)))
            handle = nullptr;
    }
    ~GcmKey() { if (handle) BCryptDestroyKey(handle); }
    GcmKey(const GcmKey&) = delete;
    GcmKey& operator=(const GcmKey&) = delete;
};

void put32(std::uint8_t* p, std::uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (8 * i)); }
void put64(std::uint8_t* p, std::uint64_t v) { for (int i = 0; i < 8; ++i) p[i] = static_cast<std::uint8_t>(v >> (8 * i)); }
std::uint32_t get32(const std::uint8_t* p) { std::uint32_t v = 0; for (int i = 3; i >= 0; --i) v = (v << 8) | p[i]; return v; }
std::uint64_t get64(const std::uint8_t* p) { std::uint64_t v = 0; for (int i = 7; i >= 0; --i) v = (v << 8) | p[i]; return v; }

int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

} // namespace

std::array<std::uint8_t, 32> sha256(std::span<const std::uint8_t> data) { return hash_parts({data}, {}); }
std::array<std::uint8_t, 32> hmac_sha256(std::span<const std::uint8_t> key, std::span<const std::uint8_t> data) { return hash_parts({data}, key); }

KeyId key_id(const Key& key) {
    static constexpr char label[] = "s3tas key id"; // with its terminating zero
    const auto h = hash_parts({std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(label), sizeof label), std::span<const std::uint8_t>(key)}, {});
    KeyId id{};
    std::copy_n(h.begin(), id.size(), id.begin());
    return id;
}

std::string key_id_text(const KeyId& id) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out;
    for (const auto b : id) { out += digits[b >> 4]; out += digits[b & 15]; }
    return out;
}

std::optional<SealedHeader> read_sealed_header(std::span<const std::uint8_t> sealed) {
    if (sealed.size() < kSealHeaderBytes + kSealTagBytes || std::memcmp(sealed.data(), kMagic, sizeof kMagic) != 0) return std::nullopt;
    SealedHeader h;
    h.version = get32(sealed.data() + 8);
    h.abi = get32(sealed.data() + 12);
    std::copy_n(sealed.data() + 16, 8, h.key_id.begin());
    std::copy_n(sealed.data() + 24, 12, h.nonce.begin());
    h.size = get64(sealed.data() + 40);
    return h;
}

std::vector<std::uint8_t> seal(const Key& key, std::span<const std::uint8_t> plain, std::uint32_t abi) {
    std::vector<std::uint8_t> out(kSealHeaderBytes + plain.size() + kSealTagBytes);
    std::memcpy(out.data(), kMagic, sizeof kMagic);
    put32(out.data() + 8, kSealVersion);
    put32(out.data() + 12, abi);
    const auto id = key_id(key);
    std::copy(id.begin(), id.end(), out.begin() + 16);
    static constexpr char label[] = "s3tas nonce";
    const auto mac = hash_parts({std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(label), sizeof label), plain}, std::span<const std::uint8_t>(key));
    std::copy_n(mac.begin(), 12, out.begin() + 24);
    put32(out.data() + 36, 0);
    put64(out.data() + 40, plain.size());

    GcmKey gcm(key);
    if (!gcm.handle || plain.size() > 0xFFFFFFF0u) return {};
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = out.data() + 24;
    info.cbNonce = 12;
    info.pbAuthData = out.data();
    info.cbAuthData = static_cast<ULONG>(kSealHeaderBytes);
    info.pbTag = out.data() + kSealHeaderBytes + plain.size();
    info.cbTag = static_cast<ULONG>(kSealTagBytes);
    std::uint8_t none = 0;
    ULONG written = 0;
    if (!BCRYPT_SUCCESS(BCryptEncrypt(gcm.handle, plain.empty() ? &none : const_cast<PUCHAR>(plain.data()), static_cast<ULONG>(plain.size()), &info, nullptr, 0,
                                      plain.empty() ? &none : out.data() + kSealHeaderBytes, static_cast<ULONG>(plain.size()), &written, 0)))
        return {};
    return out;
}

OpenResult open_sealed(const Key& key, std::span<const std::uint8_t> sealed, std::vector<std::uint8_t>& plain, SealedHeader* header_out) {
    plain.clear();
    const auto header = read_sealed_header(sealed);
    if (!header) return OpenResult::not_sealed;
    if (header_out) *header_out = *header;
    if (header->version != kSealVersion) return OpenResult::other_version;
    if (header->key_id != key_id(key)) return OpenResult::other_key;
    if (header->size != sealed.size() - kSealHeaderBytes - kSealTagBytes) return OpenResult::damaged;
    GcmKey gcm(key);
    if (!gcm.handle) return OpenResult::damaged;
    const std::size_t n = static_cast<std::size_t>(header->size);
    std::vector<std::uint8_t> out(n);
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = const_cast<PUCHAR>(sealed.data() + 24);
    info.cbNonce = 12;
    info.pbAuthData = const_cast<PUCHAR>(sealed.data());
    info.cbAuthData = static_cast<ULONG>(kSealHeaderBytes);
    info.pbTag = const_cast<PUCHAR>(sealed.data() + kSealHeaderBytes + n);
    info.cbTag = static_cast<ULONG>(kSealTagBytes);
    std::uint8_t none = 0;
    ULONG written = 0;
    if (!BCRYPT_SUCCESS(BCryptDecrypt(gcm.handle, n ? const_cast<PUCHAR>(sealed.data() + kSealHeaderBytes) : &none, static_cast<ULONG>(n), &info, nullptr, 0,
                                      n ? out.data() : &none, static_cast<ULONG>(n), &written, 0)))
        return OpenResult::damaged;
    plain = std::move(out);
    return OpenResult::ok;
}

const char* describe(OpenResult r) {
    switch (r) {
    case OpenResult::ok: return "opened";
    case OpenResult::not_sealed: return "this game has no TAS core";
    case OpenResult::other_version: return "the TAS core is sealed in a way this game does not read";
    case OpenResult::other_key: return "the installed TAS mod's key is for another version of the TAS tools";
    case OpenResult::damaged: return "the TAS core or the TAS mod's key is damaged";
    }
    return "unknown";
}

std::optional<Key> parse_key_file(std::string_view text) {
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF)
        text.remove_prefix(3); // a UTF-8 mark from a text editor
    constexpr std::string_view head = "S3TASKEY 1";
    if (text.substr(0, head.size()) != head) return std::nullopt;
    text.remove_prefix(head.size());
    Key key{};
    std::size_t digits = 0;
    for (const char c : text) {
        if (c == '\r' || c == '\n' || c == ' ' || c == '\t') { if (digits == 64) break; continue; }
        const int v = hex_value(c);
        if (v < 0 || digits >= 64) return std::nullopt;
        key[digits / 2] = static_cast<std::uint8_t>(key[digits / 2] | (digits % 2 ? v : v << 4));
        ++digits;
    }
    if (digits != 64) return std::nullopt;
    return key;
}

std::string key_file_text(const Key& key) {
    static constexpr char digits[] = "0123456789abcdef";
    std::string out = "S3TASKEY 1\n";
    for (const auto b : key) { out += digits[b >> 4]; out += digits[b & 15]; }
    out += '\n';
    return out;
}

bool random_key(Key& key) {
    return BCRYPT_SUCCESS(BCryptGenRandom(nullptr, key.data(), static_cast<ULONG>(key.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
}

} // namespace skate3::tas
