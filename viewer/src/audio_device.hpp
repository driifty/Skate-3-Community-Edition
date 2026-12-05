#pragma once
// Process-wide audio output selection for every WinMM stream the viewer opens.
//
//   device       (default) the real WinMM device, unchanged behaviour.
//   null         every stream is consumed in real time and discarded: nothing reaches the speakers.
//   wav:<path>   as null, but the streams are mixed into one 48 kHz 5.1 PCM16 WAV (FL FR FC LFE BL BR).
//
// Chosen with --audio-out SPEC (deck viewer) or the SKATE3_AUDIO_OUT environment variable (any host).
// The s3_waveOut* functions have the WinMM signatures, so the existing outputs call them instead of
// waveOut*: in device mode they forward, otherwise a virtual stream emulates the WinMM buffer
// semantics (WHDR_PREPARED / INQUEUE / DONE, BEGINLOOP|ENDLOOP loops, reset, TIME_SAMPLES position)
// and one mixer thread pulls every open stream at 48 kHz by the wall clock, the way the device would.
// Mono / stereo streams go to FL/FR (WinMM's own up-mix), 6-channel streams map 1:1, other rates are
// resampled linearly. HOST test plumbing only: TU3 renders its single 5.1 mix in rw::audio::core; the
// virtual mixer has no retail meaning and changes nothing in the device path.
//
// ==== demo render ==== PACED mixing (begin_paced / advance / end_paced, virtual modes only): while a demo is rendered
// to a video the game runs slower (or faster) than real time, so the mix follows the video's clock instead of the
// wall clock. advance(n) mixes exactly n frames (one video frame's worth), then waits until every stream's producer has
// written again the buffers that finished: what the producers render next comes from the game state of the frame
// just drawn. A producer keeps its whole queue filled, so what it writes now is mixed a queue's length later; each
// stream is therefore placed that much earlier in the video's sound track (its queue length at 48 kHz), which puts
// the sound of a frame's state on that frame (within one of the producer's buffers). The finished track, folded to
// stereo with RWAC's 6-to-2 map, is handed back to the caller (and written to the --audio-out WAV, if one).
// On the real device too (a render inside a running game, the Replay Editor's): every device stream is a wrapper round its
// WinMM stream, so begin_paced takes the streams off the device (waveOutReset hands the producer its buffers back; what it
// writes next goes into the paced mix: nothing reaches the speakers) and end_paced puts them back on it.
#include "skate3/io/long_path.hpp"
#include <Windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace skate3::viewer::audio {

enum class AudioOutMode { device, null, wav };

// ==== output level ==== HOST (user 2026-12-05: "at 10% the game still really loud as a rule of thumb have what audio the 40%
// is should be 100%"). Every stream the game plays is scaled by this as it becomes PCM (grain / AEMS / contacts / RWAC engine /
// world ambience / music / front-end one-shots and press-start bed / startup movie), after the game's own mix and the Options
// sliders, which are linear (MixMap Master inputs 1 / 2): a slider at 100 % now plays what 40 % played. SKATE3_OUTPUT_LEVEL=<0..1>
// overrides it (1 = the level before 2026-12-05, for A/B mix measurements against retail recordings).
inline float output_level() {
    static const float level = [] {
        float v = 0.4f;
        char* e = nullptr;
        std::size_t n = 0;
        if (_dupenv_s(&e, &n, "SKATE3_OUTPUT_LEVEL") == 0 && e) {
            char* end = nullptr;
            const float f = std::strtof(e, &end);
            if (end != e && std::isfinite(f)) v = std::clamp(f, 0.f, 1.f);
        }
        std::free(e);
        return v;
    }();
    return level;
}

// The WinMM calls the device path makes: the real ones, or a test's stand-in (audio_out_tests).
struct DeviceApi {
    MMRESULT (*open)(LPHWAVEOUT, UINT, LPCWAVEFORMATEX, DWORD_PTR, DWORD_PTR, DWORD) = waveOutOpen;
    MMRESULT (*prepare)(HWAVEOUT, LPWAVEHDR, UINT) = waveOutPrepareHeader;
    MMRESULT (*unprepare)(HWAVEOUT, LPWAVEHDR, UINT) = waveOutUnprepareHeader;
    MMRESULT (*write)(HWAVEOUT, LPWAVEHDR, UINT) = waveOutWrite;
    MMRESULT (*reset)(HWAVEOUT) = waveOutReset;
    MMRESULT (*close)(HWAVEOUT) = waveOutClose;
    MMRESULT (*position)(HWAVEOUT, LPMMTIME, UINT) = waveOutGetPosition;
};

class AudioOut {
public:
    static constexpr std::uint32_t kRate = 48000;
    static constexpr int kChannels = 6;

    // Never destroyed: outputs closed by late static destructors still find it. finish() runs at exit.
    static AudioOut& get() { static AudioOut* out = new AudioOut(); return *out; }

    // "device", "null" or "wav:<path>". Must run before the first stream opens; repeating the
    // current choice later (a scene re-parsing its arguments) is accepted.
    void configure(const std::string& spec) {
        AudioOutMode mode{};
        std::string path;
        if (spec.empty() || spec == "device") mode = AudioOutMode::device;
        else if (spec == "null") mode = AudioOutMode::null;
        else if (spec.rfind("wav:", 0) == 0 && spec.size() > 4) { mode = AudioOutMode::wav; path = spec.substr(4); }
        else throw std::invalid_argument("--audio-out must be device, null or wav:<path>");
        std::lock_guard lock(mutex_);
        if (mode == mode_ && path == path_) return;
        if (opened_ > 0 || running_) throw std::logic_error("--audio-out must be chosen before audio starts");
        mode_ = mode; path_ = std::move(path);
    }
    AudioOutMode mode() const { return mode_; }
    bool virtual_output() const { return mode_ != AudioOutMode::device; }
    // Tests: the device path's WinMM calls go to `api` (before the first stream opens).
    void use_device_api(const DeviceApi& api) { std::lock_guard lock(mutex_); api_ = api; }

    MMRESULT open(LPHWAVEOUT out, UINT id, LPCWAVEFORMATEX format, DWORD_PTR callback, DWORD_PTR instance, DWORD flags) {
        if (!virtual_output()) { // a wrapper round the real stream (begin_paced can take it off the device)
            if (!out || !format) return MMSYSERR_INVALPARAM;
            HWAVEOUT real{};
            DeviceApi api;
            { std::lock_guard lock(mutex_); api = api_; }
            if (const MMRESULT r = api.open(&real, id, format, callback, instance, flags); r != MMSYSERR_NOERROR) return r;
            auto stream = std::make_unique<Stream>();
            stream->channels = format->nChannels;
            stream->rate = format->nSamplesPerSec;
            stream->step = double(stream->rate) / double(kRate);
            stream->device = real;
            stream->mixable = format->wBitsPerSample == 16 && format->nChannels > 0 && format->nSamplesPerSec > 0 && (flags & CALLBACK_TYPEMASK) == CALLBACK_NULL;
            std::lock_guard lock(mutex_);
            stream->on_device = !(paced_ && stream->mixable); // opened while a render mixes: into the mix
            *out = reinterpret_cast<HWAVEOUT>(stream.get());
            streams_.push_back(std::move(stream));
            ++opened_;
            return MMSYSERR_NOERROR;
        }
        if (!out || !format) return MMSYSERR_INVALPARAM;
        if (format->wBitsPerSample != 16 || format->nChannels == 0 || format->nSamplesPerSec == 0) return WAVERR_BADFORMAT;
        if ((flags & CALLBACK_TYPEMASK) != CALLBACK_NULL) return MMSYSERR_NOTSUPPORTED;
        auto stream = std::make_unique<Stream>();
        stream->channels = format->nChannels;
        stream->rate = format->nSamplesPerSec;
        stream->step = double(stream->rate) / double(kRate);
        std::lock_guard lock(mutex_);
        start_locked();
        *out = reinterpret_cast<HWAVEOUT>(stream.get());
        streams_.push_back(std::move(stream));
        ++opened_;
        return MMSYSERR_NOERROR;
    }
    MMRESULT prepare(HWAVEOUT h, LPWAVEHDR header, UINT size) {
        if (!header || size < sizeof(WAVEHDR)) return MMSYSERR_INVALPARAM;
        std::lock_guard lock(mutex_);
        Stream* s = find_locked(h);
        if (!s) return MMSYSERR_INVALHANDLE;
        if (s->device) return api_.prepare(s->device, header, size); // (prepared for the device whatever the route: it goes back there)
        header->dwFlags = (header->dwFlags & (WHDR_BEGINLOOP | WHDR_ENDLOOP)) | WHDR_PREPARED;
        return MMSYSERR_NOERROR;
    }
    MMRESULT unprepare(HWAVEOUT h, LPWAVEHDR header, UINT size) {
        if (!header || size < sizeof(WAVEHDR)) return MMSYSERR_INVALPARAM;
        std::lock_guard lock(mutex_);
        Stream* s = find_locked(h);
        if (!s) return MMSYSERR_INVALHANDLE;
        if (!s->on_device && (header->dwFlags & WHDR_INQUEUE)) return WAVERR_STILLPLAYING;
        if (s->device) return api_.unprepare(s->device, header, size);
        header->dwFlags &= ~DWORD(WHDR_PREPARED);
        return MMSYSERR_NOERROR;
    }
    MMRESULT write(HWAVEOUT h, LPWAVEHDR header, UINT size) {
        if (!header || size < sizeof(WAVEHDR)) return MMSYSERR_INVALPARAM;
        std::lock_guard lock(mutex_); // (held over the device call too: begin_paced's switch is never between a check and a write)
        Stream* s = find_locked(h);
        if (!s) return MMSYSERR_INVALHANDLE;
        if (s->on_device) return api_.write(s->device, header, size);
        if (!(header->dwFlags & WHDR_PREPARED)) return WAVERR_UNPREPARED;
        header->dwFlags = (header->dwFlags & ~DWORD(WHDR_DONE)) | WHDR_INQUEUE;
        s->queue.push_back({header, 0, header->dwLoops});
        if (std::find(s->headers.begin(), s->headers.end(), header) == s->headers.end()) s->headers.push_back(header);
        if (const auto it = std::find(s->awaiting.begin(), s->awaiting.end(), header); it != s->awaiting.end()) {
            s->awaiting.erase(it);
            if (s->awaiting.empty()) refilled_.notify_all();
        }
        return MMSYSERR_NOERROR;
    }
    MMRESULT reset(HWAVEOUT h) {
        std::lock_guard lock(mutex_);
        Stream* s = find_locked(h);
        if (!s) return MMSYSERR_INVALHANDLE;
        s->flush();
        if (s->device) return api_.reset(s->device);
        return MMSYSERR_NOERROR;
    }
    MMRESULT close(HWAVEOUT h) {
        std::lock_guard lock(mutex_);
        for (auto it = streams_.begin(); it != streams_.end(); ++it)
            if (reinterpret_cast<HWAVEOUT>(it->get()) == h) {
                if (!(*it)->queue.empty()) return WAVERR_STILLPLAYING;
                if ((*it)->device) if (const MMRESULT r = api_.close((*it)->device); r != MMSYSERR_NOERROR) return r;
                streams_.erase(it);
                refilled_.notify_all(); // a paced wait for it is over
                return MMSYSERR_NOERROR;
            }
        return MMSYSERR_INVALHANDLE;
    }
    MMRESULT position(HWAVEOUT h, LPMMTIME time, UINT size) {
        if (!time || size < sizeof(MMTIME)) return MMSYSERR_INVALPARAM;
        std::lock_guard lock(mutex_);
        Stream* s = find_locked(h);
        if (!s) return MMSYSERR_INVALHANDLE;
        if (s->on_device) return api_.position(s->device, time, size);
        time->wType = TIME_SAMPLES;
        time->u.sample = static_cast<DWORD>(s->played);
        return MMSYSERR_NOERROR;
    }

    // ==== demo render ==== paced mixing (the header comment). From begin_paced on, nothing is mixed by the clock: each
    // advance(frames) mixes that many frames of the video's sound and appends the track frames that are final to `lr`
    // (stereo PCM16, 48 kHz). end_paced(&lr) renders the producers' queues once more with the game held at its last frame,
    // appends the rest of the track (exactly as many frames as were advanced, in all) and returns the mix to the clock;
    // end_paced(nullptr) drops what is not out yet (a cancelled render). Virtual outputs only: false on the real device.
    bool begin_paced() {
        std::lock_guard lock(mutex_);
        if (paced_) return false;
        paced_ = true;
        for (auto& s : streams_) // off the device: the reset hands the producer its buffers back, it writes them into the mix
            if (s->device && s->on_device && s->mixable) { s->on_device = false; api_.reset(s->device); }
        paced_consumed_ = paced_wanted_ = paced_latency_ = paced_underruns_ = paced_stalls_ = paced_frames_ = 0;
        paced_peak_ = 0.f;
        paced_squares_ = 0.0;
        track_.clear();
        track_base_ = 0;
        for (auto& s : streams_) { s->paced = true; s->shift = -1; s->awaiting.clear(); }
        timeBeginPeriod(1); // the producers poll their buffers with Sleep(1): ~1 ms a wait instead of the 15.6 ms timer tick
        return true;
    }
    bool paced() {
        std::lock_guard lock(mutex_);
        return paced_;
    }
    void advance(std::size_t frames, std::vector<std::int16_t>& lr) {
        std::unique_lock lock(mutex_);
        if (!paced_) return;
        mix_paced_locked(lock, frames);
        paced_wanted_ += frames;
        emit_paced_locked((std::min)(paced_wanted_, paced_consumed_ > paced_latency_ ? paced_consumed_ - paced_latency_ : 0), lr);
    }
    void end_paced(std::vector<std::int16_t>* lr) {
        std::unique_lock lock(mutex_);
        if (!paced_) return;
        if (lr) {
            mix_paced_locked(lock, static_cast<std::size_t>(paced_latency_));
            emit_paced_locked(paced_wanted_, *lr);
        }
        const double rms = paced_frames_ ? std::sqrt(paced_squares_ / double(paced_frames_ * 2)) : 0.0;
        std::cout << "AUDIO_OUT paced: " << paced_frames_ << " frames (" << double(paced_frames_) / kRate << " s) to the video"
                  << (lr ? "" : ", the rest dropped") << ", streams " << streams_.size() << ", placed up to " << paced_latency_
                  << " frames earlier, underrun frames " << paced_underruns_ << ", stalled refills " << paced_stalls_ << ", peak "
                  << paced_peak_ << ", rms " << rms << std::endl;
        paced_ = false;
        for (auto& s : streams_) {
            s->paced = false;
            s->awaiting.clear();
            if (s->device && !s->on_device) { s->flush(); s->on_device = true; } // back on the device: the producer writes its buffers there again
        }
        track_.clear();
        clock_restart_ = true;
        timeEndPeriod(1);
    }

    // Stops the virtual mixer, completes the WAV and prints the summary line. Idempotent.
    void finish() {
        {
            std::lock_guard lock(mutex_);
            if (!running_) return;
            running_ = false;
            finished_ = true;
        }
        if (thread_.joinable()) thread_.join();
        std::lock_guard lock(mutex_);
        if (virtual_output() && opened_ > 0) {
            if (wav_) { patch_wav(); wav_.close(); }
            const double rms = frames_ ? std::sqrt(sum_squares_ / double(frames_ * kChannels)) : 0.0;
            std::cout << "AUDIO_OUT mode=" << (mode_ == AudioOutMode::wav ? "wav" : "null") << " streams_opened=" << opened_
                      << " frames=" << frames_ << " seconds=" << double(frames_) / kRate << " nonzero_frames=" << nonzero_frames_
                      << " peak=" << peak_ << " rms=" << rms << (path_.empty() ? std::string() : " path=" + path_) << std::endl;
        }
    }

private:
    struct Queued { LPWAVEHDR header; std::size_t offset; DWORD loops; };
    struct Stream {
        int channels{};
        std::uint32_t rate{};
        double step{1.0}, phase{};          // source frames per output frame, fractional read position
        std::deque<Queued> queue;
        std::array<float, 8> previous{}, next{}; // interpolation pair for non-48 kHz streams
        bool primed{};
        std::uint64_t played{};             // source frames consumed (TIME_SAMPLES)
        // ==== demo render ==== paced mixing: the buffers the producer has written (its queue when full), the ones the paced
        // mix finished that it has not written again yet, and how many frames earlier its sound is placed (-1: not known yet).
        std::vector<LPWAVEHDR> headers, awaiting;
        bool paced{};
        std::int64_t shift{-1};
        // The device path: the real stream, whether its buffers go there now (else into the paced mix), whether the mix can take
        // its format (16-bit PCM written without a callback).
        HWAVEOUT device{};
        bool on_device{}, mixable{true};

        static void mark_done(LPWAVEHDR h) {
            h->dwFlags = (h->dwFlags & ~DWORD(WHDR_INQUEUE)) | WHDR_DONE;
        }
        // Frames still queued, at 48 kHz (a looping buffer counts once).
        std::uint64_t queued48() const {
            std::uint64_t bytes = 0;
            for (const auto& q : queue) bytes += q.header->dwBufferLength > q.offset ? q.header->dwBufferLength - q.offset : 0;
            return bytes / (std::uint64_t(channels) * 2) * kRate / rate;
        }
        // The queue's length when every buffer the producer uses is in it, at 48 kHz.
        std::uint64_t capacity48() const {
            std::uint64_t bytes = 0;
            for (const auto* h : headers) bytes += h->dwBufferLength;
            return bytes / (std::uint64_t(channels) * 2) * kRate / rate;
        }
        void flush() {
            for (auto& q : queue) mark_done(q.header);
            queue.clear(); played = 0; phase = 0; primed = false;
        }
        // Reads one source frame into `frame`; false when the queue is empty (underrun).
        bool read_frame(std::array<float, 8>& frame) {
            while (!queue.empty()) {
                auto& q = queue.front();
                const std::size_t bytes = std::size_t(channels) * 2;
                if (q.offset + bytes <= q.header->dwBufferLength) {
                    const auto* p = reinterpret_cast<const std::int16_t*>(q.header->lpData + q.offset);
                    for (int c = 0; c < channels && c < 8; ++c) frame[c] = p[c] * (1.f / 32768.f);
                    q.offset += bytes; ++played;
                    return true;
                }
                const bool looped = (q.header->dwFlags & WHDR_BEGINLOOP) && (q.header->dwFlags & WHDR_ENDLOOP);
                if (looped && q.loops > 1 && q.header->dwBufferLength >= bytes) { if (q.loops != 0xFFFFFFFFu) --q.loops; q.offset = 0; continue; }
                mark_done(q.header);
                if (paced) awaiting.push_back(q.header);
                queue.pop_front();
            }
            return false;
        }
        // Adds this stream's next output frame (48 kHz) into the 6-channel `out`; false when its queue ran dry.
        bool mix_frame(float* out) {
            std::array<float, 8> f{};
            if (rate == kRate) {
                if (!read_frame(f)) return false;
            } else {
                if (!primed) { if (!read_frame(previous) || !read_frame(next)) return false; primed = true; phase = 0; }
                while (phase >= 1.0) {
                    previous = next;
                    if (!read_frame(next)) { primed = false; return false; }
                    phase -= 1.0;
                }
                const float t = float(phase);
                for (int c = 0; c < 8; ++c) f[c] = previous[c] + (next[c] - previous[c]) * t;
                phase += step;
            }
            if (channels == 1) { out[0] += f[0]; out[1] += f[0]; }
            else if (channels < 6) { out[0] += f[0]; out[1] += f[1]; }
            else for (int c = 0; c < 6; ++c) out[c] += f[c];
            return true;
        }
    };

    // ==== demo render ==== the paced mix of `frames` frames: in chunks no longer than what every playing stream has queued
    // (past that its producer has to write first), each chunk followed by the wait for the producers' refills.
    static constexpr std::uint64_t kMaxShift = kRate; // a queue longer than a second is placed a second earlier at most
    void mix_paced_locked(std::unique_lock<std::mutex>& lock, std::size_t frames) {
        std::uint64_t remaining = frames;
        std::array<float, kChannels> scratch{};
        while (remaining) {
            std::uint64_t chunk = remaining;
            for (auto& s : streams_) {
                if (!s->paced) { s->paced = true; s->shift = -1; } // opened while pacing
                if (const auto q = s->queued48(); q >= 256) chunk = (std::min)(chunk, q);
            }
            const std::uint64_t end = paced_consumed_ + chunk;
            if (end > track_base_) track_.resize((std::max<std::size_t>)(track_.size(), static_cast<std::size_t>(end - track_base_) * kChannels), 0.f);
            for (auto& s : streams_) {
                if (s->shift < 0) {
                    s->shift = static_cast<std::int64_t>((std::min)(s->capacity48(), kMaxShift));
                    paced_latency_ = (std::max)(paced_latency_, static_cast<std::uint64_t>(s->shift));
                }
                const bool playing = !s->queue.empty();
                for (std::uint64_t j = 0; j < chunk; ++j) {
                    const std::int64_t at = static_cast<std::int64_t>(paced_consumed_ + j) - s->shift;
                    float* out = scratch.data();
                    if (at >= static_cast<std::int64_t>(track_base_)) out = track_.data() + static_cast<std::size_t>(at - static_cast<std::int64_t>(track_base_)) * kChannels;
                    if (!s->mix_frame(out) && playing) ++paced_underruns_;
                }
            }
            paced_consumed_ = end;
            remaining -= chunk;
            // Every buffer the mix finished is written again before the game moves on: rendered from this frame's state.
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
            for (;;) {
                const bool waiting = std::any_of(streams_.begin(), streams_.end(), [](const auto& s) { return !s->awaiting.empty(); });
                if (!waiting) break;
                if (refilled_.wait_until(lock, deadline) == std::cv_status::timeout) {
                    for (auto& s : streams_) if (!s->awaiting.empty()) { s->awaiting.clear(); ++paced_stalls_; }
                    break;
                }
            }
        }
    }
    // Hands the track up to `upto` to `lr` (stereo, RWAC's fold: L = FL + SL + 0.7071 C, R = FR + SR + 0.7071 C).
    void emit_paced_locked(std::uint64_t upto, std::vector<std::int16_t>& lr) {
        if (upto <= track_base_) return;
        const std::size_t n = static_cast<std::size_t>(upto - track_base_);
        if (track_.size() < n * kChannels) track_.resize(n * kChannels, 0.f);
        const float centre = std::bit_cast<float>(0x3f34fdf4u);
        lr.reserve(lr.size() + n * 2);
        for (std::size_t i = 0; i < n; ++i) {
            const float* f = track_.data() + i * kChannels; // FL FR C LFE SL SR
            const float side[2]{f[0] + f[4] + f[2] * centre, f[1] + f[5] + f[2] * centre};
            for (const float v : side) {
                lr.push_back(static_cast<std::int16_t>(std::lround(std::clamp(v, -1.f, 32767.f / 32768.f) * 32768.f)));
                paced_peak_ = (std::max)(paced_peak_, std::fabs(v));
                paced_squares_ += double(v) * v;
            }
        }
        paced_frames_ += n;
        track_.erase(track_.begin(), track_.begin() + static_cast<std::ptrdiff_t>(n * kChannels));
        track_base_ = upto;
    }

    AudioOut() {
        char* v = nullptr; std::size_t n = 0;
        if (_dupenv_s(&v, &n, "SKATE3_AUDIO_OUT") == 0 && v) {
            try { configure(v); } catch (const std::exception& e) { std::cerr << "SKATE3_AUDIO_OUT ignored: " << e.what() << '\n'; }
        }
        std::free(v);
    }
    Stream* find_locked(HWAVEOUT h) {
        for (auto& s : streams_) if (reinterpret_cast<HWAVEOUT>(s.get()) == h) return s.get();
        return nullptr;
    }
    void start_locked() {
        if (running_ || finished_) return;
        if (mode_ == AudioOutMode::wav) {
            wav_.open(path_, std::ios::binary | std::ios::trunc);
            if (!wav_) throw std::runtime_error("Cannot write --audio-out WAV: " + path_);
            write_wav_header(0);
        }
        running_ = true;
        t0_ = std::chrono::steady_clock::now();
        thread_ = std::thread([this] { run(); });
        std::atexit([] { AudioOut::get().finish(); });
    }
    void write_wav_header(std::uint32_t data_bytes) {
        const auto put32 = [&](std::uint32_t v) { wav_.write(reinterpret_cast<const char*>(&v), 4); };
        const auto put16 = [&](std::uint16_t v) { wav_.write(reinterpret_cast<const char*>(&v), 2); };
        wav_.write("RIFF", 4); put32(36 + data_bytes); wav_.write("WAVEfmt ", 8); put32(16);
        put16(1); put16(kChannels); put32(kRate); put32(kRate * kChannels * 2); put16(kChannels * 2); put16(16);
        wav_.write("data", 4); put32(data_bytes);
    }
    void patch_wav() {
        const auto here = wav_.tellp();
        wav_.seekp(0);
        const std::uint64_t bytes = frames_ * kChannels * 2;
        write_wav_header(static_cast<std::uint32_t>((std::min<std::uint64_t>)(bytes, 0xFFFFFFF0u - 36)));
        wav_.seekp(here);
        wav_.flush();
    }
    void run() {
        constexpr std::size_t kBlock = 256;
        std::vector<float> mix(kBlock * kChannels);
        std::vector<std::int16_t> pcm(kBlock * kChannels);
        auto last_patch = std::chrono::steady_clock::now();
        for (;;) {
            {
                std::lock_guard lock(mutex_);
                if (!running_) break;
                const auto now = std::chrono::steady_clock::now();
                if (std::exchange(clock_restart_, false)) // ==== demo render ==== back on the clock, without catching up the paced time
                    t0_ = now - std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(double(frames_) / kRate));
                // (while paced the video's clock mixes: advance)
                const auto due = paced_ ? frames_ : static_cast<std::uint64_t>(std::chrono::duration<double>(now - t0_).count() * kRate);
                while (frames_ + kBlock <= due) {
                    std::fill(mix.begin(), mix.end(), 0.f);
                    for (std::size_t i = 0; i < kBlock; ++i)
                        for (auto& s : streams_) s->mix_frame(mix.data() + i * kChannels);
                    for (std::size_t i = 0; i < kBlock; ++i) {
                        bool any = false;
                        for (int c = 0; c < kChannels; ++c) {
                            const float v = mix[i * kChannels + c];
                            const auto q = static_cast<std::int16_t>(std::lround(std::clamp(v, -1.f, 32767.f / 32768.f) * 32768.f));
                            pcm[i * kChannels + c] = q;
                            any |= q != 0;
                            peak_ = (std::max)(peak_, std::fabs(v));
                            sum_squares_ += double(v) * v;
                        }
                        nonzero_frames_ += any;
                    }
                    if (wav_) wav_.write(reinterpret_cast<const char*>(pcm.data()), std::streamsize(pcm.size() * 2));
                    frames_ += kBlock;
                }
                if (wav_ && now - last_patch > std::chrono::milliseconds(500)) { patch_wav(); last_patch = now; }
            }
            Sleep(2);
        }
    }

    std::mutex mutex_;
    DeviceApi api_;
    AudioOutMode mode_{AudioOutMode::device};
    std::string path_;
    std::vector<std::unique_ptr<Stream>> streams_;
    std::thread thread_;
    bool running_{}, finished_{}; // finished_: finish() ran (at exit); a late writer must not reopen the WAV
    std::chrono::steady_clock::time_point t0_{};
    skate3::io::ofstream wav_;
    std::uint64_t frames_{}, nonzero_frames_{}, opened_{};
    double sum_squares_{};
    float peak_{};
    // ==== demo render ==== paced mixing: frames mixed from the streams, frames the video has asked for, the largest
    // placement, the track not handed out yet (from track_base_), and the run's figures for the log.
    bool paced_{}, clock_restart_{};
    std::condition_variable refilled_;
    std::uint64_t paced_consumed_{}, paced_wanted_{}, paced_latency_{}, paced_underruns_{}, paced_stalls_{}, paced_frames_{};
    std::vector<float> track_;
    std::uint64_t track_base_{};
    double paced_squares_{};
    float paced_peak_{};
};

// HOST test plumbing (2026-11-11, the user hears test runs while gaming): a --hidden run plays nothing. Its audio still
// runs (--audio-out null: consumed in real time and thrown away) so audio checks keep working, unless the run chose an
// output itself: --audio-out device|null|wav:<path>, --hidden-audio (main's opt-out: the real device), or the
// SKATE3_AUDIO_OUT environment variable. Call first thing in main, before any stream can open.
// ==== demo render ==== a demo rendered to a video (--demo-play with --render / --fps / --output) plays nothing either:
// its sound is mixed by the video's clock into the file (paced mixing), so its output is virtual too, unless the run
// chose one (--audio-out wav: keeps a copy of the video's track for tests).
inline void hidden_runs_discard_audio(int argc, char** argv) {
    bool hidden = false, chosen = false, demo = false, render = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        hidden = hidden || a == "--hidden";
        chosen = chosen || a == "--audio-out" || a == "--hidden-audio";
        demo = demo || a == "--demo-play";
        render = render || a == "--render" || a == "--fps" || a == "--output";
    }
    char* v = nullptr; std::size_t n = 0;
    if (_dupenv_s(&v, &n, "SKATE3_AUDIO_OUT") == 0 && v) chosen = true;
    std::free(v);
    if ((hidden || (demo && render)) && !chosen) {
        AudioOut::get().configure("null");
        std::cout << (hidden ? "AUDIO_OUT null: --hidden run without --audio-out (nothing reaches the speakers)\n"
                             : "AUDIO_OUT null: a demo rendered to a video (its sound goes into the file, nothing to the speakers)\n");
    }
}

} // namespace skate3::viewer::audio

// WinMM-signature entry points used by every viewer output (see the header comment).
inline MMRESULT s3_waveOutOpen(LPHWAVEOUT o, UINT id, LPCWAVEFORMATEX f, DWORD_PTR cb, DWORD_PTR inst, DWORD fl) { return skate3::viewer::audio::AudioOut::get().open(o, id, f, cb, inst, fl); }
inline MMRESULT s3_waveOutPrepareHeader(HWAVEOUT h, LPWAVEHDR w, UINT n) { return skate3::viewer::audio::AudioOut::get().prepare(h, w, n); }
inline MMRESULT s3_waveOutUnprepareHeader(HWAVEOUT h, LPWAVEHDR w, UINT n) { return skate3::viewer::audio::AudioOut::get().unprepare(h, w, n); }
inline MMRESULT s3_waveOutWrite(HWAVEOUT h, LPWAVEHDR w, UINT n) { return skate3::viewer::audio::AudioOut::get().write(h, w, n); }
inline MMRESULT s3_waveOutReset(HWAVEOUT h) { return skate3::viewer::audio::AudioOut::get().reset(h); }
inline MMRESULT s3_waveOutClose(HWAVEOUT h) { return skate3::viewer::audio::AudioOut::get().close(h); }
inline MMRESULT s3_waveOutGetPosition(HWAVEOUT h, LPMMTIME t, UINT n) { return skate3::viewer::audio::AudioOut::get().position(h, t, n); }
