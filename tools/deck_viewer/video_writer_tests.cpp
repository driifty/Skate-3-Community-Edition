// ==== demo render ==== video_writer.hpp: the colour conversion's values, and a short video written by each encoder this PC
// has. A PC without any encoder (a Windows "N" edition without the Media Feature Pack, no ffmpeg) skips the file checks.
//   skate3_video_writer_tests                                    the checks (ctest)
//   skate3_video_writer_tests WxH FPS FRAMES OUT [ENCODER] [MBIT] [QUALITY]   a moving test picture, to try a size and rate by hand
#include "video_writer.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace video = skate3::viewer::video;

static int failures = 0;
static void expect(bool ok, const std::string& what) {
    if (!ok) { ++failures; std::cout << "FAIL " << what << '\n'; }
}

// A picture that moves: a gradient with a bright bar sweeping across, so the encoder has real work and a player shows motion.
static void picture(std::vector<std::uint8_t>& rgba, std::uint32_t w, std::uint32_t h, std::uint64_t frame, const std::vector<std::uint8_t>& base) {
    rgba = base;
    const std::uint32_t bar = static_cast<std::uint32_t>((frame * 7) % w), wide = std::max<std::uint32_t>(w / 40, 2);
    for (std::uint32_t y = h / 4; y < h * 3 / 4; ++y)
        for (std::uint32_t x = bar; x < std::min(w, bar + wide); ++x) {
            std::uint8_t* p = &rgba[(std::size_t{y} * w + x) * 4];
            p[0] = 255; p[1] = 240; p[2] = 60;
        }
}
static std::vector<std::uint8_t> gradient(std::uint32_t w, std::uint32_t h) {
    std::vector<std::uint8_t> rgba(std::size_t{w} * h * 4);
    for (std::uint32_t y = 0; y < h; ++y)
        for (std::uint32_t x = 0; x < w; ++x) {
            std::uint8_t* p = &rgba[(std::size_t{y} * w + x) * 4];
            p[0] = static_cast<std::uint8_t>(x * 255 / w); p[1] = static_cast<std::uint8_t>(y * 255 / h); p[2] = static_cast<std::uint8_t>(128 + (x + y) % 64); p[3] = 255;
        }
    return rgba;
}

static bool write_video(const video::Settings& s, std::uint64_t frames, std::string* said) {
    try {
        video::Writer writer(s);
        const auto base = gradient(s.width, s.height);
        std::vector<std::uint8_t> rgba;
        const auto began = std::chrono::steady_clock::now();
        for (std::uint64_t i = 0; i < frames; ++i) { picture(rgba, s.width, s.height, i, base); writer.frame(rgba.data(), s.width, s.height); }
        writer.close();
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        std::error_code ec;
        const auto size = std::filesystem::file_size(s.file, ec);
        std::cout << "wrote " << s.file.string() << ": " << frames << " frames " << writer.width() << 'x' << writer.height() << " at " << s.fps << " fps, "
                  << (ec ? 0 : size) << " bytes, " << writer.encoder() << ", " << seconds << " s (" << (seconds > 0 ? frames / seconds : 0.0) << " frames/s)\n";
        return true;
    } catch (const std::exception& e) {
        if (said) *said = e.what();
        return false;
    }
}

int main(int argc, char** argv) {
    if (argc >= 5) { // by hand: a size and rate
        video::Settings s;
        const std::string size = argv[1];
        const auto x = size.find_first_of("xX,");
        if (x == std::string::npos) { std::cout << "WxH\n"; return 2; }
        s.width = static_cast<std::uint32_t>(std::stoul(size.substr(0, x)));
        s.height = static_cast<std::uint32_t>(std::stoul(size.substr(x + 1)));
        s.fps = static_cast<std::uint32_t>(std::stoul(argv[2]));
        s.file = argv[4];
        if (argc > 5) s.encoder = argv[5];
        if (argc > 6) s.megabits = std::stod(argv[6]);
        if (argc > 7) s.quality = std::stoi(argv[7]);
        std::string said;
        if (!write_video(s, std::stoull(argv[3]), &said)) { std::cout << "FAILED: " << said << '\n'; return 1; }
        return 0;
    }

    { // the conversion: BT.709 limited range
        const auto one = [](std::uint8_t r, std::uint8_t g, std::uint8_t b) {
            std::uint8_t rgba[16], y[4], uv[2];
            for (int i = 0; i < 4; ++i) { rgba[i * 4] = r; rgba[i * 4 + 1] = g; rgba[i * 4 + 2] = b; rgba[i * 4 + 3] = 255; }
            video::rgba_to_nv12(rgba, 8, 2, 2, y, 2, uv, 2);
            return std::array<int, 3>{y[0], uv[0], uv[1]};
        };
        const auto close_to = [](const std::array<int, 3>& got, int y, int cb, int cr) { return std::abs(got[0] - y) <= 1 && std::abs(got[1] - cb) <= 1 && std::abs(got[2] - cr) <= 1; };
        expect(close_to(one(0, 0, 0), 16, 128, 128), "black is 16,128,128");
        expect(close_to(one(255, 255, 255), 235, 128, 128), "white is 235,128,128");
        expect(close_to(one(128, 128, 128), 126, 128, 128), "grey has no colour");
        expect(close_to(one(255, 0, 0), 63, 102, 240), "red");
        expect(close_to(one(0, 255, 0), 173, 42, 26), "green");
        expect(close_to(one(0, 0, 255), 32, 240, 118), "blue");
        // an odd source stride / a wider source: only the asked columns are read
        std::vector<std::uint8_t> wide(6 * 4 * 2, 0), y(8, 9), uv(4, 9);
        for (std::size_t i = 0; i < wide.size(); i += 4) wide[i] = wide[i + 1] = wide[i + 2] = 255;
        video::rgba_to_nv12(wide.data(), 24, 4, 2, y.data(), 4, uv.data(), 4);
        expect(y[0] == 235 && y[7] == 235 && uv[0] == 128 && uv[3] == 128, "a cropped row converts");
        expect(video::default_megabits(1920, 1080, 60) > 10 && video::default_megabits(1920, 1080, 60) < 20, "1080p60 is 10 to 20 Mbit/s");
        expect(video::default_megabits(2160, 1440, 240) > video::default_megabits(2160, 1440, 60), "a higher rate gets more bits");
    }

    { // a refused request says why
        video::Settings s;
        s.file = "x.mp4"; s.width = 320; s.height = 180; s.fps = 0;
        bool threw = false;
        try { video::Writer w(s); } catch (const std::exception&) { threw = true; }
        expect(threw, "0 frames a second is refused");
        s.fps = 60; s.encoder = "nothing";
        threw = false;
        try { video::Writer w(s); } catch (const std::exception&) { threw = true; }
        expect(threw, "an unknown encoder is refused");
    }

    // a short video with whatever this PC has; then each named encoder (a missing one is reported, not a failure)
    const auto folder = std::filesystem::temp_directory_path() / "skate3_video_writer_tests";
    std::error_code ec;
    std::filesystem::create_directories(folder, ec);
    for (const char* encoder : {"auto", "h264", "software", "hevc", "ffmpeg"}) {
        video::Settings s;
        s.file = folder / (std::string("test_") + encoder + ".mp4");
        s.width = 321; s.height = 181; s.fps = 60; s.encoder = encoder; // odd: the video is 320 x 180
        std::filesystem::remove(s.file, ec);
        std::string said;
        if (!write_video(s, 45, &said)) {
            std::cout << "no '" << encoder << "' video on this PC: " << said << '\n';
            if (std::string(encoder) == "auto") { std::cout << "video file checks skipped: this PC has no video encoder\n"; break; }
            continue;
        }
        std::ifstream in(s.file, std::ios::binary);
        char head[12]{};
        in.read(head, sizeof head);
        expect(in.gcount() == 12 && std::memcmp(head + 4, "ftyp", 4) == 0, std::string(encoder) + ": the file is an MP4");
        expect(std::filesystem::file_size(s.file, ec) > 2000, std::string(encoder) + ": the file holds the frames");
        std::filesystem::remove(s.file, ec);
    }
    std::cout << (failures ? "video writer tests FAILED\n" : "video writer tests passed\n");
    return failures ? 1 : 0;
}
