// ==== demo render ==== video_writer.hpp: the colour conversion's values, and a short video written by each encoder this PC
// has. A PC without any encoder (a Windows "N" edition without the Media Feature Pack, no ffmpeg) skips the file checks.
//   skate3_video_writer_tests                                    the checks (ctest)
//   skate3_video_writer_tests WxH FPS FRAMES OUT [ENCODER] [MBIT] [QUALITY]   a moving test picture, to try a size and rate by hand
#include "skate3/replay/video_writer.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace video = skate3::replay::video;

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

// The sound of video frame `frame` (Settings::sound): a 440 Hz tone, left only for the first half of the video, then both.
static std::vector<std::int16_t> tone(std::uint64_t frame, std::uint32_t fps, std::uint64_t frames) {
    const std::uint64_t from = frame * video::sound_rate / fps, to = (frame + 1) * video::sound_rate / fps;
    std::vector<std::int16_t> lr;
    for (std::uint64_t i = from; i < to; ++i) {
        const auto v = static_cast<std::int16_t>(std::lround(8000.0 * std::sin(2.0 * 3.14159265358979 * 440.0 * static_cast<double>(i) / video::sound_rate)));
        lr.push_back(v);
        lr.push_back(frame * 2 < frames ? std::int16_t{0} : v);
    }
    return lr;
}

static bool write_video(const video::Settings& s, std::uint64_t frames, std::string* said, std::uint64_t* sound_frames = nullptr, std::string* sound_note = nullptr) {
    try {
        video::Writer writer(s);
        const auto base = gradient(s.width, s.height);
        std::vector<std::uint8_t> rgba;
        const auto began = std::chrono::steady_clock::now();
        for (std::uint64_t i = 0; i < frames; ++i) {
            picture(rgba, s.width, s.height, i, base);
            writer.frame(rgba.data(), s.width, s.height);
            if (s.sound) { const auto lr = tone(i, s.fps, frames); writer.sound(lr.data(), lr.size() / 2); }
        }
        if (sound_frames) *sound_frames = writer.sound_frames();
        writer.close();
        if (sound_note) *sound_note = writer.sound_note();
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

// A video's sound decoded back to PCM by Media Foundation's source reader: its length, and the RMS of each channel in the
// middle of each half (tone(): left only, then both).
struct Heard { std::uint64_t frames = 0, right_onset = 0; double left_first = 0, right_first = 0, right_second = 0; std::string problem; };
static Heard read_sound(const std::filesystem::path& file) {
    Heard heard;
    using Microsoft::WRL::ComPtr;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(MFStartup(MF_VERSION))) { heard.problem = "MFStartup"; return heard; }
    {
        ComPtr<IMFSourceReader> reader;
        ComPtr<IMFMediaType> pcm;
        if (FAILED(MFCreateSourceReaderFromURL(file.c_str(), nullptr, &reader)) || FAILED(MFCreateMediaType(&pcm))) heard.problem = "no source reader";
        else {
            pcm->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            pcm->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
            pcm->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            if (FAILED(reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, pcm.Get()))) heard.problem = "no sound track";
            else {
                std::vector<std::int16_t> all;
                for (;;) {
                    DWORD flags = 0;
                    ComPtr<IMFSample> sample;
                    if (FAILED(reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr, &flags, nullptr, &sample))) { heard.problem = "ReadSample"; break; }
                    if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
                    if (!sample) continue;
                    ComPtr<IMFMediaBuffer> buffer;
                    if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) continue;
                    BYTE* data = nullptr;
                    DWORD length = 0;
                    if (SUCCEEDED(buffer->Lock(&data, nullptr, &length))) {
                        const auto* v = reinterpret_cast<const std::int16_t*>(data);
                        all.insert(all.end(), v, v + length / 2);
                        buffer->Unlock();
                    }
                }
                heard.frames = all.size() / 2;
                const auto rms = [&](std::size_t channel, std::uint64_t from, std::uint64_t to) {
                    double sum = 0;
                    std::uint64_t n = 0;
                    for (std::uint64_t i = from; i < to && i < heard.frames; ++i, ++n) sum += double(all[i * 2 + channel]) * all[i * 2 + channel];
                    return n ? std::sqrt(sum / double(n)) : 0.0;
                };
                heard.left_first = rms(0, 4800, 43200);
                heard.right_first = rms(1, 4800, 43200);
                heard.right_second = rms(1, 52800, 91200);
                for (std::uint64_t i = 24000; i < heard.frames; ++i) // where the right channel starts: 48000 when nothing delays the sound
                    if (std::abs(all[i * 2 + 1]) > 2000) { heard.right_onset = i; break; }
            }
        }
    }
    MFShutdown();
    if (SUCCEEDED(com)) CoUninitialize();
    return heard;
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
        in.close();
        std::filesystem::remove(s.file, ec);

        // the same with sound: read back through Windows' own decoder, the track is as long as the picture, the tone is in it,
        // and the left-only half is in the left channel
        s.sound = true;
        s.file = folder / (std::string("test_") + encoder + "_sound.mp4");
        std::filesystem::remove(s.file, ec);
        std::uint64_t given = 0;
        std::string note;
        if (!write_video(s, 120, &said, &given, &note)) { expect(false, std::string(encoder) + ": a video with sound: " + said); continue; }
        expect(note.empty(), std::string(encoder) + ": the sound went in (" + note + ")");
        expect(given == 120 * video::sound_rate / 60, std::string(encoder) + ": every frame's sound was given");
        const auto heard = read_sound(s.file);
        std::cout << "  sound read back: " << heard.frames << " frames (" << given << " given), left rms first half " << heard.left_first
                  << ", right rms first half " << heard.right_first << ", right rms second half " << heard.right_second << ", right starts at "
                  << heard.right_onset << " (put at 48000)" << (heard.problem.empty() ? "" : ", " + heard.problem) << '\n';
        // (libx264 + ffmpeg's AAC: the file's edit list skips the AAC encoder's 1024 priming samples, which ffmpeg and VLC honour
        // and Windows' source reader does not: read back here, that file's sound starts 1024 samples late)
        const std::uint64_t put = std::string(encoder) == "ffmpeg" ? 48000 + 1024 : 48000;
        expect(heard.right_onset + 64 >= put && heard.right_onset <= put + 64, std::string(encoder) + ": the sound is not delayed against the picture");
        expect(heard.problem.empty(), std::string(encoder) + ": the sound track reads back: " + heard.problem);
        expect(heard.frames + 2048 >= given && heard.frames <= given + 4096, std::string(encoder) + ": the sound is as long as the picture");
        expect(heard.left_first > 3000 && heard.right_first < 300 && heard.right_second > 3000, std::string(encoder) + ": the tone is where it was put");
        char* keep = nullptr;
        std::size_t keep_size = 0;
        if (_dupenv_s(&keep, &keep_size, "SKATE3_VIDEO_TEST_KEEP") != 0 || !keep) std::filesystem::remove(s.file, ec); // (kept: to check another player's decode by hand)
        std::free(keep);

        // a cancelled video leaves nothing behind (no half file, no parts, no log)
        s.file = folder / (std::string("test_") + encoder + "_cancelled.mp4");
        std::filesystem::remove(s.file, ec);
        try {
            video::Writer cancelled(s);
            const auto base = gradient(s.width, s.height);
            std::vector<std::uint8_t> rgba;
            for (std::uint64_t i = 0; i < 30; ++i) {
                picture(rgba, s.width, s.height, i, base);
                cancelled.frame(rgba.data(), s.width, s.height);
                const auto lr = tone(i, s.fps, 30);
                cancelled.sound(lr.data(), lr.size() / 2);
            }
            cancelled.abandon();
        } catch (const std::exception& e) { expect(false, std::string(encoder) + ": a video to cancel: " + e.what()); }
        std::size_t left = 0;
        for (const auto& entry : std::filesystem::directory_iterator(folder, ec))
            if (entry.path().filename().string().rfind(std::string("test_") + encoder + "_cancelled", 0) == 0) ++left;
        expect(left == 0, std::string(encoder) + ": a cancelled video leaves no file (" + std::to_string(left) + " left)");
    }
    std::cout << (failures ? "video writer tests FAILED\n" : "video writer tests passed\n");
    return failures ? 1 : 0;
}
