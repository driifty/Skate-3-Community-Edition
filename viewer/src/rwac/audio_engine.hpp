// The process-wide audio engine every port sound plays through: TU3's RenderWare Audio Core with the
// mastering voice (`AudioCore::CreateMasteringVoice` 0x82a7d570: stage 255, SubMix "Master" -> SampleCapture ->
// Dac, six channels), GlobalEffects (env reverb, flanges, TU3's effect sub mixes), the SpliceManager and AEMS /
// Csis, as `AudioCore::InitializeAudioCore` 0x82a7f008 and `Sk8AppMan::CreateAudioSingletons` build them.
// Modelled on skate2-audio `system.rs` (`AudioSystem::new` / `render_stereo`, Wispp's Skate 2 Rust port, GPL-3.0;
// license retained in docs/licenses/skate-audio-reference-GPL-3.0.txt).
//
// HOST: the game thread drives the engine under lock() (TU3's System::Lock); one output thread renders the
// 256-sample frames and writes them to one s3_waveOut stream (so --audio-out null / wav: apply). The 5.1 mix is
// folded to stereo with RWAC's own 6-to-2 map (FoldDownMapper sFoldDownMaps 28..33: L = FL + SL + 0.707 C,
// R = FR + SR + 0.707 C, LFE dropped), as Wispp's PC port does.
#pragma once

#include "core.hpp"
#include "global_effects.hpp"
#include "random.hpp"
#include "splicer.hpp"
#include "aems/aems.hpp"
#include "aems/interpret.hpp"
#include "aems/player.hpp"
#include "../audio_capture.hpp"
#include "../audio_device.hpp"

#include <windows.h>
#include <mmreg.h>
#include <mmsystem.h>

#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <thread>

namespace skate3::viewer::audio::rwac {

class AudioEngine {
    static PluginRef create_mastering_voice(AudioCore& core) {
        const auto voice = core.create_voice(255, "Mastering", {
            PlugInConfig{kind::SubMix{"Master"}, 6},
            PlugInConfig{kind::SampleCapture{}, 6},
            PlugInConfig{kind::Dac{}, 6},
        });
        if (!voice) throw std::logic_error("mastering voice");
        return PluginRef{*voice, 0};
    }

public:
    AudioCore core;
    PluginRef master_sub_mix = create_mastering_voice(core);
    GlobalEffects global_effects{core, master_sub_mix};
    SpliceManager splicer;
    aems::Aems aems{master_sub_mix};
    RwRandom rng{static_cast<std::uint32_t>(GetTickCount())};

    static AudioEngine& get() { static AudioEngine engine; return engine; }

    // TU3's System::Lock: every call into the engine from the game thread holds it.
    std::unique_lock<std::mutex> lock() { return std::unique_lock<std::mutex>(mutex_); }

    // A TIMERSTAGE_BEFORECOMMANDS client (a grain board, the music path, ...): `fn(core, period)` runs each
    // frame under the engine lock while `id` is registered with core.add_before_commands_timer.
    void set_timer_client(std::uint32_t id, std::function<void(AudioCore&, float)> fn) { timer_clients_[id] = std::move(fn); }
    void clear_timer_client(std::uint32_t id) { timer_clients_.erase(id); }

    // Opens the one output stream (idempotent). Call once the first sound object exists.
    void start_output() {
        std::lock_guard guard(mutex_);
        if (running_.load(std::memory_order_acquire) || failed_.load(std::memory_order_acquire)) return;
        WAVEFORMATEX format{};
        format.wFormatTag = WAVE_FORMAT_PCM;
        format.nChannels = 2;
        format.nSamplesPerSec = 48000;
        format.wBitsPerSample = 16;
        format.nBlockAlign = 4;
        format.nAvgBytesPerSec = 48000 * 4;
        if (s3_waveOutOpen(&device_, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
            failed_.store(true, std::memory_order_release);
            return;
        }
        for (auto& b : buffers_) {
            b.header = {};
            b.header.lpData = reinterpret_cast<LPSTR>(b.pcm.data());
            b.header.dwBufferLength = static_cast<DWORD>(sizeof(b.pcm));
            if (s3_waveOutPrepareHeader(device_, &b.header, sizeof(b.header)) != MMSYSERR_NOERROR ||
                s3_waveOutWrite(device_, &b.header, sizeof(b.header)) != MMSYSERR_NOERROR) {
                failed_.store(true, std::memory_order_release);
                return;
            }
        }
        running_.store(true, std::memory_order_release);
        worker_ = std::thread([this] { run(); });
    }
    bool output_failed() const { return failed_.load(std::memory_order_acquire); }
    std::uint64_t frames_rendered() const { return frames_.load(std::memory_order_relaxed); }
    float peak() const { return peak_.load(std::memory_order_relaxed); }

    ~AudioEngine() { stop(); }
    void stop() {
        running_.store(false, std::memory_order_release);
        if (worker_.joinable()) worker_.join();
        if (device_) {
            s3_waveOutReset(device_);
            for (auto& b : buffers_) if (b.header.dwFlags & WHDR_PREPARED) s3_waveOutUnprepareHeader(device_, &b.header, sizeof(b.header));
            s3_waveOutClose(device_);
            device_ = nullptr;
        }
    }

    // One frame of the mix, folded to stereo (RWAC's 6-to-2 map; AudioSystem::render_stereo). Caller holds lock().
    void render_stereo(std::array<float, FRAME_SAMPLES * 2>& out) {
        const auto frame = core.render_frame_with([this](AudioCore& c, std::uint32_t id, float period) {
            if (id == aems::TIMER_ID) aems.timer_update(c, period);
            else if (id == LFO_TIMER_ID) global_effects.lfo_timer(c, period);
            else if (const auto it = timer_clients_.find(id); it != timer_clients_.end()) it->second(c, period);
        });
        const float gain = std::bit_cast<float>(0x3f34fdf4u);
        for (std::size_t i = 0; i < FRAME_SAMPLES; ++i) {
            const float* f = frame.data() + i * 6; // FL FR C LFE SL SR
            out[i * 2] = f[2] * gain + f[0] + f[4];
            out[i * 2 + 1] = f[2] * gain + f[1] + f[5];
        }
    }

private:
    AudioEngine() { aems.env_send_sub_mix = global_effects.reverb_sub_mix(); }
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    static constexpr std::size_t kBuffers = 8;
    struct Buffer { WAVEHDR header{}; std::array<std::int16_t, FRAME_SAMPLES * 2> pcm{}; };
    std::mutex mutex_;
    std::map<std::uint32_t, std::function<void(AudioCore&, float)>> timer_clients_;
    HWAVEOUT device_{};
    std::array<Buffer, kBuffers> buffers_{};
    std::thread worker_;
    std::atomic_bool running_{}, failed_{};
    std::atomic<std::uint64_t> frames_{};
    std::atomic<float> peak_{};

    void run() {
        std::array<float, FRAME_SAMPLES * 2> block{};
        while (running_.load(std::memory_order_acquire)) {
            for (auto& b : buffers_) {
                if (!(b.header.dwFlags & WHDR_DONE)) continue;
                {
                    std::lock_guard guard(mutex_);
                    render_stereo(block);
                }
                float peak = peak_.load(std::memory_order_relaxed);
                for (std::size_t i = 0; i < block.size(); ++i) {
                    peak = std::max(peak, std::abs(block[i]));
                    b.pcm[i] = static_cast<std::int16_t>(std::lround(std::clamp(block[i], -1.f, 32767.f / 32768.f) * 32768.f));
                }
                peak_.store(peak, std::memory_order_relaxed);
                frames_.fetch_add(1, std::memory_order_relaxed);
                AudioCapture::get().stream(this, b.pcm.data(), FRAME_SAMPLES, 2, "rwac_master");
                if (!running_.load(std::memory_order_acquire)) break;
                if (s3_waveOutWrite(device_, &b.header, sizeof(b.header)) != MMSYSERR_NOERROR) {
                    failed_.store(true, std::memory_order_release);
                    running_.store(false, std::memory_order_release);
                    break;
                }
            }
            Sleep(1);
        }
    }
};

} // namespace skate3::viewer::audio::rwac
