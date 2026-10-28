#pragma once
// SHA-256 source identity for private bank bytes (FIPS 180-4), port of the
// Rust reference skate-data sha256.rs. File-integrity bookkeeping only,
// separate from game arithmetic.
#include <cstdint>
#include <span>
#include <string>

namespace skate3::anim {

// Lowercase hexadecimal digest (64 characters).
std::string sha256_hex(std::span<const std::uint8_t> bytes);

} // namespace skate3::anim
