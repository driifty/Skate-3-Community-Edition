// Native six-channel host output for the recovered ambience bed engine.
// Uses the existing polling WinMM device ownership pattern.
#pragma once
#include "world_ambience_engine.hpp"
#include "audio_capture.hpp"
#include "audio_device.hpp"
#include <Windows.h>
#include <mmsystem.h>
#include <mmreg.h>
#include <atomic>
#include <functional>
#include <mutex>
#include <thread>
#include <iostream>
namespace skate3::viewer::audio {
class WinMmAmbienceBlockOutput {
    static constexpr std::size_t kBuffers = 8;
    struct Buffer { WAVEHDR header{}; std::array<std::int16_t, kAmbienceSamples> pcm{}; };
    HWAVEOUT device_{};
    std::uint64_t blocks_{}, nonzero_{}; float peak_{};
    std::array<Buffer, kBuffers> buffers_{};
    std::function<void(std::array<float, kAmbienceSamples>&)> render_;
    std::thread worker_;
    std::mutex mutex_;
    std::atomic_bool running_{}, failed_{};
    void release() noexcept {
        running_.store(false, std::memory_order_release);
        if (device_) { std::lock_guard lock(mutex_); s3_waveOutReset(device_); }
        if (worker_.joinable()) worker_.join();
        if (device_) {
            for (auto& b : buffers_) if (b.header.dwFlags & WHDR_PREPARED) s3_waveOutUnprepareHeader(device_, &b.header, sizeof(b.header));
            s3_waveOutClose(device_); device_ = nullptr;
        }
    }
    void run() noexcept {
        while (running_.load(std::memory_order_acquire)) {
            for (auto& b : buffers_) {
                if (!(b.header.dwFlags & WHDR_DONE)) continue;
                std::array<float, kAmbienceSamples> block{};
                try { render_(block); }
                catch (...) { failed_.store(true, std::memory_order_release); running_.store(false, std::memory_order_release); break; }
                float peak=0.f;for(float x:block) peak=std::max(peak,std::abs(x));
                ++blocks_;if(peak>0.f)++nonzero_;peak_=std::max(peak_,peak);
                for (std::size_t i = 0; i < block.size(); ++i)
                    b.pcm[i] = static_cast<std::int16_t>(std::lround(std::clamp(block[i], -1.f, 32767.f / 32768.f) * 32768.f));
                skate3::viewer::audio::AudioCapture::get().stream(this, b.pcm.data(), block.size() / 6, 6, "world_ambience");
                std::lock_guard lock(mutex_);
                if (!running_.load(std::memory_order_acquire)) break;
                if (s3_waveOutWrite(device_, &b.header, sizeof(b.header)) != MMSYSERR_NOERROR) {
                    failed_.store(true, std::memory_order_release); running_.store(false, std::memory_order_release); break;
                }
            }
            Sleep(1);
        }
    }
public:
    explicit WinMmAmbienceBlockOutput(std::function<void(std::array<float, kAmbienceSamples>&)> render) : render_(std::move(render)) {
        if (!render_) throw std::invalid_argument("Ambience output needs a block renderer");
        WAVEFORMATEXTENSIBLE format{};
        format.Format.wFormatTag=WAVE_FORMAT_EXTENSIBLE;format.Format.nChannels=6;
        format.Format.nSamplesPerSec=48000;format.Format.wBitsPerSample=16;
        format.Format.nBlockAlign=12;format.Format.nAvgBytesPerSec=576000;format.Format.cbSize=22;
        format.Samples.wValidBitsPerSample=16;format.dwChannelMask=0x3f;
        format.SubFormat={1,0,0x0010,{0x80,0,0,0xaa,0,0x38,0x9b,0x71}};
        if (s3_waveOutOpen(&device_, WAVE_MAPPER, &format.Format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR)
            throw std::runtime_error("Cannot open ambience audio output");
        try {
            for (auto& b : buffers_) {
                b.header = {}; b.header.lpData = reinterpret_cast<LPSTR>(b.pcm.data()); b.header.dwBufferLength = static_cast<DWORD>(sizeof(b.pcm));
                if (s3_waveOutPrepareHeader(device_, &b.header, sizeof(b.header)) != MMSYSERR_NOERROR ||
                    s3_waveOutWrite(device_, &b.header, sizeof(b.header)) != MMSYSERR_NOERROR)
                    throw std::runtime_error("Cannot prepare ambience audio buffer");
            }
            running_.store(true, std::memory_order_release); worker_ = std::thread([this] { run(); });
        } catch (...) { release(); throw; }
    }
    WinMmAmbienceBlockOutput(const WinMmAmbienceBlockOutput&) = delete;
    WinMmAmbienceBlockOutput& operator=(const WinMmAmbienceBlockOutput&) = delete;
    ~WinMmAmbienceBlockOutput() { release(); std::cout<<"WORLD_AMBIENCE_OUTPUT rendered_blocks="<<blocks_<<" nonzero="<<nonzero_<<" peak="<<peak_<<" device_failed="<<failed()<<std::endl; }
    bool failed() const { return failed_.load(std::memory_order_acquire); }
};

class WorldAmbienceAudio {
    WorldAmbienceEngine engine_;
    mutable std::mutex mutex_;
    std::unique_ptr<WinMmAmbienceBlockOutput> output_;
public:
    WorldAmbienceAudio(const std::filesystem::path& db,const std::filesystem::path& mixmap,
                       const std::filesystem::path& regions,const std::filesystem::path& decoded,float gain)
        :engine_(db,mixmap,regions,decoded,gain) {
        output_=std::make_unique<WinMmAmbienceBlockOutput>([this](auto& block) {
            std::lock_guard lock(mutex_); engine_.render(block);
        });
    }
    void update(const std::string& map,float x,float z,float dt) {
        std::lock_guard lock(mutex_);const auto previous=engine_.current_zone();engine_.update(map,x,z,dt);
        if(previous!=engine_.current_zone())std::cout<<"WORLD_AMBIENCE_ZONE key="<<std::hex<<engine_.current_zone()<<std::dec<<" map="<<map<<" at="<<x<<","<<z<<std::endl;
    }
    void set_user_gain(float gain) {
        std::lock_guard lock(mutex_);
        engine_.set_user_gain(gain);
    }
    std::uint64_t current_zone() const {
        std::lock_guard lock(mutex_);return engine_.current_zone();
    }
    bool output_failed() const {return output_ && output_->failed();}
};
}
