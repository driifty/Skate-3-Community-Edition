// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// ==== saves ==== Baseline JPEG for the content saves (content_save.hpp): the 160 x 90 thumbnail in every <id>.H, the 1152 x 640
// screenshot in a skate.Park body and the photo bodies. Written from ITU-T T.81 alone (no third-party code).
//   encode_jpeg: sequential DCT, Huffman, 8-bit; JFIF APP0; the Annex K quantisation tables scaled by the IJG quality rule; the
//                Annex K.3 standard Huffman tables; YCbCr 4:2:0 (default), 4:4:4 or grayscale; no restart markers by default.
//   decode_jpeg: baseline (SOF0) and extended-Huffman (SOF1) sequential streams, 8-bit, 1 or 3 components, sampling factors 1 or 2
//                per axis, interleaved or single-component scans, restart intervals (DRI / RSTn), JFIF YCbCr or Adobe RGB.
//                Throws std::runtime_error on progressive, lossless, hierarchical or arithmetic-coded streams and on malformed
//                or truncated input.
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace skate3::assets {

struct JpegImage {
    std::uint32_t width{}, height{};
    std::vector<std::uint8_t> rgba; // width * height * 4, rows top down (decode sets alpha 255; encode ignores it)
};

enum class JpegSampling : std::uint8_t { ycbcr420, ycbcr444, gray };
struct JpegEncodeOptions {
    JpegSampling sampling = JpegSampling::ycbcr420;
    std::uint16_t restart_interval = 0; // MCUs per restart interval; 0 = none (what encode_jpeg_under writes)
};
// quality 1..100 (clamped), the IJG scale: 50 = the Annex K tables as printed, 100 = all ones. Throws std::invalid_argument on an
// empty image, a side over 65535 or a short rgba buffer.
std::vector<std::uint8_t> encode_jpeg(const JpegImage&, int quality, const JpegEncodeOptions& = {});

// The game's size-limit loop (RECOVERED, TU3 0x82716B98 / 0x82716CA8): encode at quality 75, then 65, 55, ... down to 5
// (q -= 10), keeping the first result smaller than `limit`; when none fits, the last (quality 5) attempt is returned.
std::vector<std::uint8_t> encode_jpeg_under(const JpegImage&, std::size_t limit);
inline constexpr std::size_t kJpegThumbnailLimit = 15360;   // RECOVERED (same functions): the .H thumbnail
inline constexpr std::size_t kJpegScreenshotLimit = 153600; // RECOVERED (same functions): a skate.Park screenshot

JpegImage decode_jpeg(std::span<const std::uint8_t> jpeg);

// HOST: the port's own resampler for the 160 x 90 thumbnail (how TU3 shrinks its screenshot is not recovered). Per axis: a box
// filter (each source pixel weighted by its overlap with the output pixel) when shrinking, centred linear interpolation when
// growing. Throws std::invalid_argument on an empty or short source or a zero target size.
JpegImage resize_bilinear(const JpegImage&, std::uint32_t width, std::uint32_t height);

} // namespace skate3::assets
