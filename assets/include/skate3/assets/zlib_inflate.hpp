#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace skate3::assets {

// Decompresses one complete zlib stream (RFC 1950 header, DEFLATE body, Adler-32 trailer).
// Throws std::runtime_error (message prefixed "zlib: ") on a bad header, corrupt DEFLATE data,
// truncated input, trailing bytes, a size other than expected_size, or an Adler-32 mismatch.
std::vector<std::uint8_t> zlib_decompress(std::span<const std::uint8_t> input, std::size_t expected_size);

// A raw DEFLATE stream (RFC 1951, e.g. a zip entry) of exactly expected_size bytes; trailing bytes are ignored. Throws like
// zlib_decompress.
std::vector<std::uint8_t> inflate_raw(std::span<const std::uint8_t> input, std::size_t expected_size);

std::uint32_t adler32(std::span<const std::uint8_t> bytes);

} // namespace skate3::assets
