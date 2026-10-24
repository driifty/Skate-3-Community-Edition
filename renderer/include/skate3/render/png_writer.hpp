#pragma once
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

// Minimal dependency-free PNG encoder (8-bit RGBA, zlib "stored" blocks) for
// viewer screenshots. Output is valid but uncompressed.
namespace skate3::render {

std::uint32_t crc32(std::span<const std::uint8_t>);
std::vector<std::uint8_t> encode_png_rgba(std::span<const std::uint8_t> rgba, std::uint32_t width, std::uint32_t height);
void write_png_rgba(const std::filesystem::path&, std::span<const std::uint8_t> rgba, std::uint32_t width, std::uint32_t height);

} // namespace skate3::render
