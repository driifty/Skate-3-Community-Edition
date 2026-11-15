#pragma once
// Online play: the connection's encryption, as the Skate 2 Rust port's server speaks it
// (skate2-net `crypto.rs`; research/ONLINE.md). A client and the server agree on fresh keys for every connection
// (X25519); the build's secret keys the handshake's proofs (HMAC-SHA256) and salts the key derivation (HKDF-SHA256);
// every datagram after the handshake is sealed with ChaCha20-Poly1305.
//
// The primitives are written out here (SHA-256, HMAC, HKDF, ChaCha20, Poly1305, X25519: RFC 6234, 2104, 5869, 8439,
// 7748) so the game needs no crypto library; online_net_tests checks each against its RFC's test vectors.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::online {

using Bytes = std::vector<std::uint8_t>;
using ByteSpan = std::span<const std::uint8_t>;
using Key32 = std::array<std::uint8_t, 32>;

inline constexpr std::size_t KEY_BYTES = 32;   // a handshake key on the wire
inline constexpr std::size_t PROOF_BYTES = 16; // a handshake proof
inline constexpr std::size_t TAG_BYTES = 16;
inline constexpr std::size_t SEAL_BYTES = 4 + TAG_BYTES; // what sealing adds to a datagram: its counter and its tag

class Sha256 {
public:
    Sha256();
    void update(ByteSpan data);
    void update(std::string_view text) { update(ByteSpan(reinterpret_cast<const std::uint8_t*>(text.data()), text.size())); }
    Key32 finish();

private:
    void block(const std::uint8_t* chunk);
    std::array<std::uint32_t, 8> state_;
    std::array<std::uint8_t, 64> buffer_{};
    std::uint64_t length_ = 0;
    std::size_t used_ = 0;
};

Key32 sha256(ByteSpan data);
Key32 hmac_sha256(ByteSpan key, std::initializer_list<ByteSpan> parts);
// HKDF-SHA256 (extract with `salt`, expand with `info`) filling `out` (at most 255 * 32 bytes).
void hkdf_sha256(ByteSpan salt, ByteSpan input, ByteSpan info, std::span<std::uint8_t> out);
// ChaCha20 (RFC 8439): `data` XORed with the key stream from block `counter`.
void chacha20_xor(const Key32& key, std::uint32_t counter, const std::array<std::uint8_t, 12>& nonce, std::span<std::uint8_t> data);
std::array<std::uint8_t, 16> poly1305(const Key32& key, ByteSpan message);
// ChaCha20-Poly1305 (RFC 8439 2.8): encrypts `body` in place and returns the tag over `header` and the ciphertext.
std::array<std::uint8_t, 16> aead_seal(const Key32& key, const std::array<std::uint8_t, 12>& nonce, ByteSpan header, std::span<std::uint8_t> body);
// The reverse: false (and `body` untouched) when the tag does not match.
bool aead_open(const Key32& key, const std::array<std::uint8_t, 12>& nonce, ByteSpan header, std::span<std::uint8_t> body, ByteSpan tag);
// X25519 (RFC 7748): `scalar` (clamped here) times `point`.
Key32 x25519(const Key32& scalar, const Key32& point);
Key32 x25519_base(const Key32& scalar);
// Bytes from the system's random source; false when it fails.
bool random_bytes(std::span<std::uint8_t> out);

std::string to_hex(ByteSpan bytes);
std::optional<Key32> key_from_hex(std::string_view hex);

// A build of the Skate 2 Rust port: the secret its build script made. The server takes only clients of its own build.
class Build {
public:
    constexpr Build() = default; // the development build (all zero): matches no release server
    explicit constexpr Build(const Key32& secret) : secret_(secret) {}
    static std::optional<Build> from_hex(std::string_view hex);
    // A release's secret: SHA-256 of "skate2 release build\0", the release key (64 lowercase hex digits), "\0" and
    // the workspace version (`apps/build_secret.rs`).
    static std::optional<Build> release(std::string_view release_key, std::string_view version);

    bool is_development() const;
    // A short name of the build for logs, which says nothing of its secret (the server prints the same at start).
    std::string id() const;
    const Key32& secret() const { return secret_; }

    std::array<std::uint8_t, PROOF_BYTES> connect_proof(std::uint64_t nonce, const Key32& client) const;
    bool verify_accept(std::uint64_t nonce, std::uint32_t connection, const Key32& client, const Key32& server, ByteSpan proof) const;
    // The server's side, for the loopback tests.
    bool verify_connect(std::uint64_t nonce, const Key32& client, ByteSpan proof) const;
    std::array<std::uint8_t, PROOF_BYTES> accept_proof(std::uint64_t nonce, std::uint32_t connection, const Key32& client, const Key32& server) const;

private:
    std::array<std::uint8_t, PROOF_BYTES> proof(std::string_view label, std::initializer_list<ByteSpan> parts) const;
    Key32 secret_{};
};

// One side's key pair for a connection's exchange.
class Handshake {
public:
    static std::optional<Handshake> create();          // fresh from the system's random source
    static Handshake from_secret(const Key32& secret); // tests
    const Key32& public_key() const { return public_; }
    // The shared secret with the other side's key; nullopt for a key that leaves nothing secret.
    std::optional<Key32> agree(const Key32& other) const;

private:
    Key32 secret_{};
    Key32 public_{};
};

// An established connection's keys, one each way, its send counter and its replay window.
class Session {
public:
    static std::optional<Session> client(const Build& build, const Handshake& handshake, const Key32& server, std::uint64_t nonce, std::uint32_t connection);
    static std::optional<Session> server(const Build& build, const Handshake& handshake, const Key32& client, std::uint64_t nonce, std::uint32_t connection);
    Session(const Key32& seal, const Key32& open) : seal_(seal), open_(open) {}

    // The datagram sealed: its first `clear` bytes stay readable and are authenticated, its counter follows them,
    // then the rest encrypted, then the tag. nullopt once the counter is spent.
    std::optional<Bytes> seal(ByteSpan datagram, std::size_t clear);
    // A sealed datagram's plaintext after its counter; nullopt for one that is not this connection's, was altered,
    // or was opened before.
    std::optional<Bytes> open(ByteSpan datagram, std::size_t clear);

private:
    bool fresh(std::uint32_t counter) const;
    void mark(std::uint32_t counter);

    Key32 seal_{};
    Key32 open_{};
    std::uint32_t sent_ = 0;
    std::optional<std::uint32_t> highest_;
    // Bit n: the counter `highest - n` was opened (a window of 128).
    std::uint64_t window_lo_ = 0;
    std::uint64_t window_hi_ = 0;
};

} // namespace skate3::online
