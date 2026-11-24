// ==== demo render ==== audio_device.hpp's paced mixing on the DEVICE path (a render inside a running game): with a stand-in for
// WinMM (nothing is played; the test is silent), a producer thread keeps four buffers of a counting ramp on a "device" stream.
// Checked: its buffers reach the device; begin_paced takes the stream off it (a reset, then nothing more on the device); the paced
// track is the ramp with no frame lost or repeated, exactly as long as was asked; end_paced puts the stream back on the device.
#include "../../viewer/src/audio_device.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace audio = skate3::viewer::audio;

static int failures = 0;
static void expect(bool ok, const std::string& what) {
    if (!ok) { ++failures; std::printf("FAIL %s\n", what.c_str()); }
}

namespace fake {
std::mutex m;
std::vector<LPWAVEHDR> queue;
std::atomic<int> writes{0}, resets{0}, opens{0}, closes{0};
MMRESULT open(LPHWAVEOUT out, UINT, LPCWAVEFORMATEX, DWORD_PTR, DWORD_PTR, DWORD) { *out = reinterpret_cast<HWAVEOUT>(std::uintptr_t{0x5A3}); ++opens; return MMSYSERR_NOERROR; }
MMRESULT prepare(HWAVEOUT, LPWAVEHDR h, UINT) { h->dwFlags |= WHDR_PREPARED; return MMSYSERR_NOERROR; }
MMRESULT unprepare(HWAVEOUT, LPWAVEHDR h, UINT) { h->dwFlags &= ~DWORD(WHDR_PREPARED); return MMSYSERR_NOERROR; }
MMRESULT write(HWAVEOUT, LPWAVEHDR h, UINT) {
    std::lock_guard lock(m);
    h->dwFlags = (h->dwFlags & ~DWORD(WHDR_DONE)) | WHDR_INQUEUE;
    queue.push_back(h);
    ++writes;
    return MMSYSERR_NOERROR;
}
MMRESULT reset(HWAVEOUT) {
    std::lock_guard lock(m);
    for (auto* h : queue) h->dwFlags = (h->dwFlags & ~DWORD(WHDR_INQUEUE)) | WHDR_DONE;
    queue.clear();
    ++resets;
    return MMSYSERR_NOERROR;
}
MMRESULT close(HWAVEOUT) { ++closes; return MMSYSERR_NOERROR; }
MMRESULT position(HWAVEOUT, LPMMTIME t, UINT) { t->wType = TIME_SAMPLES; t->u.sample = 0; return MMSYSERR_NOERROR; }
void play_one() { // the device finishes its oldest buffer
    std::lock_guard lock(m);
    if (queue.empty()) return;
    auto* h = queue.front();
    queue.erase(queue.begin());
    h->dwFlags = (h->dwFlags & ~DWORD(WHDR_INQUEUE)) | WHDR_DONE;
}
} // namespace fake

int main() {
    auto& out = audio::AudioOut::get();
    audio::DeviceApi api;
    api.open = fake::open; api.prepare = fake::prepare; api.unprepare = fake::unprepare; api.write = fake::write;
    api.reset = fake::reset; api.close = fake::close; api.position = fake::position;
    out.use_device_api(api);
    expect(!out.virtual_output(), "the default output is the device");

    // A producer as the game's outputs are: four 256-frame stereo 48 kHz buffers, rewritten as each comes back done.
    constexpr std::size_t kFrames = 256, kBuffers = 4;
    struct Buffer { WAVEHDR header{}; std::array<std::int16_t, kFrames * 2> pcm{}; };
    std::array<Buffer, kBuffers> buffers;
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_PCM; format.nChannels = 2; format.nSamplesPerSec = 48000; format.wBitsPerSample = 16;
    format.nBlockAlign = 4; format.nAvgBytesPerSec = 48000 * 4;
    HWAVEOUT stream{};
    expect(s3_waveOutOpen(&stream, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) == MMSYSERR_NOERROR && fake::opens == 1, "the stream opens on the device");
    std::int32_t counter = 0;
    const auto fill = [&](Buffer& b) {
        for (std::size_t i = 0; i < kFrames; ++i) {
            const auto v = static_cast<std::int16_t>(counter % 20000);
            b.pcm[i * 2] = v; b.pcm[i * 2 + 1] = static_cast<std::int16_t>(-v);
            ++counter;
        }
    };
    for (auto& b : buffers) {
        b.header.lpData = reinterpret_cast<LPSTR>(b.pcm.data());
        b.header.dwBufferLength = static_cast<DWORD>(sizeof(b.pcm));
        fill(b);
        s3_waveOutPrepareHeader(stream, &b.header, sizeof(b.header));
        s3_waveOutWrite(stream, &b.header, sizeof(b.header));
    }
    std::atomic<bool> running{true};
    std::thread producer([&] {
        while (running) {
            for (auto& b : buffers) {
                if (!(b.header.dwFlags & WHDR_DONE)) continue;
                fill(b);
                s3_waveOutWrite(stream, &b.header, sizeof(b.header));
            }
            Sleep(1);
        }
    });
    const auto wait_writes = [&](int at_least) {
        for (int i = 0; i < 500 && fake::writes < at_least; ++i) Sleep(1);
        return fake::writes >= at_least;
    };

    // 1. on the device: what it plays comes back and is written to it again
    for (int i = 0; i < 6; ++i) { fake::play_one(); expect(wait_writes(static_cast<int>(kBuffers) + i + 1), "the producer writes to the device"); }

    // 2. paced: off the device
    const int before = fake::writes;
    expect(out.begin_paced(), "pacing begins on the device path");
    expect(fake::resets == 1, "the device stream is reset once");
    Sleep(50);
    expect(fake::writes == before, "nothing more is written to the device while paced (" + std::to_string(fake::writes - before) + " writes)");

    // 3. the track: a ramp with nothing lost or repeated
    std::vector<std::int16_t> track;
    std::size_t asked = 0;
    for (int i = 0; i < 40; ++i) { out.advance(800, track); asked += 800; } // forty 60 Hz video frames
    out.end_paced(&track);
    expect(track.size() == asked * 2, "the track is as long as asked (" + std::to_string(track.size() / 2) + " of " + std::to_string(asked) + " frames)");
    std::size_t breaks = 0, silent = 0;
    for (std::size_t i = 1; i < track.size() / 2; ++i) {
        const int a = track[(i - 1) * 2], b = track[i * 2];
        if (b == 0 && a == 0) ++silent;
        else if (b != (a + 1) % 20000) ++breaks;
        if (track[i * 2 + 1] != -b) ++breaks;
    }
    expect(breaks == 0, "the paced track is the ramp with no frame lost or repeated (" + std::to_string(breaks) + " breaks)");
    expect(silent == 0, "no silence in the paced track (" + std::to_string(silent) + " silent frames)");

    // 4. back on the device
    expect(wait_writes(before + 1), "after end_paced the producer writes to the device again");
    for (int i = 0; i < 4; ++i) { const int had = fake::writes; fake::play_one(); expect(wait_writes(had + 1), "the device plays again"); }

    running = false;
    producer.join();
    s3_waveOutReset(stream);
    for (auto& b : buffers) s3_waveOutUnprepareHeader(stream, &b.header, sizeof(b.header));
    expect(s3_waveOutClose(stream) == MMSYSERR_NOERROR && fake::closes == 1, "the stream closes on the device");
    std::printf(failures ? "audio out tests FAILED\n" : "audio out tests passed\n");
    return failures ? 1 : 0;
}
