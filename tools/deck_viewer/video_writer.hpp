#pragma once
// ==== demo render ==== a demo played back into a video file (research/DEMO_FILES.md "Rendering a demo").
//
// HOST feature, not a port of anything in TU3. The game hands over one RGBA8 image per video frame (already the finished
// picture: tone curve, colour grade, HUD); this writes them as an .mp4 at an exact frame rate. Nothing here knows about the
// clock: a frame is 1 / fps of video however long it took to draw.
//
// Encoders, tried in this order for "auto":
//   h264    Windows' own H.264 encoder through Media Foundation (the graphics card's encoder when there is one, else the
//           software one). Always there on Windows 10 / 11; the software one stops at 4K and at H.264 level 5.2.
//   hevc    Windows' H.265 encoder (graphics card or software), for sizes / rates H.264 refuses.
//   ffmpeg  an ffmpeg.exe the player has (beside the game's exe, or on PATH; SKATE3_FFMPEG names another): libx264 at a
//           constant quality. Better pictures per megabyte, any size and rate; the container follows the file's extension.
// The colours are BT.709, limited range, tagged as such.
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace skate3::viewer::video {

struct Settings {
    std::filesystem::path file;          // the video (.mp4)
    std::uint32_t width = 0, height = 0; // of the frames given; an odd size loses its last column / row (4:2:0 video)
    std::uint32_t fps = 60;
    int quality = 0;                     // 1..100 (constant quality: the file is as large as the picture needs); 0: default_quality
    double megabits = 0.0;               // per second: a fixed rate instead of a quality; 0: by quality
    std::string encoder = "auto";        // auto | h264 | software (H.264 without the graphics card) | hevc | ffmpeg
};

// The quality a video is written at when none is asked for (measured against a near-lossless copy of the same frames:
// research/DEMO_FILES.md).
inline constexpr int default_quality = 60;
// The rate an encoder that cannot work by quality is given: 0.15 bits a pixel (a fast, detailed game picture at a fixed
// rate needs far more than a film does).
double default_megabits(std::uint32_t width, std::uint32_t height, std::uint32_t fps);

// RGBA8 (top row first, `source_stride` bytes a row) -> NV12, BT.709 limited range; width and height even.
void rgba_to_nv12(const std::uint8_t* rgba, std::size_t source_stride, std::uint32_t width, std::uint32_t height,
                  std::uint8_t* y_plane, std::size_t y_stride, std::uint8_t* uv_plane, std::size_t uv_stride);

class Writer {
public:
    explicit Writer(const Settings&); // throws std::runtime_error naming what every encoder tried said
    ~Writer();
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;
    // One video frame; `width` x `height` must be the Settings' size. Throws when the encoder stops.
    void frame(const std::uint8_t* rgba, std::uint32_t width, std::uint32_t height);
    void close(); // finishes the file (nothing is playable before this); throws when the encoder reports a failure
    const std::string& encoder() const { return name_; } // what is writing the file, for the log
    std::uint64_t frames() const { return frames_; }
    std::uint32_t width() const { return width_; }   // of the video (even)
    std::uint32_t height() const { return height_; }

    struct Backend;

private:
    std::unique_ptr<Backend> backend_;
    std::string name_;
    std::uint64_t frames_ = 0;
    std::uint32_t width_ = 0, height_ = 0, source_width_ = 0, source_height_ = 0;
};

} // namespace skate3::viewer::video
