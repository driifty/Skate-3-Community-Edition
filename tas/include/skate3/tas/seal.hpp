// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== TAS ==== The lock (HOST, Community Edition; docs/TAS.md "The lock", research/TAS.md).
//
// The TAS core is in the repository and in skate 3.exe only as a SEALED file: AES-256-GCM of the core DLL under a key that exists
// only in the TAS mod. This file is the whole of how it is sealed and opened; it is public on purpose (the user, 2026-12-02: "the
// encryption of the tas tooling must be able to be seen but without the rsa key its impossible to use").
//
// A sealed file (little endian):
//   0  "S3TASCOR"            8 bytes
//   8  u32 version           kSealVersion
//   12 u32 abi               the core's S3TAS_ABI_VERSION (core_abi.h)
//   16 u8  key_id[8]         SHA-256("s3tas key id\0" + key)[0..8): says which key opens it, nothing of the key
//   24 u8  nonce[12]         HMAC-SHA256(key, "s3tas nonce\0" + DLL)[0..12): the same DLL seals to the same bytes (no git churn),
//                            another DLL to another nonce
//   36 u32 0
//   40 u64 size              the DLL's bytes
//   48 the DLL encrypted (AES-256-GCM; associated data: bytes 0..48), then its 16-byte tag
// A key file (the mod's mod/tas.s3taskey): "S3TASKEY 1", a newline, the key as 64 hex digits, a newline.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skate3::tas {

using Key = std::array<std::uint8_t, 32>;
using KeyId = std::array<std::uint8_t, 8>;
inline constexpr std::uint32_t kSealVersion = 1;
inline constexpr std::size_t kSealHeaderBytes = 48;
inline constexpr std::size_t kSealTagBytes = 16;

struct SealedHeader {
    std::uint32_t version = 0, abi = 0;
    KeyId key_id{};
    std::array<std::uint8_t, 12> nonce{};
    std::uint64_t size = 0;
};

// nullopt: not a sealed file (wrong magic or too short).
std::optional<SealedHeader> read_sealed_header(std::span<const std::uint8_t> sealed);
KeyId key_id(const Key&);
std::string key_id_text(const KeyId&); // 16 hex digits

std::vector<std::uint8_t> seal(const Key&, std::span<const std::uint8_t> plain, std::uint32_t abi);

enum class OpenResult { ok, not_sealed, other_version, other_key, damaged };
OpenResult open_sealed(const Key&, std::span<const std::uint8_t> sealed, std::vector<std::uint8_t>& plain, SealedHeader* header = nullptr);
const char* describe(OpenResult);

std::optional<Key> parse_key_file(std::string_view text);
std::string key_file_text(const Key&);
bool random_key(Key&);

// The pieces, for tests and the tools.
std::array<std::uint8_t, 32> sha256(std::span<const std::uint8_t>);
std::array<std::uint8_t, 32> hmac_sha256(std::span<const std::uint8_t> key, std::span<const std::uint8_t> data);

} // namespace skate3::tas
